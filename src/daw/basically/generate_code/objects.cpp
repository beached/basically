// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/certain_violation.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/DataLayout.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/MDBuilder.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <string>

namespace daw::basically::compile {
	check::class_info const &
	generate_code_state::class_info( check::TypePtr t ) const {
		return prog->classes.at( t );
	}

	std::uint64_t generate_code_state::type_align( check::TypePtr t ) {
		if( check::is_fixed_array( t ) ) {
			return type_align( element_of( t ) );
		}
		if( check::is_class( t ) ) {
			if( auto it = class_alignments.find( t );
			    it != class_alignments.end( ) ) {
				return it->second;
			}
			auto const &ci = class_info( t );
			auto const &layout = module->getDataLayout( );
			auto align = layout.getABITypeAlign( class_type( t ) ).value( );
			align = std::max( align, ci.requested_alignment );
			if( not ci.is_boxed and not ci.is_lambda ) {
				for( auto const *m : ci.members ) {
					align = std::max(
					  align,
					  std::max( type_align( m->checked_type ), m->requested_alignment ) );
				}
			}
			class_alignments[t] = align;
			return align;
		}
		return module->getDataLayout( ).getABITypeAlign( llvm_type( t ) ).value( );
	}

	llvm::StructType *generate_code_state::class_type( check::TypePtr t ) {
		if( auto it = class_types.find( t ); it != class_types.end( ) ) {
			return it->second;
		}
		auto const &ci = class_info( t );
		auto *st = llvm::StructType::create( ctx, "class." + ci.decl->name );
		class_types[t] = st;
		if( ci.is_lambda ) {
			// For each variable it captures: where it is, and the copy of it the
			// lambda owns, or null when it refers to the function's variable
			st->setBody( std::vector<llvm::Type *>(
			  ci.captures.size( ) * 2, llvm::PointerType::getUnqual( ctx ) ) );
			return st;
		}
		auto const &layout = module->getDataLayout( );
		struct field {
			llvm::Type *type;
			ast::ASTNode const *member;
			std::uint64_t align;
		};
		auto fields = std::vector<field>( );
		bool has_overalign = ci.requested_alignment != 0;
		std::uint64_t max_align =
		  std::max<std::uint64_t>( 1U, ci.requested_alignment );
		for( auto const *m : ci.members ) {
			auto *ft = ci.is_boxed ? static_cast<llvm::Type *>( builder.getPtrTy( ) )
			                       : llvm_type( m->checked_type );
			auto const nat = layout.getABITypeAlign( ft ).value( );
			auto const fa =
			  ci.is_boxed ? nat
			              : std::max( std::max( nat, type_align( m->checked_type ) ),
			                          m->requested_alignment );
			if( fa > nat ) {
				has_overalign = true;
			}
			max_align = std::max( max_align, fa );
			fields.push_back( { ft, m, fa } );
		}
		switch( ci.decl->layout ) {
		case ast::ClassLayout::Compiler: {
			// Largest to smallest, to minimize padding.  When any member is
			// over-aligned, put higher alignments first.  Equal keys keep their
			// declaration order
			std::stable_sort(
			  fields.begin( ), fields.end( ), [&]( field const &a, field const &b ) {
				  if( has_overalign and a.align != b.align ) {
					  return a.align > b.align;
				  }
				  return layout.getTypeAllocSize( a.type ) >
				         layout.getTypeAllocSize( b.type );
			  } );
			break;
		}
		case ast::ClassLayout::C:
			// In declaration order.  An LLVM struct that is not packed is laid out
			// by the target's data layout, which follows its C rules
			break;
		case ast::ClassLayout::Union: {
			// Integers with the alignment that is needed, and enough of them
			auto size = std::uint64_t{ 1 };
			auto align = std::max<std::uint64_t>( 1U, ci.requested_alignment );
			for( auto const &f : fields ) {
				member_index[f.member] = 0;
				size =
				  std::max( size, layout.getTypeAllocSize( f.type ).getFixedValue( ) );
				align = std::max( align, f.align );
			}
			auto const padded_size = ( ( size + align - 1U ) / align ) * align;
			auto const elem_align = std::min<std::uint64_t>( align, 16U );
			st->setBody( llvm::ArrayType::get(
			  builder.getIntNTy( static_cast<unsigned>( elem_align * 8U ) ),
			  padded_size / elem_align ) );
			class_alignments[t] = align;
			return st;
		}
		case ast::ClassLayout::Variant: {
			// The tag, then room for the largest payload.  Every byte is in a
			// field, so that copying the value copies all of them
			auto *tag = variant_tag_type( ci );
			auto const tag_size = layout.getTypeAllocSize( tag ).getFixedValue( );
			auto size = std::uint64_t{ 0 };
			auto align = std::max<std::uint64_t>( tag_size, ci.requested_alignment );
			for( auto const &f : fields ) {
				size =
				  std::max( size, layout.getTypeAllocSize( f.type ).getFixedValue( ) );
				align = std::max( align, f.align );
			}
			auto const offset = ( ( tag_size + align - 1U ) / align ) * align;
			auto const elem_align = std::min<std::uint64_t>( align, 16U );
			auto body = std::vector<llvm::Type *>{ tag };
			if( offset > tag_size ) {
				body.push_back(
				  llvm::ArrayType::get( builder.getInt8Ty( ), offset - tag_size ) );
			}
			auto const payload_index = static_cast<unsigned>( body.size( ) );
			auto const padded_size = ( ( size + align - 1U ) / align ) * align;
			body.push_back( llvm::ArrayType::get(
			  builder.getIntNTy( static_cast<unsigned>( elem_align * 8U ) ),
			  padded_size / elem_align ) );
			for( auto const &f : fields ) {
				member_index[f.member] = payload_index;
			}
			st->setBody( body );
			class_alignments[t] = align;
			return st;
		}
		}
		auto body = std::vector<llvm::Type *>( );
		if( not has_overalign ) {
			for( auto const &f : fields ) {
				member_index[f.member] = static_cast<unsigned>( body.size( ) );
				body.push_back( f.type );
			}
		} else {
			std::uint64_t offset = 0;
			for( auto const &f : fields ) {
				if( auto const rem = offset % f.align; rem != 0 ) {
					auto const pad = f.align - rem;
					body.push_back( llvm::ArrayType::get( builder.getInt8Ty( ), pad ) );
					offset += pad;
				}
				member_index[f.member] = static_cast<unsigned>( body.size( ) );
				body.push_back( f.type );
				offset += layout.getTypeAllocSize( f.type ).getFixedValue( );
			}
			if( offset != 0 ) {
				if( auto const rem = offset % max_align; rem != 0 ) {
					auto const pad = max_align - rem;
					body.push_back( llvm::ArrayType::get( builder.getInt8Ty( ), pad ) );
				}
			}
		}
		st->setBody( body );
		class_alignments[t] = max_align;
		return st;
	}

	llvm::Value *
	generate_code_state::member_address( llvm::Value *object,
	                                     ast::ASTNode const *member ) {
		auto const &ci = *prog->member_of.at( member );
		if( ci.decl->layout == ast::ClassLayout::Union ) {
			// All are at the start
			return object;
		}
		auto *st = class_type( ci.type );
		auto *at = builder.CreateStructGEP( st, object, member_index.at( member ) );
		if( ci.is_boxed ) {
			// Where the value is
			return builder.CreateLoad( builder.getPtrTy( ), at, "boxed" );
		}
		return at;
	}

	llvm::IntegerType *
	generate_code_state::variant_tag_type( check::class_info const &ci ) {
		auto const count = ci.alternatives.size( );
		return count <= 0x100U      ? builder.getInt8Ty( )
		       : count <= 0x1'0000U ? builder.getInt16Ty( )
		                            : builder.getInt32Ty( );
	}

	llvm::Value *generate_code_state::variant_tag( check::class_info const &ci,
	                                               llvm::Value *object ) {
		return builder.CreateLoad( variant_tag_type( ci ), object, "tag" );
	}

	void
	generate_code_state::build_variant( check::TypePtr t, std::size_t index,
	                                    ast::ASTNodeExpression const *payload,
	                                    llvm::Value *dest ) {
		auto const &ci = class_info( t );
		auto const *alt = ci.alternatives.at( index );
		// Zero first, so the bytes the payload does not use are not left as
		// whatever was there
		builder.CreateMemSet(
		  dest, builder.getInt8( 0 ), object_size( t ), llvm::MaybeAlign( ) );
		builder.CreateStore(
		  llvm::ConstantInt::get( variant_tag_type( ci ), index ), dest );
		if( not payload ) {
			return;
		}
		auto const mt = alt->checked_type;
		auto *field = member_address( dest, alt );
		auto const mark = temporaries.size( );
		if( check::is_object( mt ) ) {
			generate_into( *payload, field );
		} else {
			builder.CreateStore( generate_as( *payload, mt ), field );
		}
		flush_temporaries( mark );
	}

	void generate_code_state::for_held_payload(
	  check::class_info const &ci, llvm::Value *object,
	  std::function<bool( ast::ASTNodeStatementVar const & )> const &wanted,
	  std::function<void( ast::ASTNodeStatementVar const & )> const &emit ) {
		auto chosen = std::vector<std::size_t>( );
		for( std::size_t n = 0; n < ci.alternatives.size( ); ++n ) {
			auto const *alt = ci.alternatives[n];
			if( not alt->is_unit_alternative and wanted( *alt ) ) {
				chosen.push_back( n );
			}
		}
		if( chosen.empty( ) ) {
			return;
		}
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *done = llvm::BasicBlock::Create( ctx, "variant.done", f );
		auto *which =
		  builder.CreateSwitch( variant_tag( ci, object ),
		                        done,
		                        static_cast<unsigned>( chosen.size( ) ) );
		for( auto const n : chosen ) {
			auto *block = llvm::BasicBlock::Create( ctx, "variant.payload", f, done );
			which->addCase( llvm::ConstantInt::get( variant_tag_type( ci ), n ),
			                block );
			builder.SetInsertPoint( block );
			emit( *ci.alternatives[n] );
			builder.CreateBr( done );
		}
		builder.SetInsertPoint( done );
	}

	llvm::Value *generate_code_state::has_maybe( check::class_info const &ci,
	                                             llvm::Value *object ) {
		if( ci.is_boxed ) {
			return builder.CreateIsNotNull( member_address( object, ci.maybe ),
			                                "present" );
		}
		return builder.CreateLoad(
		  builder.getInt1Ty( ), member_address( object, ci.present ), "present" );
	}

	llvm::Value *generate_code_state::make_boxed( check::class_info const &ci,
	                                              llvm::Value *object ) {
		auto *place = capture_storage( ci.maybe->checked_type );
		builder.CreateStore(
		  place, builder.CreateStructGEP( class_type( ci.type ), object, 0 ) );
		return place;
	}

	void generate_code_state::clear_boxed( check::class_info const &ci,
	                                       llvm::Value *object ) {
		builder.CreateStore(
		  llvm::ConstantPointerNull::get( builder.getPtrTy( ) ),
		  builder.CreateStructGEP( class_type( ci.type ), object, 0 ) );
	}

	void generate_code_state::free_boxed( llvm::Value *place ) {
		auto free_fn = module->getOrInsertFunction(
		  "free",
		  llvm::FunctionType::get(
		    builder.getVoidTy( ), { builder.getPtrTy( ) }, false ) );
		builder.CreateCall( free_fn, { place } );
	}

	llvm::Value *
	generate_code_state::address_of( ast::ASTNodeExpression const &e ) {
		if( auto const *b =
		      dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return address_of( *b->expression );
		}
		if( auto const *r =
		      dynamic_cast<ast::ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			return address_of( *r->value );
		}
		if( auto const *fc =
		      dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e );
		    fc and fc->is_contract_old ) {
			return old_values.at( fc );
		}
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e );
		    id ) {
			if( dynamic_cast<ast::ASTNodeStatementClass const *>(
			      id->declaration ) ) {
				// A FUNCTION's name as a value: an object with no members
				return object_temporary( e );
			}
			if( auto const *c =
			      dynamic_cast<ast::ASTNodeStatementConst const *>( id->declaration );
			    c ) {
				if( check::is_fixed_array( e.checked_type ) ) {
					// An array CONST is in read-only data, which nothing changes
					return constant_array( *c );
				}
				if( auto *g = constant_object( *c ); g ) {
					return g;
				}
				// A CONST object, such as a String, is made where it is used
				return object_temporary( e );
			}
			if( prog->member_of.contains( id->declaration ) ) {
				// A member's name in a member function is self.name
				return member_address( current_me, id->declaration );
			}
			if( auto it = foreach_loops.find( id->declaration );
			    it != foreach_loops.end( ) ) {
				// A FOREACH element is the group's element at the loop's index
				auto const &fe = it->second;
				if( fe.element ) {
					return fe.element;
				}
				auto *group = fe.group ? fe.group : address_of( *fe.loop->group );
				auto *index =
				  builder.CreateLoad( llvm::Type::getInt64Ty( ctx ), fe.index );
				if( auto const *getter = fe.loop->getter; getter ) {
					auto const changed = prog->changed_elements.contains( id );
					return class_element( *getter,
					                      changed ? fe.loop->setter : nullptr,
					                      group,
					                      { widen( index,
					                               int64_type( ),
					                               getter->params[0]->checked_type ) } );
				}
				if( prog->changed_elements.contains( id ) ) {
					own_elements( fe.loop->group->checked_type, group );
				}
				return checked_element( fe.loop->group->checked_type, group, index );
			}
			return storage.at( id->declaration );
		}
		if( auto const *m =
		      dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( &e );
		    m ) {
			if( m->is_variant_payload ) {
				auto const &ci = class_info( m->object->checked_type );
				auto *object = address_of( *m->object );
				trap_if(
				  builder.CreateICmpNE( variant_tag( ci, object ),
				                        llvm::ConstantInt::get( variant_tag_type( ci ),
				                                                *m->variant_index ) ),
				  "variant.payload",
				  "std.refl.payload: the VARIANT holds another alternative" );
				return member_address( object, m->declaration );
			}
			if( m->variant_index ) {
				// V.Name, an alternative without a payload, is a new value
				return object_temporary( e );
			}
			return member_address( address_of( *m->object ), m->declaration );
		}
		if( auto const *ix =
		      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->getter ) {
			if( check::is_class( ix->target->checked_type ) ) {
				auto const &vci = class_info( ix->target->checked_type );
				if( vci.is_view and vci.is_contiguous_view ) {
					auto *view_slot = address_of( *ix->target );
					auto *target_ptr =
					  builder.CreateLoad( llvm::PointerType::getUnqual( ctx ),
					                      member_address( view_slot, vci.members[0] ),
					                      "view.target" );
					auto *count =
					  builder.CreateLoad( builder.getInt64Ty( ),
					                      member_address( view_slot, vci.members[1] ),
					                      "view.count" );
					auto *idx = generate_as( *ix->indices[0], int64_type( ) );
					trap_if( builder.CreateICmpUGE( idx, count ),
					         "index.range",
					         "view index out of range" );
					return element_at( vci.viewed_type, target_ptr, idx );
				}
			}
			// An element of a class is a temporary copy, written back when changed
			auto *object = address_of( *ix->target );
			auto indices = std::vector<ast::ASTNodeExpression const *>( );
			for( auto const &i : ix->indices ) {
				indices.push_back( i.get( ) );
			}
			auto const changed = prog->changed_elements.contains( ix );
			return class_element( *ix->getter,
			                      changed ? ix->setter : nullptr,
			                      object,
			                      argument_values( *ix->getter, indices ) );
		}
		if( auto const *ix =
		      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element and
		    check::is_vector( ix->target->checked_type ) ) {
			// A lane of a vector in memory, whose lanes are next to each other
			auto const t = ix->target->checked_type;
			if( check::lane_kind( t ) == check::TypeKind::Boolean ) {
				impl::do_error(
				  "A lane of a mask cannot be changed or passed as MUTABLE; use "
				  "std.simd.select to make another" );
			}
			auto *vector = address_of( *ix->target );
			auto *lane = lane_index( *ix->target, *ix->indices[0] );
			auto *lane_type =
			  llvm::cast<llvm::FixedVectorType>( llvm_type( t ) )->getElementType( );
			return builder.CreateGEP( lane_type, vector, lane );
		}
		if( auto const *ix =
		      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element ) {
			auto *array = address_of( *ix->target );
			if( check::is_fixed_array( ix->target->checked_type ) or
			    ix->target->checked_type->rank > 1 ) {
				auto indices = std::vector<llvm::Value *>( );
				for( auto const &i : ix->indices ) {
					indices.push_back( generate_as( *i, int64_type( ) ) );
				}
				if( prog->changed_elements.contains( ix ) and
				    not check::is_fixed_array( ix->target->checked_type ) ) {
					own_elements( ix->target->checked_type, array );
				}
				return shaped_element( ix->target->checked_type, array, indices );
			}
			auto *index = generate_as( *ix->indices[0], int64_type( ) );
			if( prog->changed_elements.contains( ix ) ) {
				own_elements( ix->target->checked_type, array );
			}
			return checked_element( ix->target->checked_type, array, index );
		}
		daw_fail_if( not check::is_object( e.checked_type ),
		             "Expected an assignable value" );
		// A class or array value that is not a variable, such as a call's result
		return e.generate_code( *this );
	}

	void generate_code_state::generate_into( ast::ASTNodeExpression const &e,
	                                         llvm::Value *dest ) {
		auto const t = e.checked_type;
		if( auto const *b =
		      dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			generate_into( *b->expression, dest );
			return;
		}
		if( auto const *r =
		      dynamic_cast<ast::ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			generate_into( *r->value, dest );
			return;
		}
		auto arguments = []( auto const &params ) {
			auto result = std::vector<ast::ASTNodeExpression const *>( );
			for( auto const &p : params ) {
				result.push_back( p.get( ) );
			}
			return result;
		};
		if( auto const *l =
		      dynamic_cast<ast::ASTNodeExpressionLambda const *>( &e );
		    l ) {
			build_lambda( *l, dest );
			return;
		}
		if( auto const *c =
		      dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e );
		    c and c->object_call ) {
			generate_into( *c->object_call, dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionCall const *>( &e );
		    c and c->object_call ) {
			generate_into( *c->object_call, dest );
			return;
		}
		if( auto const *m =
		      dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( &e );
		    m and m->variant_index and not m->is_variant_payload ) {
			build_variant( t, *m->variant_index, nullptr, dest );
			return;
		}
		if( auto const *c =
		      dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e );
		    c ) {
			if( c->is_dispatch_table_create ) {
				build_dispatch_table( *c, dest );
				return;
			}
			if( c->embedded_file ) {
				build_embedded_file( *c->embedded_file, dest );
				return;
			}
			if( c->is_contract_old ) {
				copy_object( t, dest, old_values.at( c ) );
				return;
			}
			if( c->constructs ) {
				if( c->variant_index ) {
					build_variant( t,
					               *c->variant_index,
					               c->params.empty( ) ? nullptr : c->params[0].get( ),
					               dest );
					return;
				}
				if( c->is_memberwise ) {
					auto const &ci = class_info( t );
					auto const mark = temporaries.size( );
					for( std::size_t n = 0; n < ci.members.size( ); ++n ) {
						auto const *m = ci.members[n];
						auto *field = member_address( dest, m );
						auto const mt = m->checked_type;
						auto const arg_mark = temporaries.size( );
						if( check::is_object( mt ) ) {
							generate_into( *c->params[n], field );
							flush_temporaries( arg_mark );
							temporaries.push_back( { field, mt, nullptr } );
						} else {
							builder.CreateStore( generate_as( *c->params[n], mt ), field );
							flush_temporaries( arg_mark );
						}
					}
					temporaries.resize( mark );
					return;
				}
				if( not c->target and c->params.size( ) == 1 ) {
					// The implicit copy
					copy_object( t, dest, address_of( *c->params[0] ) );
					return;
				}
				// Member initializers run first, then the constructor
				ensure_object_functions_declared( t );
				builder.CreateCall( init_functions.at( t ), { dest } );
				if( c->target ) {
					(void)call( *c->target,
					            arguments( c->params ),
					            dest,
					            nullptr,
					            nullptr,
					            c->is_noinline_call,
					            c->is_always_inline_call );
				} else if( auto const &ci = class_info( t ); ci.decl->invariant_fn ) {
					emit_invariants( *ci.decl, dest, false );
				}
				return;
			}
			if( not c->target ) {
				// An array type by a name, such as an ALIAS's: Type( ) is its default
				// value, and Type( value ) a copy
				if( c->params.empty( ) ) {
					construct_default( t, dest );
				} else {
					generate_into( *c->params[0], dest );
				}
				return;
			}
			if( in_contract and c->target->is_contract_getter ) {
				(void)inline_contract_getter( *c->target,
				                              arguments( c->params ),
				                              c->target->owner ? current_me : nullptr,
				                              dest );
				return;
			}
			(void)call( *c->target,
			            arguments( c->params ),
			            c->target->owner ? current_me : nullptr,
			            dest,
			            current_function,
			            c->is_noinline_call,
			            c->is_always_inline_call,
			            c->is_musttail_call );
			return;
		}
		if( auto const *m =
		      dynamic_cast<ast::ASTNodeExpressionMethodCall const *>( &e );
		    m ) {
			if( m->object_call ) {
				generate_into( *m->object_call, dest );
				return;
			}
			if( not m->dispatch_targets.empty( ) ) {
				(void)emit_dispatch_call( *m, dest );
				return;
			}
			if( m->is_view_create ) {
				auto const &vci = class_info( m->checked_type );
				auto const obj_t = m->object->checked_type;
				auto const *oci =
				  check::is_class( obj_t ) ? &class_info( obj_t ) : nullptr;
				auto *obj_ptr = object_address( *m->object, m->is_mutable_view_create );
				auto *ptr_ty = llvm::PointerType::getUnqual( ctx );
				std::size_t const arr_rank = check::is_array( obj_t ) ? obj_t->rank
				                             : check::is_fixed_array( obj_t )
				                               ? obj_t->extents.size( )
				                               : 0U;
				if( m->is_mutable_view_create and check::is_array( obj_t ) ) {
					own_elements( obj_t, obj_ptr );
				}
				if( m->method == "__as_bytes" ) {
					// Where the value is, and how many bytes it takes
					auto const element_bytes = [&]( check::TypePtr type ) {
						return builder.getInt64( module->getDataLayout( )
						                           .getTypeAllocSize( llvm_type( type ) )
						                           .getFixedValue( ) );
					};
					llvm::Value *base = obj_ptr;
					llvm::Value *size = nullptr;
					if( oci and oci->decl->name == "std.String" ) {
						for( auto const *mf : oci->methods ) {
							if( mf->name == "__FirstUnit" and mf->params.empty( ) ) {
								base = call( *mf, { }, obj_ptr );
							} else if( mf->name == "__UnitCount" and mf->params.empty( ) ) {
								size = call( *mf, { }, obj_ptr );
							}
						}
					} else if( oci ) {
						// A View, or a std.Char8View, which is laid out as one
						base = builder.CreateLoad(
						  ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.data" );
						size =
						  builder.CreateLoad( builder.getInt64Ty( ),
							                    member_address( obj_ptr, oci->members[1] ),
							                    "view.total" );
						if( oci->is_view ) {
							size = builder.CreateMul(
							  size, element_bytes( oci->view_element_type ) );
						}
					} else if( check::is_array( obj_t ) or
					           check::is_fixed_array( obj_t ) ) {
						base = array_data( obj_t, obj_ptr );
						size = builder.CreateMul(
						  array_size( obj_t, obj_ptr ),
						  element_bytes( prog->types.element_of( obj_t ) ) );
					} else {
						size = element_bytes( obj_t );
					}
					builder.CreateStore( base, member_address( dest, vci.members[0] ) );
					builder.CreateStore( size, member_address( dest, vci.members[1] ) );
					return;
				}
				if( ( vci.decl->name == "std.BitView" or
				      vci.decl->name == "std.MutableBitView" ) and
				    ast::is_system( vci.decl->file ) ) {
					llvm::Value *base_ptr = nullptr;
					llvm::Value *base_bit_offset = builder.getInt64( 0 );
					llvm::Value *total_bits = nullptr;
					auto const type_bits = [&]( check::TypePtr et ) -> std::uint64_t {
						return module->getDataLayout( )
						         .getTypeAllocSize( llvm_type( et ) )
						         .getFixedValue( ) *
						       8U;
					};
					if( oci and ast::is_system( oci->decl->file ) and
					    ( oci->decl->name == "std.BitView" or
					      oci->decl->name == "std.MutableBitView" ) ) {
						base_ptr =
						  builder.CreateLoad( ptr_ty,
						                      member_address( obj_ptr, oci->members[0] ),
						                      "bview.data" );
						base_bit_offset =
						  builder.CreateLoad( builder.getInt64Ty( ),
						                      member_address( obj_ptr, oci->members[1] ),
						                      "bview.off" );
						total_bits =
						  builder.CreateLoad( builder.getInt64Ty( ),
						                      member_address( obj_ptr, oci->members[2] ),
						                      "bview.cnt" );
					} else if( oci and ast::is_system( oci->decl->file ) and
					           oci->decl->name == "std.DynamicBitset" ) {
						ast::ASTNodeStatementFunctionUser const *data_fn = nullptr;
						ast::ASTNodeStatementFunctionUser const *size_fn = nullptr;
						std::string_view const wanted_data =
						  m->is_mutable_view_create ? "__DataMut" : "__Data";
						for( auto const *mf : oci->methods ) {
							if( mf->name == wanted_data and mf->params.empty( ) ) {
								data_fn = mf;
							} else if( mf->name == "size" and mf->params.empty( ) ) {
								size_fn = mf;
							}
						}
						base_ptr = call( *data_fn, { }, obj_ptr );
						total_bits = call( *size_fn, { }, obj_ptr );
					} else if( oci and ast::is_system( oci->decl->file ) and
					           oci->decl->name.starts_with( "std.Bitset(" ) ) {
						base_ptr = member_address( obj_ptr, oci->members[0] );
						total_bits =
						  builder.getInt64( type_bits( oci->members[0]->checked_type ) );
					} else if( oci and oci->is_view and oci->is_contiguous_view ) {
						base_ptr = builder.CreateLoad(
						  ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.data" );
						auto *elem_count =
						  builder.CreateLoad( builder.getInt64Ty( ),
						                      member_address( obj_ptr, oci->members[1] ),
						                      "view.total" );
						total_bits = builder.CreateMul(
						  elem_count,
						  builder.getInt64( type_bits( oci->view_element_type ) ) );
					} else if( check::is_array( obj_t ) or
					           check::is_fixed_array( obj_t ) ) {
						base_ptr = array_data( obj_t, obj_ptr );
						auto *elem_count = array_size( obj_t, obj_ptr );
						auto const elem_t = prog->types.element_of( obj_t );
						total_bits = builder.CreateMul(
						  elem_count, builder.getInt64( type_bits( elem_t ) ) );
					} else {
						base_ptr = obj_ptr;
						total_bits = builder.getInt64( type_bits( obj_t ) );
					}
					auto *start = m->params.empty( )
					                ? builder.getInt64( 0 )
					                : generate_as( *m->params[0], int64_type( ) );
					trap_if( builder.CreateICmpUGT( start, total_bits ),
					         "view.range",
					         "bit view from %lld out of range for size %lld",
					         { start, total_bits } );
					auto *rest = builder.CreateSub( total_bits, start );
					auto *count = m->params.size( ) < 2
					                ? rest
					                : generate_as( *m->params[1], int64_type( ) );
					if( m->params.size( ) >= 2 ) {
						trap_if(
						  builder.CreateICmpUGT( count, rest ),
						  "view.range",
						  "bit view of %lld bits from %lld out of range for size %lld",
						  { count, start, total_bits } );
					}
					auto *abs_bit = builder.CreateAdd( base_bit_offset, start );
					auto *byte_shift =
					  builder.CreateLShr( abs_bit, builder.getInt64( 3 ) );
					auto *norm_off = builder.CreateAnd( abs_bit, builder.getInt64( 7 ) );
					auto *is_empty = builder.CreateICmpEQ( count, builder.getInt64( 0 ) );
					auto *shifted_ptr =
					  builder.CreateGEP( builder.getInt8Ty( ), base_ptr, byte_shift );
					auto *final_ptr = builder.CreateSelect(
					  is_empty, llvm::ConstantPointerNull::get( ptr_ty ), shifted_ptr );
					auto *final_off =
					  builder.CreateSelect( is_empty, builder.getInt64( 0 ), norm_off );
					builder.CreateStore( final_ptr,
					                     member_address( dest, vci.members[0] ) );
					builder.CreateStore( final_off,
					                     member_address( dest, vci.members[1] ) );
					builder.CreateStore( count, member_address( dest, vci.members[2] ) );
					return;
				}
				if( vci.is_contiguous_view ) {
					// 16-byte { data_ptr, count } layout (fits in 2 registers)
					if( not( oci and oci->is_view ) and arr_rank >= 2 ) {
						llvm::Value *flat = builder.getInt64( 0 );
						for( std::size_t d = 0; d < arr_rank - 1; ++d ) {
							auto *idx = generate_as( *m->params[d], int64_type( ) );
							auto *ext =
							  array_extent( obj_t, obj_ptr, static_cast<unsigned>( d ) );
							trap_if( builder.CreateICmpUGE( idx, ext ),
							         "view.range",
							         "view index %lld out of range for extent %lld",
							         { idx, ext } );
							flat = builder.CreateAdd( builder.CreateMul( flat, ext ), idx );
						}
						auto *last_ext = array_extent(
						  obj_t, obj_ptr, static_cast<unsigned>( arr_rank - 1 ) );
						auto *data = array_data( obj_t, obj_ptr );
						auto *row_ptr =
						  element_at( obj_t, data, builder.CreateMul( flat, last_ext ) );
						builder.CreateStore( row_ptr,
						                     member_address( dest, vci.members[0] ) );
						builder.CreateStore( last_ext,
						                     member_address( dest, vci.members[1] ) );
						return;
					}
					llvm::Value *base_ptr = nullptr;
					llvm::Value *total = nullptr;
					if( oci and oci->is_view ) {
						base_ptr = builder.CreateLoad(
						  ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.data" );
						total =
						  builder.CreateLoad( builder.getInt64Ty( ),
						                      member_address( obj_ptr, oci->members[1] ),
						                      "view.total" );
					} else if( oci and oci->decl->name == "std.String" ) {
						ast::ASTNodeStatementFunctionUser const *first_unit_fn = nullptr;
						ast::ASTNodeStatementFunctionUser const *unit_count_fn = nullptr;
						for( auto const *mf : oci->methods ) {
							if( mf->name == "__FirstUnit" and mf->params.empty( ) ) {
								first_unit_fn = mf;
							} else if( mf->name == "__UnitCount" and mf->params.empty( ) ) {
								unit_count_fn = mf;
							}
						}
						base_ptr = call( *first_unit_fn, { }, obj_ptr );
						total = call( *unit_count_fn, { }, obj_ptr );
						if( m->method == "c_string_view" ) {
							auto *i64 = llvm::Type::getInt64Ty( ctx );
							auto strlen_fn = module->getOrInsertFunction(
							  "strlen", llvm::FunctionType::get( i64, { ptr_ty }, false ) );
							trap_if( builder.CreateICmpNE(
							           builder.CreateCall( strlen_fn, { base_ptr } ), total ),
							         "cstring.zero",
							  "String contains a 0 byte and cannot be a std.CStringView" );
						}
					} else if( oci and oci->decl->name == "std.CString" and
					           m->method == "c_string_view" ) {
						ast::ASTNodeStatementFunctionUser const *data_fn = nullptr;
						ast::ASTNodeStatementFunctionUser const *size_fn = nullptr;
						for( auto const *mf : oci->methods ) {
							if( mf->name == "__Data" and mf->params.empty( ) ) {
								data_fn = mf;
							} else if( mf->name == "size" and mf->params.empty( ) ) {
								size_fn = mf;
							}
						}
						base_ptr = call( *data_fn, { }, obj_ptr );
						total = call( *size_fn, { }, obj_ptr );
					} else {
						base_ptr = array_data( obj_t, obj_ptr );
						total = array_size( obj_t, obj_ptr );
					}
					auto *start = m->params.empty( )
					                ? builder.getInt64( 0 )
					                : generate_as( *m->params[0], int64_type( ) );
					trap_if( builder.CreateICmpUGT( start, total ),
					         "view.range",
					         "view from %lld out of range for size %lld",
					         { start, total } );
					auto *rest = builder.CreateSub( total, start );
					auto *count = m->params.size( ) < 2
					                ? rest
					                : generate_as( *m->params[1], int64_type( ) );
					if( m->params.size( ) >= 2 ) {
						trap_if(
						  builder.CreateICmpUGT( count, rest ),
						  "view.range",
						  "view of %lld elements from %lld out of range for size %lld",
						  { count, start, total } );
					}
					auto *start_ptr = element_at( vci.viewed_type, base_ptr, start );
					builder.CreateStore( start_ptr,
					                     member_address( dest, vci.members[0] ) );
					builder.CreateStore( count, member_address( dest, vci.members[1] ) );
					return;
				}
				// 24-byte { obj_ptr, start, count } layout for arbitrary classes
				llvm::Value *target_ptr = nullptr;
				llvm::Value *base_start = nullptr;
				llvm::Value *total = nullptr;
				if( oci and oci->is_view ) {
					target_ptr = builder.CreateLoad(
					  ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.target" );
					base_start =
					  builder.CreateLoad( builder.getInt64Ty( ),
					                      member_address( obj_ptr, oci->members[1] ),
					                      "view.base" );
					total =
					  builder.CreateLoad( builder.getInt64Ty( ),
					                      member_address( obj_ptr, oci->members[2] ),
					                      "view.total" );
				} else {
					target_ptr = obj_ptr;
					base_start = builder.getInt64( 0 );
					total = call( *vci.view_size, { }, target_ptr );
				}
				auto *start = m->params.empty( )
				                ? builder.getInt64( 0 )
				                : generate_as( *m->params[0], int64_type( ) );
				trap_if( builder.CreateICmpUGT( start, total ),
				         "view.range",
				         "view from %lld out of range for size %lld",
				         { start, total } );
				auto *rest = builder.CreateSub( total, start );
				auto *count = m->params.size( ) < 2
				                ? rest
				                : generate_as( *m->params[1], int64_type( ) );
				if( m->params.size( ) >= 2 ) {
					trap_if( builder.CreateICmpUGT( count, rest ),
					         "view.range",
					         "view of %lld elements from %lld out of range for size %lld",
					         { count, start, total } );
				}
				builder.CreateStore( target_ptr,
				                     member_address( dest, vci.members[0] ) );
				builder.CreateStore( builder.CreateAdd( base_start, start ),
				                     member_address( dest, vci.members[1] ) );
				builder.CreateStore( count, member_address( dest, vci.members[2] ) );
				return;
			}
			if( m->array_method != ast::ArrayMethod::None ) {
				(void)array_method( *m, dest );
				return;
			}
			if( in_contract and m->target->is_contract_getter ) {
				(void)inline_contract_getter( *m->target,
				                              arguments( m->params ),
				                              object_address( *m->object, false ),
				                              dest );
				return;
			}
			(void)call( *m->target,
			            arguments( m->params ),
			            object_address( *m->object, m->target->mutates_me ),
			            dest,
			            root_of( *m->object ),
			            m->is_noinline_call,
			            m->is_always_inline_call,
			            m->is_musttail_call );
			return;
		}
		if( auto const *ix =
		      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->created_element ) {
			build_array( *ix, nullptr, dest );
			return;
		}
		if( auto const *ix =
		      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->getter ) {
			if( check::is_class( ix->target->checked_type ) ) {
				auto const &vci = class_info( ix->target->checked_type );
				if( vci.is_view and vci.is_contiguous_view ) {
					require_copyable( ix->checked_type, ix );
					copy_object( ix->checked_type, dest, address_of( *ix ) );
					return;
				}
			}
			(void)call( *ix->getter,
			            arguments( ix->indices ),
			            address_of( *ix->target ),
			            dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionCall const *>( &e );
		    c ) {
			build_array(
			  dynamic_cast<ast::ASTNodeExpressionIndex const &>( *c->callee ),
			  c,
			  dest );
			return;
		}
		if( auto const *s =
		      dynamic_cast<ast::ASTNodeExpressionValueString const *>( &e );
		    s ) {
			// Copying its bytes makes another String that borrows the units
			builder.CreateStore( string_literal( *s )->getInitializer( ), dest );
			return;
		}
		if( auto const *a =
		      dynamic_cast<ast::ASTNodeExpressionArrayLiteral const *>( &e );
		    a ) {
			build_array_literal( *a, dest );
			return;
		}
		if( auto const *o =
		      dynamic_cast<ast::ASTNodeExpressionConstantObject const *>( &e );
		    o ) {
			// Each member's value, in place.  An empty __Maybe has none for its
			// value
			auto const &ci = prog->classes.at( t );
			if( ci.is_boxed and o->values.empty( ) ) {
				clear_boxed( ci, dest );
			}
			for( std::size_t n = 0; n < o->values.size( ); ++n ) {
				auto const &value = *o->values[n];
				auto *at = ci.is_boxed ? make_boxed( ci, dest )
				                       : member_address( dest, ci.members[n] );
				if( check::is_object( value.checked_type ) ) {
					generate_into( value, at );
				} else {
					builder.CreateStore( value.generate_code( *this ), at );
				}
			}
			return;
		}
		if( auto const *cv =
		      dynamic_cast<ast::ASTNodeExpressionConvert const *>( &e );
		    cv ) {
			if( cv->target ) {
				// The value's OPERATOR AS Type
				(void)call( *cv->target, { }, address_of( *cv->expression ), dest );
				return;
			}
			if( cv->function ) {
				// A FUNCTION that makes the value
				(void)call( *cv->function, { cv->expression.get( ) }, nullptr, dest );
				return;
			}
			if( cv->constructor ) {
				// A constructor of Type that takes the value
				ensure_object_functions_declared( t );
				builder.CreateCall( init_functions.at( t ), { dest } );
				(void)call( *cv->constructor, { cv->expression.get( ) }, dest );
				return;
			}
			if( check::is_fixed_array( cv->expression->checked_type ) and
			    check::is_array( t ) ) {
				// A copy of a fixed array's elements
				auto *copy = fixed_as_array( cv->expression->checked_type,
				                             address_of( *cv->expression ),
				                             t,
				                             true );
				move_object( t, dest, copy );
				return;
			}
			// {...} AS Type[], or a value converted to its own type
			generate_into( *cv->expression, dest );
			return;
		}
		if( auto const *op =
		      dynamic_cast<ast::ASTNodeExpressionOperatorCall const *>( &e );
		    op and op->target ) {
			auto args = std::vector<ast::ASTNodeExpression const *>( );
			if( op->left ) {
				args.push_back( op->left.get( ) );
			}
			args.push_back( op->right.get( ) );
			(void)call( *op->target, args, nullptr, dest );
			return;
		}
		// A CONST is its value, made here
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e );
		    id ) {
			if( dynamic_cast<ast::ASTNodeStatementClass const *>(
			      id->declaration ) ) {
				// A FUNCTION's name as a value
				construct_default( e.checked_type, dest );
				return;
			}
			if( auto const *c =
			      dynamic_cast<ast::ASTNodeStatementConst const *>( id->declaration );
			    c ) {
				if( check::is_fixed_array( e.checked_type ) ) {
					copy_object( e.checked_type, dest, constant_array( *c ) );
					return;
				}
				if( auto *g = constant_object( *c ); g ) {
					copy_object( e.checked_type, dest, g );
					return;
				}
				auto *handler = begin_constant_value( );
				generate_into( *c->value, dest );
				end_constant_value( *c, handler );
				return;
			}
		}
		// A variable that is not used again is moved.  Any other variable, a
		// member, an element or self is copied
		if( auto *moved = take_moved( e ); moved ) {
			move_object( t, dest, moved );
			return;
		}
		require_copyable( t, &e );
		check_self_value( e );
		copy_object( t, dest, address_of( e ) );
	}

	llvm::Value *
	generate_code_state::object_temporary( ast::ASTNodeExpression const &e ) {
		if( auto const *view = check::view_call( &e ); view ) {
			return view_elements( *view );
		}
		if( auto const *slice = slice_view( &e ); slice ) {
			auto const [data, count] = slice_elements( *slice );
			// See view_elements
			auto *slot = create_local( llvm_type( e.checked_type ), "slice" );
			store_array( slot,
			             data,
			             count,
			             builder.getInt64( static_cast<std::uint64_t>( -1 ) ) );
			return slot;
		}
		auto *slot = create_local(
		  llvm_type( e.checked_type ), "temporary", type_align( e.checked_type ) );
		generate_into( e, slot );
		temporaries.push_back( { slot, e.checked_type, nullptr } );
		return slot;
	}

	ast::ASTNodeExpressionMethodCall const *
	generate_code_state::slice_view( ast::ASTNodeExpression const *e ) const {
		while( auto const *b =
		         dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
			e = b->expression.get( );
		}
		return prog->slice_views.contains( e )
		         ? dynamic_cast<ast::ASTNodeExpressionMethodCall const *>( e )
		         : nullptr;
	}

	ast::ASTNodeExpression const &
	generate_code_state::viewed( ast::ASTNodeExpression const &e ) const {
		if( auto const *view = check::view_call( &e );
		    view and view->params.size( ) >= 2 ) {
			return *view->params[view->params.size( ) - 2];
		}
		auto const *result = &e;
		while( auto const *slice = slice_view( result ) ) {
			result = slice->object.get( );
		}
		return *result;
	}

	llvm::Value *generate_code_state::view_elements(
	  ast::ASTNodeExpressionFunctionCall const &e, bool any_alignment ) {
		// Its last two arguments are where the elements are and how many
		daw_fail_if( e.params.size( ) < 2, "Unexpected arguments of std.sys.view" );
		auto const &source = *e.params[e.params.size( ) - 2];
		auto const st = source.checked_type;
		auto *data = static_cast<llvm::Value *>( nullptr );
		auto *available = static_cast<llvm::Value *>( nullptr );
		if( check::is_array( st ) or check::is_fixed_array( st ) ) {
			auto *array = address_of( source );
			data = array_data( st, array );
			available = array_size( st, array );
		} else {
			data = source.generate_code( *this );
			auto const align =
			  module->getDataLayout( )
			    .getABITypeAlign( llvm_type( element_of( e.checked_type ) ) )
			    .value( );
			if( align > 1 and not any_alignment ) {
				auto *address = builder.CreatePtrToInt( data, builder.getInt64Ty( ) );
				trap_if( builder.CreateIsNotNull( builder.CreateAnd(
				           address, builder.getInt64( align - 1U ) ) ),
				         "view.align" );
			}
		}
		auto *count = generate_as( *e.params.back( ), int64_type( ) );
		trap_if( builder.CreateICmpSLT( count, builder.getInt64( 0 ) ),
		         "view.count" );
		if( available ) {
			trap_if( builder.CreateICmpSGT( count, available ), "view.size" );
		}
		// No array has a capacity of -1, so this is not taken for one that
		// borrows constant elements, whose copies share them.  Nothing destroys it
		auto *slot = create_local( llvm_type( e.checked_type ), "view" );
		store_array(
		  slot, data, count, builder.getInt64( static_cast<std::uint64_t>( -1 ) ) );
		return slot;
	}

	void generate_code_state::construct_default( check::TypePtr t,
	                                             llvm::Value *dest ) {
		if( check::is_fixed_array( t ) ) {
			ensure_object_functions_declared( t );
			if( auto it = init_functions.find( t ); it != init_functions.end( ) ) {
				builder.CreateCall( it->second, { dest } );
			} else if( auto const element = element_of( t );
			           check::is_enum( element ) and
			           element->enum_decl->values.front( ).number != 0 ) {
				auto *type = llvm_type( element );
				for_range( builder.getInt64( 0 ),
				           builder.getInt64(
				             static_cast<std::uint64_t>( check::fixed_count( t ) ) ),
				           false,
				           [&]( llvm::Value *n ) {
					           builder.CreateStore(
					             default_value( element ),
					             builder.CreateInBoundsGEP( type, dest, n ) );
				           } );
			} else {
				builder.CreateMemSet(
				  dest, builder.getInt8( 0 ), object_size( t ), llvm::MaybeAlign( ) );
			}
			return;
		}
		if( check::is_array( t ) ) {
			// An empty array owns no storage
			builder.CreateStore( llvm::Constant::getNullValue( llvm_type( t ) ),
			                     dest );
			return;
		}
		auto const &ci = class_info( t );
		ensure_object_functions_declared( t );
		builder.CreateCall( init_functions.at( t ), { dest } );
		if( ci.default_constructor ) {
			(void)call( *ci.default_constructor, { }, dest );
		} else if( ci.decl->invariant_fn ) {
			emit_invariants( *ci.decl, dest, false );
		}
	}

	void
	generate_code_state::check_self_value( ast::ASTNodeExpression const &e ) {
		auto const *x = &e;
		while( auto const *b =
		         dynamic_cast<ast::ASTNodeExpressionBracketed const *>( x ) ) {
			x = b->expression.get( );
		}
		auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( x );
		// Like a keyword, its case does not matter
		if( in_contract or not id or
		    not llvm::StringRef( id->identifier_name )
		          .equals_insensitive( "self" ) or
		    not check::is_class( x->checked_type ) ) {
			return;
		}
		// In a lambda self is what it captured, so the class is that of its type
		auto const &ci = class_info( x->checked_type );
		if( ci.decl->invariant_fn ) {
			emit_invariants( *ci.decl, address_of( *x ), false );
		}
	}

	void generate_code_state::copy_object( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *src ) {
		require_copyable( t, nullptr );
		// A copy of self can be seen outside the class after self is repaired, so
		// the Invariant has to hold when it is made.  A condition that copies self
		// is checking it already
		if( src == current_me and not in_contract and current_function and
		    current_function->owner and current_function->owner->invariant_fn and
		    t == prog->types.find( current_function->owner->name, 0 ) ) {
			emit_invariants( *current_function->owner, src, false );
		}
		ensure_object_functions_declared( t );
		builder.CreateCall( copy_functions.at( t ), { dest, src } );
	}

	bool generate_code_state::copyable( check::TypePtr t ) const {
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return copyable( element_of( t ) );
		}
		return not check::is_class( t ) or class_info( t ).copyable;
	}

	void
	generate_code_state::require_copyable( check::TypePtr t,
	                                       ast::ASTNodeExpression const *e ) {
		if( copyable( t ) ) {
			return;
		}
		auto const &ci = class_info( prog->types.innermost( t ) );
		auto why = std::string( );
		while( auto const *b =
		         dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
			e = b->expression.get( );
		}
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( e );
		    id ) {
			auto const *decl = id->declaration;
			auto const *param =
			  dynamic_cast<ast::ASTNodeStatementFunctionParam const *>( decl );
			if( prog->member_of.contains( decl ) ) {
				why = std::format( "  {} is a member variable; take( ) moves it out",
				                   id->identifier_name );
			} else if( dynamic_cast<ast::ASTNodeStatementLoopForEach const *>(
			             decl ) ) {
				why = std::format( "  {} is an element; take( ) moves it out",
				                   id->identifier_name );
			} else if( decl == current_function ) {
				why = "  self is not a variable of the function, so it is not moved";
			} else if( param and not param->is_owned ) {
				why = std::format(
				  "  {} is a parameter the function only reads, which belongs to "
				  "the caller",
				  id->identifier_name );
			} else {
				why = std::format( "  {} is used again later, so it is not moved",
				                   id->identifier_name );
			}
		} else if( dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( e ) ) {
			why = "  A member variable is not moved; take( ) moves it out";
		} else if( dynamic_cast<ast::ASTNodeExpressionIndex const *>( e ) ) {
			why = "  An element is not moved; take( ) moves it out";
		}
		auto const where = current_function
		                     ? std::format( "In {}: ", current_function->name )
		                     : std::string( );
		if( ci.is_lambda ) {
			bool const stays = std::any_of(
			  ci.captures.begin( ), ci.captures.end( ), []( auto const &c ) {
				  return c.stays;
			  } );
			impl::do_error( std::format( "{}The {} cannot be copied{}, as {}{}{}",
			                             where,
			                             t->display_name( ),
			                             stays ? " or returned" : "",
			                             ci.not_copyable_reason,
			                             stays or why.empty( ) ? "" : ".",
			                             stays ? "" : why ) );
		}
		impl::do_error( std::format( "{}{} cannot be copied, as {}.{}",
		                             where,
		                             t->display_name( ),
		                             ci.not_copyable_reason,
		                             why ) );
	}

	void generate_code_state::move_object( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *src ) {
		if( check::is_fixed_array( t ) ) {
			// Moving copies the bytes, as for any object, without loading a large
			// array as one value
			builder.CreateMemCpy(
			  dest, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ), object_size( t ) );
			return;
		}
		if( check::is_class( t ) and
		    class_info( t ).decl->layout == ast::ClassLayout::Variant ) {
			// The bytes, without loading the payload's room as integers
			builder.CreateMemCpy(
			  dest, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ), object_size( t ) );
			return;
		}
		if( not check::is_array( t ) and holds_captures( t ) ) {
			require_leavable( t );
			ensure_object_functions_declared( t );
			builder.CreateCall( leave_functions.at( t ), { dest, src } );
			return;
		}
		auto *st = llvm_type( t );
		(void)mark_number( builder.CreateStore(
		  mark_number( builder.CreateLoad( st, src ) ), dest ) );
	}

	void generate_code_state::make_drop_flag( ast::ASTNode const *decl,
	                                          check::TypePtr t ) {
		if( not prog->moved_from.contains( decl ) or not needs_destroy( t ) ) {
			return;
		}
		auto &flag = drop_flags[decl];
		if( not flag ) {
			flag = create_local( builder.getInt1Ty( ), "holds" );
		}
		builder.CreateStore( builder.getTrue( ), flag );
	}

	void generate_code_state::set_holds( ast::ASTNode const *decl, bool holds ) {
		if( auto it = drop_flags.find( decl ); it != drop_flags.end( ) ) {
			builder.CreateStore( builder.getInt1( holds ), it->second );
		}
	}

	llvm::Value *
	generate_code_state::take_moved( ast::ASTNodeExpression const &e ) {
		auto const *inner = &e;
		while( auto const *b =
		         dynamic_cast<ast::ASTNodeExpressionBracketed const *>( inner ) ) {
			inner = b->expression.get( );
		}
		auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( inner );
		if( not id or not prog->moves.contains( id ) ) {
			return nullptr;
		}
		set_holds( id->declaration, false );
		return storage.at( id->declaration );
	}

	bool generate_code_state::needs_destroy( check::TypePtr t ) const {
		switch( check::get_type_info( t ).kind ) {
		case check::TypeKind::Array:
			return true;
		case check::TypeKind::FixedArray:
			return needs_destroy( element_of( t ) );
		case check::TypeKind::Class:
			return class_info( t ).needs_destroy;
		case check::TypeKind::Any:
			return true;
		case check::TypeKind::Boolean:
		case check::TypeKind::SignedInteger:
		case check::TypeKind::UnsignedInteger:
		case check::TypeKind::Float:
		case check::TypeKind::Byte:
		case check::TypeKind::Char8:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Enum:
		case check::TypeKind::Handle:
		case check::TypeKind::Vector:
			return false;
		}
		return false;
	}

	void generate_code_state::destroy_object( check::TypePtr t,
	                                          llvm::Value *object ) {
		ensure_object_functions_declared( t );
		if( auto it = destroy_functions.find( t );
		    it != destroy_functions.end( ) ) {
			builder.CreateCall( it->second, { object } );
		}
	}

	void generate_code_state::push_scope( ) {
		scopes.emplace_back( );
	}

	void generate_code_state::pop_scope( ) {
		scopes.pop_back( );
	}

	void generate_code_state::emit_cleanups( std::size_t depth,
	                                         ast::ASTNode const *skip ) {
		for( auto s = scopes.size( ); s > depth; --s ) {
			// A copy, as running a FINALLY changes the scopes for a while
			auto const objects = scopes[s - 1];
			for( auto it = objects.rbegin( ); it != objects.rend( ); ++it ) {
				if( it->finally ) {
					generate_finally( *it->finally, s - 1 );
					continue;
				}
				if( it->decl != nullptr and it->decl == skip ) {
					continue;
				}
				if( it->invariant_token ) {
					auto *ptr = llvm::PointerType::getUnqual( ctx );
					builder.CreateIntrinsic( llvm::Intrinsic::invariant_end,
					                         { ptr },
					                         { it->invariant_token,
					                           builder.getInt64( it->invariant_size ),
					                           it->object } );
					if( not it->type and not it->error_value ) {
						continue;
					}
				}
				auto const destroy_it = [&] {
					if( it->free_block ) {
						free_boxed( it->object );
					} else if( it->error_value ) {
						destroy_error( it->object );
					} else {
						destroy_object( it->type, it->object );
					}
				};
				if( not it->flag ) {
					destroy_it( );
					continue;
				}
				// Only when it was not moved from
				auto *f = builder.GetInsertBlock( )->getParent( );
				auto *destroy = llvm::BasicBlock::Create( ctx, "destroy", f );
				auto *done = llvm::BasicBlock::Create( ctx, "destroyed", f );
				builder.CreateCondBr(
				  builder.CreateLoad( builder.getInt1Ty( ), it->flag ), destroy, done );
				builder.SetInsertPoint( destroy );
				destroy_it( );
				builder.CreateBr( done );
				builder.SetInsertPoint( done );
			}
		}
	}
} // namespace daw::basically::compile
