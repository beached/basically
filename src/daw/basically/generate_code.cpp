// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/ast.h"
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
	llvm::StructType *generate_code_state::array_type( unsigned rank ) {
		auto const name = rank == 1 ? std::string( "Array" ) : "Array" + std::to_string( rank );
		if( auto *t = llvm::StructType::getTypeByName( ctx, name ); t ) {
			return t;
		}
		// Elements, size, capacity, and requested over-alignment
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		if( rank > 1 ) {
			// Then the size of each dimension
			return llvm::StructType::create( ctx, { ptr, i64, i64, builder.getInt8Ty( ), llvm::ArrayType::get( i64, rank ) }, name );
		}
		return llvm::StructType::create( ctx, { ptr, i64, i64, builder.getInt8Ty( ) }, name );
	}

	llvm::Type *generate_code_state::llvm_type( check::TypePtr t ) {
		auto const info = check::get_type_info( t );
		switch( info.kind ) {
		case check::TypeKind::Boolean:
			return llvm::Type::getInt1Ty( ctx );
		case check::TypeKind::SignedInteger:
		case check::TypeKind::UnsignedInteger:
		case check::TypeKind::Byte:
		case check::TypeKind::Char8:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Enum:
			return llvm::Type::getIntNTy( ctx, info.bits );
		case check::TypeKind::Handle:
			return llvm::PointerType::getUnqual( ctx );
		case check::TypeKind::Float:
			return info.bits == 32 ? llvm::Type::getFloatTy( ctx )
			                       : llvm::Type::getDoubleTy( ctx );
		case check::TypeKind::Array:
			return array_type( t->rank );
		case check::TypeKind::FixedArray:
			// The elements in place, as one dimension
			return llvm::ArrayType::get( llvm_type( element_of( t ) ),
			                             static_cast<std::uint64_t>( check::fixed_count( t ) ) );
		case check::TypeKind::Class:
			return class_type( t );
		case check::TypeKind::Any:
			// The error, with its type
			return error_type( );
		case check::TypeKind::Vector: {
			auto *lane = info.element == check::TypeKind::Float
			               ? ( info.bits == 32 ? llvm::Type::getFloatTy( ctx ) : llvm::Type::getDoubleTy( ctx ) )
			               : llvm::Type::getIntNTy( ctx, info.bits );
			return llvm::FixedVectorType::get( lane, info.lanes );
		}
		}
		not_implemented( );
	}

	llvm::Type *generate_code_state::llvm_param_type( check::TypePtr t ) {
		if( check::passed_by_pointer( t ) ) {
			return llvm::PointerType::getUnqual( ctx );
		}
		return llvm_type( t );
	}

	llvm::Value *generate_code_state::widen( llvm::Value *v, check::TypePtr from,
	                                         check::TypePtr to ) {
		daw_fail_if( not check::implicitly_convertible( from, to ),
		             "Unexpected implicit conversion" );
		if( from == to ) {
			return v;
		}
		if( check::is_vector( to ) ) {
			// A value copied into every lane, widened to the element first
			auto *vector = llvm::cast<llvm::FixedVectorType>( llvm_type( to ) );
			auto *lane = vector->getElementType( );
			if( v->getType( ) != lane ) {
				v = check::lane_is_float( to )  ? builder.CreateFPExt( v, lane )
				    : check::lane_is_signed( to ) ? builder.CreateSExt( v, lane )
				                                  : builder.CreateZExt( v, lane );
			}
			return builder.CreateVectorSplat( vector->getNumElements( ), v );
		}
		auto const info = check::get_type_info( from );
		switch( info.kind ) {
		case check::TypeKind::SignedInteger:
			return builder.CreateSExt( v, llvm_type( to ) );
		case check::TypeKind::UnsignedInteger:
			return builder.CreateZExt( v, llvm_type( to ) );
		case check::TypeKind::Float:
			return builder.CreateFPExt( v, llvm_type( to ) );
		case check::TypeKind::Boolean:
		case check::TypeKind::Byte:
		case check::TypeKind::Char8:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Enum:
		case check::TypeKind::Handle:
		case check::TypeKind::Array:
		case check::TypeKind::FixedArray:
		case check::TypeKind::Class:
		case check::TypeKind::Any:
		case check::TypeKind::Vector:
			break;
		}
		not_implemented( );
	}

	llvm::Value *generate_code_state::generate_as( ast::ASTNodeExpression const &e,
	                                               check::TypePtr to ) {
		auto *v = e.generate_code( *this );
		daw_fail_if( not v, "Expected a value" );
		return widen( v, e.checked_type, to );
	}

	llvm::Value *generate_code_state::default_value( check::TypePtr t ) {
		if( check::is_enum( t ) ) {
			// The first it lists, as 0 need not be one of its values
			return enum_constant( t, t->enum_decl->values.front( ).number );
		}
		return llvm::Constant::getNullValue( llvm_type( t ) );
	}

	namespace {
		/// The variable an assignable expression refers to, for spotting an
		/// object passed both as a MUTABLE argument and a read-only one
		[[nodiscard]] ast::ASTNode const *root_variable( ast::ASTNodeExpression const &e ) {
			if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e ); id ) {
				// A FOREACH element is an element of its group
				if( auto const *fe =
				      dynamic_cast<ast::ASTNodeStatementLoopForEach const *>( id->declaration );
				    fe and fe->group_is_variable ) {
					return root_variable( *fe->group );
				}
				// A CONST is made where it is used, as a literal is, so it is not a
				// variable
				if( dynamic_cast<ast::ASTNodeStatementConst const *>( id->declaration ) ) {
					return nullptr;
				}
				return id->declaration;
			}
			if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
			    ix and not ix->created_element ) {
				return root_variable( *ix->target );
			}
			if( auto const *m = dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( &e );
			    m ) {
				return root_variable( *m->object );
			}
			if( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e );
			    b ) {
				return root_variable( *b->expression );
			}
			return nullptr;
		}
	} // namespace

	ast::ASTNode const *
	generate_code_state::root_of( ast::ASTNodeExpression const &e ) const {
		auto const *root = root_variable( e );
		return root and prog->member_of.contains( root ) ? current_function : root;
	}

	bool generate_code_state::lambda_changes( ast::ASTNodeExpression const &arg,
	                                          ast::ASTNode const *root ) const {
		return lambdas_change( prog->lambdas_in( arg.checked_type ), root );
	}

	bool generate_code_state::callee_changes( ast::ASTNodeStatementFunctionUser const &f, ast::ASTNode const *root ) {
		if( not f.owner ) {
			return false;
		}
		auto it = owner_lambdas.find( f.owner );
		if( it == owner_lambdas.end( ) ) {
			it = owner_lambdas.emplace( f.owner, std::vector<check::class_info const *>( ) ).first;
			for( auto const &[t, ci] : prog->classes ) {
				if( ci.decl == f.owner ) {
					it->second = prog->lambdas_in( t );
					break;
				}
			}
		}
		return lambdas_change( it->second, root );
	}

	bool generate_code_state::lambdas_change( std::vector<check::class_info const *> const &lambdas,
	                                          ast::ASTNode const *root ) const {
		return std::any_of( lambdas.begin( ), lambdas.end( ), [&]( auto const *lc ) {
			return std::any_of( lc->captures.begin( ), lc->captures.end( ), [&]( auto const &c ) {
				return c.changed and root_of( *c.source ) == root;
			} );
		} );
	}

	bool generate_code_state::is_empty_object( check::TypePtr t ) {
		if( not t or not check::is_object( t ) or check::is_array( t ) or needs_destroy( t ) ) {
			return false;
		}
		if( check::is_fixed_array( t ) ) {
			return is_empty_object( element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) or it->second.copy_constructor ) {
			return false;
		}
		return module->getDataLayout( ).getTypeAllocSize( class_type( t ) ) == 0;
	}

	bool generate_code_state::has_copy_constructor( check::TypePtr t ) const {
		if( not t or not check::is_object( t ) ) {
			return false;
		}
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return has_copy_constructor( element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) ) {
			return false;
		}
		if( it->second.copy_constructor ) {
			return true;
		}
		return std::any_of( it->second.members.begin( ), it->second.members.end( ),
		                    [&]( auto const *m ) { return has_copy_constructor( m->checked_type ); } );
	}

	bool generate_code_state::has_fixed_array( check::TypePtr t ) const {
		if( not t or not check::is_object( t ) ) {
			return false;
		}
		if( check::is_fixed_array( t ) ) {
			return true;
		}
		if( check::is_array( t ) ) {
			return false;
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) ) {
			return false;
		}
		return std::any_of( it->second.members.begin( ), it->second.members.end( ),
		                    [&]( auto const *m ) { return has_fixed_array( m->checked_type ); } );
	}

	llvm::Type *generate_code_state::register_object_type( check::TypePtr t ) {
		if( not t or not check::is_class( t ) or is_empty_object( t ) or needs_destroy( t ) or
		    not copyable( t ) or has_copy_constructor( t ) ) {
			return nullptr;
		}
		auto const &layout = module->getDataLayout( );
		auto *st = class_type( t );
		auto const size = layout.getTypeAllocSize( st ).getFixedValue( );
		auto const reg_bytes = layout.getPointerSize( );
		if( size == 0 or size > 2 * reg_bytes ) {
			return nullptr;
		}
		// If the struct has at most 2 scalar leaf fields, passing it directly lets
		// LLVM place each field in its natural register class (GPR or FP/SIMD).
		// With more fields (e.g. 4 Bytes), pack into 1-2 integer registers so LLVM
		// does not expand each field into its own argument register
		unsigned leaves = 0;
		auto count_leaves = [&]( auto &self, llvm::Type *ty ) -> void {
			if( leaves > 2 ) {
				return;
			}
			if( auto *sub = llvm::dyn_cast<llvm::StructType>( ty ) ) {
				for( auto *elem : sub->elements( ) ) {
					self( self, elem );
				}
			} else if( auto *arr = llvm::dyn_cast<llvm::ArrayType>( ty ) ) {
				if( arr->getNumElements( ) > 2 ) {
					leaves = 3;
					return;
				}
				for( std::uint64_t i = 0; i < arr->getNumElements( ); ++i ) {
					self( self, arr->getElementType( ) );
				}
			} else {
				++leaves;
			}
		};
		count_leaves( count_leaves, st );
		if( leaves <= 2 ) {
			return st;
		}
		if( size <= reg_bytes ) {
			return llvm::IntegerType::get( ctx, static_cast<unsigned>( size * 8 ) );
		}
		return llvm::StructType::get(
		  ctx,
		  { llvm::IntegerType::get( ctx, static_cast<unsigned>( reg_bytes * 8 ) ),
		    llvm::IntegerType::get( ctx, static_cast<unsigned>( ( size - reg_bytes ) * 8 ) ) },
		  true );
	}

	llvm::Value *generate_code_state::load_register_object( check::TypePtr t, llvm::Value *address ) {
		auto *reg_t = register_object_type( t );
		auto const align = module->getDataLayout( ).getABITypeAlign( class_type( t ) );
		return builder.CreateAlignedLoad( reg_t, address, align );
	}

	void generate_code_state::store_register_object( check::TypePtr t, llvm::Value *value,
	                                                 llvm::Value *address ) {
		auto const align = module->getDataLayout( ).getABITypeAlign( class_type( t ) );
		builder.CreateAlignedStore( value, address, align );
	}

	bool generate_code_state::passes_result( ast::ASTNodeStatementFunctionUser const &f ) {
		return f.checked_result_type and check::is_object( f.checked_result_type ) and
		       not is_empty_object( f.checked_result_type );
	}

	bool generate_code_state::passes_me( ast::ASTNodeStatementFunctionUser const &f ) {
		return f.owner and not is_empty_object( prog->types.find( f.owner->name, 0 ) );
	}

	bool generate_code_state::passes_me_by_value( ast::ASTNodeStatementFunctionUser const &f ) {
		if( not passes_me( f ) or f.mutates_me or f.is_constructor or f.is_destructor ) {
			return false;
		}
		auto const owner_t = prog->types.find( f.owner->name, 0 );
		if( f.is_unsafe and has_fixed_array( owner_t ) ) {
			return false;
		}
		return register_object_type( owner_t ) != nullptr;
	}

	bool generate_code_state::passes_param( ast::ASTNodeStatementFunctionParam const &p ) {
		return not is_empty_object( p.checked_type );
	}

	bool generate_code_state::passes_param_by_value( ast::ASTNodeStatementFunctionUser const &f,
	                                                 ast::ASTNodeStatementFunctionParam const &p ) {
		if( p.is_mutable or not passes_param( p ) ) {
			return false;
		}
		if( f.is_unsafe and has_fixed_array( p.checked_type ) ) {
			return false;
		}
		return register_object_type( p.checked_type ) != nullptr;
	}

	llvm::Value *generate_code_state::call(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<ast::ASTNodeExpression const *> const &args, llvm::Value *me,
	  llvm::Value *sret, ast::ASTNode const *me_root, bool never_inline ) {
		return call_with( f, argument_values( f, args, me_root, true, me ), me, sret, true, never_inline );
	}

	llvm::Value *generate_code_state::llvm_intrinsic( ast::ASTNodeStatementFunctionUser const &f,
	                                                  std::vector<llvm::Value *> const &arguments ) {
		auto const &name = f.intrinsic;
		auto const describe = std::format( "INTRINSIC \"{}\" of {}", name, f.name );
		auto const id = llvm::Intrinsic::lookupIntrinsicID( name );
		if( id == llvm::Intrinsic::not_intrinsic ) {
			impl::do_error( describe + " is not one of LLVM's intrinsics" );
		}
		auto params = std::vector<llvm::Type *>( );
		for( auto const &param : f.params ) {
			params.push_back( llvm_type( param->checked_type ) );
		}
		auto *result_type = f.checked_result_type ? llvm_type( f.checked_result_type )
		                                          : llvm::Type::getVoidTy( ctx );
		auto *type = llvm::FunctionType::get( result_type, params, false );
		auto show = []( llvm::Type const *t ) {
			auto text = std::string( );
			auto out = llvm::raw_string_ostream( text );
			t->print( out );
			return text;
		};
		// The types of an overloaded intrinsic, such as llvm.ctpop's, come from
		// the declaration
		auto overloads = llvm::SmallVector<llvm::Type *>( );
		if( not llvm::Intrinsic::getIntrinsicSignature( id, type, overloads ) ) {
			auto const expected = llvm::Intrinsic::isOverloaded( id )
			                        ? std::string( ", for any of the types it is overloaded for" )
			                        : ": LLVM's is " + show( llvm::Intrinsic::getType( ctx, id ) );
			impl::do_error( std::format( "{} is declared as {}, which is not its signature{}", describe,
			                             show( type ), expected ) );
		}
		auto *declaration = llvm::Intrinsic::getOrInsertDeclaration( module.get( ), id, overloads );
		if( name != llvm::Intrinsic::getBaseName( id ) and declaration->getName( ) != name ) {
			impl::do_error( std::format( "{}: for the declared types, LLVM's name is {}", describe,
			                             declaration->getName( ).str( ) ) );
		}
		// Another target's intrinsic cannot be compiled.  The function calling it
		// is an error unless it is unused, e.g. in a branch for another target
		if( llvm::Intrinsic::isTargetIntrinsic( id ) ) {
			auto const prefix = std::string_view( name ).substr( 5 ).substr( 0, std::string_view( name ).substr( 5 ).find( '.' ) );
			auto const target = llvm::Triple::getArchTypePrefix( module->getTargetTriple( ).getArch( ) );
			if( prefix != std::string_view( target.data( ), target.size( ) ) ) {
				unsupported.emplace_back( builder.GetInsertBlock( )->getParent( ),
				                          std::format( "{} is for {} CPUs, not {}", describe, prefix,
				                                       module->getTargetTriple( ).str( ) ) );
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				return result_type->isVoidTy( ) ? nullptr : llvm::PoisonValue::get( result_type );
			}
		}
		for( unsigned n = 0; n < arguments.size( ); ++n ) {
			if( declaration->hasParamAttribute( n, llvm::Attribute::ImmArg ) and
			    not llvm::isa<llvm::Constant>( arguments[n] ) ) {
				impl::do_error( std::format( "Argument {} of {} must be a constant, as LLVM needs its value "
				                             "when compiling",
				                             n + 1U, f.name ) );
			}
		}
		return builder.CreateCall( declaration, arguments );
	}

	namespace {
		/// The result of a call.  Without optimizing, LLVM 21 cannot generate code
		/// for AVX-512 that passes a mask one call gave to another, unless
		/// something is done to it in between.  This is nothing once optimized
		[[nodiscard]] llvm::Value *through_bits( llvm::IRBuilder<> &b, llvm::Value *result ) {
			auto *type = result ? llvm::dyn_cast<llvm::FixedVectorType>( result->getType( ) ) : nullptr;
			if( not type or not type->getElementType( )->isIntegerTy( 1 ) ) {
				return result;
			}
			return b.CreateBitCast( b.CreateBitCast( result, b.getIntNTy( type->getNumElements( ) ) ), type );
		}
		[[nodiscard]] std::string shown_name( ast::ASTNodeStatementFunctionUser const &f );

		[[nodiscard]] std::string escape_printf( std::string_view text ) {
			std::string result;
			result.reserve( text.size( ) );
			for( char c : text ) {
				result.push_back( c );
				if( c == '%' ) {
					result.push_back( '%' );
				}
			}
			return result;
		}

		[[nodiscard]] std::string contract_header( char const *kind, std::string const &cond_text,
		                                           std::string const &owner_name, bool place_has_owner ) {
			auto const clause = cond_text.empty( ) ? std::string( kind ) : std::format( "{}( {} )", kind, cond_text );
			if( place_has_owner ) {
				return std::format( "{} failed", clause );
			}
			return std::format( "{} failed in {}", clause, owner_name );
		}
	} // namespace

	llvm::Value *generate_code_state::inline_contract_getter(
	  ast::ASTNodeStatementFunctionUser const &getter,
	  std::vector<ast::ASTNodeExpression const *> const &args, llvm::Value *me, llvm::Value *sret ) {
		auto const values = argument_values( getter, args );
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto *saved_me = std::exchange( current_me, me );
		if( getter.owner ) {
			saved.emplace_back( &getter, std::exchange( storage[&getter], me ) );
		}
		for( std::size_t i = 0; i < getter.params.size( ); ++i ) {
			auto const &param = *getter.params[i];
			auto *val = values[i];
			if( not param.is_mutable and not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot = create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( val, slot );
				val = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], val ) );
		}
		auto const &ret = dynamic_cast<ast::ASTNodeStatementReturn const &>( *getter.body->body[0] );
		auto const result_t = getter.checked_result_type;
		llvm::Value *result = nullptr;
		if( check::is_object( result_t ) ) {
			auto *slot = sret ? sret : create_local( llvm_type( result_t ), "getter" );
			generate_into( *ret.expression, slot );
			if( not sret ) {
				temporaries.push_back( { slot, result_t, nullptr } );
			}
			result = slot;
		} else {
			result = generate_as( *ret.expression, result_t );
		}
		current_me = saved_me;
		for( auto const &[decl, val] : saved ) {
			if( val ) {
				storage[decl] = val;
			} else {
				storage.erase( decl );
			}
		}
		return result;
	}

	void generate_code_state::emit_contracts( ast::ASTNodeStatementFunctionUser const &f, bool post,
	                                          llvm::Value *result, std::vector<llvm::Value *> const *arguments,
	                                          llvm::Value *me ) {
		bool const caller = arguments != nullptr;
		if( std::ranges::none_of( f.contracts, [&]( auto const &c ) { return c.post == post; } ) ) {
			return;
		}
		// Recursive calls temporarily rebind the very declarations in use by the caller.
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto bind = [&]( auto const &param, llvm::Value *value ) {
			if( not param.is_mutable and not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot = create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( value, slot );
				value = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], value ) );
		};
		auto *saved_me = current_me;
		if( caller ) {
			current_me = me;
			if( me ) {
				saved.emplace_back( &f, std::exchange( storage[&f], me ) );
			}
			for( std::size_t i = 0; i < f.params.size( ); ++i ) {
				bind( *f.params[i], arguments->at( i ) );
			}
		}
		if( post and f.contract_result ) {
			bind( *f.contract_result, result );
		}
		for( auto const &c : f.contracts ) {
			if( c.post != post or ( caller and not c.caller_visible ) or
			    ( caller == post and not c.assumable ) or
			    ( not caller and post and ast::is_system( f.file ) and not check_std_post ) ) {
				continue;
			}
			auto *saved_known_slot = contract_known_slot;
			bool const saved_in_contract = in_contract;
			llvm::Value *known_slot = nullptr;
			if( caller == post and c.uses_string_size ) {
				known_slot = create_local( builder.getInt1Ty( ), "contract.known" );
				builder.CreateStore( builder.getTrue( ), known_slot );
			}
			contract_known_slot = known_slot;
			in_contract = true;
			auto const mark = temporaries.size( );
			auto *condition = c.condition->generate_code( *this );
			flush_temporaries( mark );
			contract_known_slot = saved_known_slot;
			in_contract = saved_in_contract;
			if( caller != post ) {
				if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
				    known and not known->isZero( ) ) {
					continue;
				}
				auto const name = post ? "Post" : "Pre";
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *stop = llvm::BasicBlock::Create( ctx, name, fn );
				auto *cont = llvm::BasicBlock::Create( ctx, std::string( name ) + ".ok", fn );
				builder.CreateCondBr( condition, cont, stop );
				builder.SetInsertPoint( stop );
				auto const display = shown_name( f );
				auto const owner = display.empty( ) ? f.name : display;
				bool const place_has_owner = caller and ast::is_system( f.file );
				if( evaluating ) {
					auto const header = contract_header( name, c.condition_text, owner, false );
					if( c.message and c.message_args.empty( ) ) {
						forbidden( std::format( "it reached a precondition violation: {}: {}", header, c.format ), false );
					} else {
						forbidden( std::format( "it reached a precondition violation: {}", header ), false );
					}
				} else {
					auto *at = place( place_has_owner ? &f : nullptr );
					auto const header = contract_header( name, c.condition_text, owner, place_has_owner );
					if( not c.message_args.empty( ) ) {
						auto numbers = std::vector<llvm::Value *>( );
						numbers.reserve( c.message_args.size( ) );
						auto const arg_mark = temporaries.size( );
						in_contract = true;
						for( auto const &arg : c.message_args ) {
							numbers.push_back( generate_as( *arg, int64_type( ) ) );
						}
						in_contract = saved_in_contract;
						flush_temporaries( arg_mark );
						auto const fmt = place_has_owner ? c.format
						                                 : std::format( "{}: {}", escape_printf( header ), c.format );
						trap_with( fmt, std::move( numbers ), at );
					} else if( c.message ) {
						auto const text = place_has_owner ? c.format : std::format( "{}: {}", header, c.format );
						trap( text, at );
					} else {
						trap( header, at );
					}
				}
				builder.CreateUnreachable( );
				builder.SetInsertPoint( cont );
			} else {
				if( known_slot ) {
					auto *known = builder.CreateLoad( builder.getInt1Ty( ), known_slot, "known" );
					condition = builder.CreateOr( builder.CreateNot( known ), condition );
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *ok = llvm::BasicBlock::Create( ctx, "contract.ok", fn );
				auto *impossible = llvm::BasicBlock::Create( ctx, "contract.unreachable", fn );
				builder.CreateCondBr( condition, ok, impossible );
				builder.SetInsertPoint( impossible );
				builder.CreateUnreachable( );
				builder.SetInsertPoint( ok );
			}
		}
		current_me = saved_me;
		for( auto const &[decl, value] : saved ) {
			if( value ) {
				storage[decl] = value;
			} else {
				storage.erase( decl );
			}
		}
	}

	std::vector<std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>>
	generate_code_state::capture_contract_old( ast::ASTNodeStatementFunctionUser const &f,
	                                           std::vector<llvm::Value *> const *arguments,
	                                           llvm::Value *me ) {
		bool const caller = arguments != nullptr;
		if( not caller and ast::is_system( f.file ) and not check_std_post ) {
			return { };
		}
		bool const has_any = std::ranges::any_of( f.contracts, [&]( auto const &c ) {
			if( not c.post ) {
				return false;
			}
			if( caller ) {
				return c.caller_visible and c.assumable and not c.old_exprs.empty( );
			}
			return not c.old_exprs.empty( ) or not c.message_old_exprs.empty( );
		} );
		if( not has_any ) {
			return { };
		}
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto bind = [&]( auto const &param, llvm::Value *value ) {
			if( not param.is_mutable and not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot = create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( value, slot );
				value = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], value ) );
		};
		auto *saved_me = current_me;
		if( caller ) {
			current_me = me;
			if( me ) {
				saved.emplace_back( &f, std::exchange( storage[&f], me ) );
			}
			for( std::size_t i = 0; i < f.params.size( ); ++i ) {
				bind( *f.params[i], arguments->at( i ) );
			}
		}
		std::vector<std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>> saved_old;
		bool const saved_in_contract = in_contract;
		auto capture_one = [&]( ast::ASTNodeExpressionFunctionCall const *old_call ) {
			auto const t = old_call->checked_type;
			auto *slot = create_local( llvm_type( t ), "old" );
			in_contract = true;
			auto const mark = temporaries.size( );
			if( check::is_object( t ) ) {
				generate_into( *old_call->params[0], slot );
				add_cleanup( slot, t, nullptr );
			} else {
				auto *val = generate_as( *old_call->params[0], t );
				builder.CreateStore( val, slot );
			}
			flush_temporaries( mark );
			in_contract = saved_in_contract;
			auto const it = old_values.find( old_call );
			saved_old.emplace_back( old_call, it == old_values.end( ) ? nullptr : it->second );
			old_values[old_call] = slot;
		};
		for( auto const &c : f.contracts ) {
			if( not c.post ) {
				continue;
			}
			if( caller ) {
				if( not c.caller_visible or not c.assumable ) {
					continue;
				}
				for( auto const *old_call : c.old_exprs ) {
					capture_one( old_call );
				}
			} else {
				for( auto const *old_call : c.old_exprs ) {
					capture_one( old_call );
				}
				for( auto const *old_call : c.message_old_exprs ) {
					capture_one( old_call );
				}
			}
		}
		current_me = saved_me;
		for( auto const &[decl, value] : saved ) {
			if( value ) {
				storage[decl] = value;
			} else {
				storage.erase( decl );
			}
		}
		return saved_old;
	}

	void generate_code_state::restore_contract_old(
	  std::vector<std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>> const &saved ) {
		for( auto const &[node, value] : saved ) {
			if( value ) {
				old_values[node] = value;
			} else {
				old_values.erase( node );
			}
		}
	}

	void generate_code_state::emit_invariants( ast::ASTNodeStatementClass const &cls, llvm::Value *me,
	                                           bool assume, bool is_caller ) {
		if( not cls.invariant_fn or cls.invariant_fn->contracts.empty( ) ) {
			return;
		}
		if( not assume and ast::is_system( cls.file ) and not check_std_post ) {
			return;
		}
		auto const &inv = *cls.invariant_fn;
		auto *saved_me = std::exchange( current_me, me );
		auto *prev_slot = std::exchange( storage[&inv], me );
		auto emit_one = [&]( ast::ASTNodeStatementFunctionUser::Contract const &c ) {
			auto *saved_known_slot = contract_known_slot;
			bool const saved_in_contract = in_contract;
			llvm::Value *known_slot = nullptr;
			if( assume and c.uses_string_size ) {
				known_slot = create_local( builder.getInt1Ty( ), "invariant.known" );
				builder.CreateStore( builder.getTrue( ), known_slot );
			}
			contract_known_slot = known_slot;
			in_contract = true;
			auto const mark = temporaries.size( );
			auto *condition = c.condition->generate_code( *this );
			flush_temporaries( mark );
			contract_known_slot = saved_known_slot;
			in_contract = saved_in_contract;
			if( not assume ) {
				if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
				    known and not known->isZero( ) ) {
					return;
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *stop = llvm::BasicBlock::Create( ctx, "Invariant", fn );
				auto *cont = llvm::BasicBlock::Create( ctx, "Invariant.ok", fn );
				builder.CreateCondBr( condition, cont, stop );
				builder.SetInsertPoint( stop );
				bool const place_has_owner = is_caller and ast::is_system( cls.file );
				if( evaluating ) {
					auto const header = contract_header( "Invariant", c.condition_text, cls.name, false );
					if( c.message and c.message_args.empty( ) ) {
						forbidden( std::format( "it reached a precondition violation: {}: {}", header, c.format ), false );
					} else {
						forbidden( std::format( "it reached a precondition violation: {}", header ), false );
					}
				} else {
					auto *at = place( place_has_owner ? &inv : nullptr );
					auto const header = contract_header( "Invariant", c.condition_text, cls.name, place_has_owner );
					if( not c.message_args.empty( ) ) {
						auto numbers = std::vector<llvm::Value *>( );
						numbers.reserve( c.message_args.size( ) );
						auto const arg_mark = temporaries.size( );
						in_contract = true;
						for( auto const &arg : c.message_args ) {
							numbers.push_back( generate_as( *arg, int64_type( ) ) );
						}
						in_contract = saved_in_contract;
						flush_temporaries( arg_mark );
						auto const fmt = place_has_owner ? c.format
						                                 : std::format( "{}: {}", escape_printf( header ), c.format );
						trap_with( fmt, std::move( numbers ), at );
					} else if( c.message ) {
						auto const text = place_has_owner ? c.format : std::format( "{}: {}", header, c.format );
						trap( text, at );
					} else {
						trap( header, at );
					}
				}
				builder.CreateUnreachable( );
				builder.SetInsertPoint( cont );
			} else {
				if( known_slot ) {
					auto *known = builder.CreateLoad( builder.getInt1Ty( ), known_slot, "known" );
					condition = builder.CreateOr( builder.CreateNot( known ), condition );
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *ok = llvm::BasicBlock::Create( ctx, "invariant.ok", fn );
				auto *impossible = llvm::BasicBlock::Create( ctx, "invariant.unreachable", fn );
				builder.CreateCondBr( condition, ok, impossible );
				builder.SetInsertPoint( impossible );
				builder.CreateUnreachable( );
				builder.SetInsertPoint( ok );
			}
		};
		if( assume ) {
			for( auto const &c : inv.contracts ) {
				if( c.assumable ) {
					emit_one( c );
				}
			}
		} else {
			// Check assumable clauses first so any Tier-2 method called by a later
			// invariant clause can safely rely on them.
			for( auto const &c : inv.contracts ) {
				if( c.assumable ) {
					emit_one( c );
				}
			}
			for( auto const &c : inv.contracts ) {
				if( not c.assumable ) {
					emit_one( c );
				}
			}
		}
		current_me = saved_me;
		if( prev_slot ) {
			storage[&inv] = prev_slot;
		} else {
			storage.erase( &inv );
		}
	}

	llvm::Value *generate_code_state::call_with( ast::ASTNodeStatementFunctionUser const &f,
	                                             std::vector<llvm::Value *> const &arguments,
	                                             llvm::Value *me, llvm::Value *sret,
	                                             bool owned, bool never_inline ) {
		if( std::string_view( f.intrinsic ).starts_with( "llvm." ) ) {
			// Called where it is used, so that arguments LLVM needs as constants
			// are constants
			return llvm_intrinsic( f, arguments );
		}
		if( f.intrinsic == "bit_cast" ) {
			// Here rather than in the function, so that the error is where it is
			// used
			auto const from = f.params[0]->checked_type;
			auto const to = f.checked_result_type;
			if( alloc_size( from ) != alloc_size( to ) ) {
				impl::do_error( std::format( "std.bit_cast needs types of the same size, but {} is {} bytes and {} is {}",
				                             from->display_name( ), alloc_size( from ), to->display_name( ), alloc_size( to ) ) );
			}
		}
		auto values = std::vector<llvm::Value *>( );
		bool const object_result =
		  f.checked_result_type and check::is_object( f.checked_result_type );
		llvm::Value *result_slot = nullptr;
		if( object_result ) {
			result_slot =
			  sret ? sret : create_local( llvm_type( f.checked_result_type ), "result" );
			if( passes_result( f ) ) {
				values.push_back( result_slot );
			}
		}
		llvm::Value *me_val = nullptr;
		if( f.owner ) {
			daw_fail_if( not me, "A member function needs an object" );
			if( passes_me( f ) ) {
				if( passes_me_by_value( f ) ) {
					me_val = load_register_object( prog->types.find( f.owner->name, 0 ), me );
					values.push_back( me_val );
				} else {
					values.push_back( me );
				}
			}
		}
		if( f.intrinsic == "read_as" or f.intrinsic == "write_as" ) {
			bool const is_read = f.intrinsic == "read_as";
			auto const plain_t = is_read ? f.checked_result_type : f.params[0]->checked_type;
			auto const array_t = f.params[is_read ? 0U : 1U]->checked_type;
			auto *array = arguments[is_read ? 0U : 1U];
			auto *start = arguments[is_read ? 1U : 2U];
			auto *count = builder.getInt64( alloc_size( plain_t ) );
			auto *size = array_size( array_t, array );
			auto *outside = builder.CreateOr( builder.CreateICmpUGT( start, size ),
			                                  builder.CreateICmpULT( builder.CreateSub( size, start ), count ) );
			trap_if( outside, "bytes.range", "%lld bytes from index %lld out of range for size %lld",
			         { count, start, size }, place( &f ) );
		}
		if( not owned ) {
			emit_contracts( f, false, nullptr, &arguments, me );
		}
		auto loaded_args = std::vector<llvm::Value *>( arguments.size( ), nullptr );
		for( std::size_t n = 0; n < arguments.size( ); ++n ) {
			auto const &param = *f.params[n];
			if( not passes_param( param ) ) {
				// An empty object, which the function has a stand-in for
				continue;
			}
			if( passes_param_by_value( f, param ) ) {
				loaded_args[n] = load_register_object( param.checked_type, arguments[n] );
				values.push_back( loaded_args[n] );
			} else if( param.is_owned and not owned ) {
				// The function destroys what it is given
				auto *copy = create_local( llvm_type( param.checked_type ), "owned" );
				copy_object( param.checked_type, copy, arguments[n] );
				values.push_back( copy );
			} else {
				values.push_back( arguments[n] );
			}
		}
		// The function now owns what was built for its owned parameters
		std::erase_if( temporaries, [&]( cleanup const &c ) {
			return c.owned_argument and std::find( values.begin( ), values.end( ), c.object ) != values.end( );
		} );
		bool const throws = can_throw( f );
		if( throws ) {
			values.push_back( current_error_slot( ) );
		}
		if( passes_place( f ) ) {
			values.push_back( place( &f ) );
		}
		if( evaluating and not functions.contains( &f ) ) {
			// A function that is still being checked, as it has the CONST
			forbidden( std::format( "it uses {}, which is still being checked", f.name ) );
			auto *t = f.checked_result_type and not check::is_object( f.checked_result_type )
			            ? llvm_type( f.checked_result_type )
			            : nullptr;
			return t ? llvm::PoisonValue::get( t ) : nullptr;
		}
		auto const saved_old = capture_contract_old( f, &arguments, me );
		auto *made = builder.CreateCall( functions.at( &f ), values );
		if( never_inline ) {
			made->addFnAttr( llvm::Attribute::NoInline );
		}
		llvm::Value *result = made;
		if( throws ) {
			auto const outcome = split_outcome( result );
			check_error( outcome.failed, can_throw_trace( f ) );
			result = outcome.result;
		}
		bool const has_caller_post = std::ranges::any_of( f.contracts, []( auto const &c ) {
			return c.post and c.caller_visible and c.assumable;
		} );
		if( has_caller_post and
		    ( me_val or std::ranges::any_of( loaded_args, []( llvm::Value *v ) { return v != nullptr; } ) ) ) {
			auto post_args = arguments;
			auto *post_me = me;
			if( me_val ) {
				auto const owner_t = prog->types.find( f.owner->name, 0 );
				post_me = create_local( llvm_type( owner_t ), "self.post" );
				store_register_object( owner_t, me_val, post_me );
			}
			for( std::size_t n = 0; n < loaded_args.size( ); ++n ) {
				if( loaded_args[n] ) {
					auto const t = f.params[n]->checked_type;
					post_args[n] = create_local( llvm_type( t ), "arg.post" );
					store_register_object( t, loaded_args[n], post_args[n] );
				}
			}
			emit_contracts( f, true, object_result ? result_slot : result, &post_args, post_me );
		} else {
			emit_contracts( f, true, object_result ? result_slot : result, &arguments, me );
		}
		restore_contract_old( saved_old );
		if( f.owner and f.owner->invariant_fn and
		    ( f.is_constructor or
		      ( not f.is_destructor and f.access != ast::Access::Private and f.mutates_me ) ) ) {
			emit_invariants( *f.owner, me, true, true );
		}
		if( not object_result ) {
			return through_bits( builder, result );
		}
		if( not sret ) {
			temporaries.push_back( { result_slot, f.checked_result_type, nullptr } );
		}
		return result_slot;
	}

	std::vector<llvm::Value *> generate_code_state::argument_values(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<ast::ASTNodeExpression const *> const &args,
	  ast::ASTNode const *me_root, bool owned, llvm::Value *me ) {
		auto values = std::vector<llvm::Value *>( );
		// Owned copies of variables, made once every argument is evaluated, so
		// that the function sees them as they are when it is called, as it does
		// those it reads through a pointer
		auto deferred = std::vector<std::tuple<check::TypePtr, llvm::Value *, llvm::Value *>>( );
		auto argument = [&]( std::size_t n ) -> ast::ASTNodeExpression const & {
			// A left out argument is the parameter's default value
			return n < args.size( ) ? *args[n] : *f.params[n]->default_value;
		};
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			auto const &param = *f.params[n];
			auto const &arg = argument( n );
			if( param.is_mutable ) {
				// The checking pass made sure the argument is assignable
				values.push_back( address_of( arg ) );
				continue;
			}
			if( check::is_fixed_array( arg.checked_type ) and check::is_array( param.checked_type ) ) {
				// A fixed array seen as an array of its elements: a view of them,
				// which is never destroyed.  A copy when the function owns it, when
				// the same object is also a MUTABLE argument, or when arrays of the
				// type can borrow from read-only data, as a copy of a view would
				// then borrow from the stack
				auto const *root = root_of( arg );
				bool aliased = root and ( ( f.mutates_me and root == me_root ) or callee_changes( f, root ) );
				for( std::size_t m = 0; m < f.params.size( ) and root; ++m ) {
					aliased = aliased or ( f.params[m]->is_mutable and root_of( argument( m ) ) == root ) or
					          lambda_changes( argument( m ), root );
				}
				bool const gives = owned and param.is_owned;
				bool const copy = gives or aliased or can_borrow( param.checked_type );
				auto *slot = fixed_as_array( arg.checked_type, address_of( arg ), param.checked_type, copy );
				if( copy ) {
					auto c = cleanup{ slot, param.checked_type, nullptr };
					c.owned_argument = gives;
					temporaries.push_back( std::move( c ) );
				}
				values.push_back( slot );
				continue;
			}
			if( passes_param_by_value( f, param ) ) {
				// Passed by value in registers, so no aliasing or owned copy is needed
				(void)take_moved( arg );
				values.push_back( address_of( arg ) );
				continue;
			}
			if( owned and param.is_owned ) {
				// The function is given its own object: a variable that is not used
				// again, or one built for it
				// Until the call, an error in a later argument destroys it
				auto pending = [&]( llvm::Value *object ) {
					auto c = cleanup{ object, param.checked_type, nullptr };
					c.owned_argument = true;
					temporaries.push_back( std::move( c ) );
				};
				if( auto *moved = take_moved( arg ); moved ) {
					pending( moved );
					values.push_back( moved );
					continue;
				}
				auto *copy = create_local( llvm_type( param.checked_type ), "owned" );
				if( root_of( arg ) ) {
					require_copyable( param.checked_type, &arg );
					deferred.emplace_back( param.checked_type, copy, address_of( arg ) );
				} else {
					generate_into( arg, copy );
					pending( copy );
				}
				values.push_back( copy );
				continue;
			}
			if( check::is_object( param.checked_type ) ) {
				// Passed as a read-only pointer, unless the same object is also a
				// MUTABLE argument, or is the object of a member function that
				// changes it, which could change it during the call.  A view of an
				// array is part of that array
				auto const *root = root_of( viewed( arg ) );
				bool aliased = root and ( ( f.mutates_me and root == me_root ) or callee_changes( f, root ) );
				for( std::size_t m = 0; m < f.params.size( ) and root; ++m ) {
					aliased = aliased or ( f.params[m]->is_mutable and
					                       root_of( argument( m ) ) == root ) or
					          lambda_changes( argument( m ), root );
				}
				if( aliased ) {
					require_copyable( param.checked_type, &arg );
					auto *copy = create_local( llvm_type( param.checked_type ), "copy" );
					copy_object( param.checked_type, copy, address_of( arg ) );
					temporaries.push_back( { copy, param.checked_type, nullptr } );
					values.push_back( copy );
				} else {
					values.push_back( address_of( arg ) );
				}
				continue;
			}
			values.push_back( generate_as( arg, param.checked_type ) );
		}
		if( owned and not f.contracts.empty( ) ) {
			auto inputs = values;
			for( auto const &[t, copy, source] : deferred ) {
				std::replace( inputs.begin( ), inputs.end( ), copy, source );
			}
			emit_contracts( f, false, nullptr, &inputs, me );
		}
		for( auto const &[t, copy, source] : deferred ) {
			copy_object( t, copy, source );
		}
		return values;
	}

	llvm::AllocaInst *generate_code_state::create_local( llvm::Type *t,
	                                                     daw::string_view name,
	                                                     std::uint64_t alignment ) {
		auto const &layout = module->getDataLayout( );
		auto const bytes = layout.getTypeAllocSize( t ).getFixedValue( );
		if( stack_limit != 0 and bytes > stack_limit ) {
			impl::do_error( std::format( "This needs {} bytes on the stack, more than the limit of {}.  Keep a "
			                             "large fixed array in an array whose size can change, such as "
			                             "Byte[n], or raise the limit with --stack-limit=bytes",
			                             bytes, stack_limit ) );
		}
		if( alignment != 0 ) {
			auto const natural = layout.getABITypeAlign( t ).value( );
			if( alignment < natural ) {
				impl::do_error( std::format( "Local alignment {} is less than the type alignment {}",
				                             alignment, natural ) );
			}
			if( alignment > llvm::Value::MaximumAlignment ) {
				impl::do_error( std::format( "Local alignment {} exceeds the maximum alignment {}",
				                             alignment, llvm::Value::MaximumAlignment ) );
			}
			if( bytes != 0 and stack_limit != 0 and alignment - natural > stack_limit - bytes ) {
				impl::do_error( std::format( "Local alignment {} can exceed the stack limit of {} bytes",
				                             alignment, stack_limit ) );
			}
		}
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto &entry = f->getEntryBlock( );
		auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
		auto *slot = entry_builder.CreateAlloca( t, nullptr, static_cast<std::string_view>( name ) );
		if( alignment != 0 ) {
			slot->setAlignment( llvm::Align( alignment ) );
		}
		return slot;
	}

	namespace {
		/// What a check that failed says
		[[nodiscard]] std::string describe_check( std::string_view name ) {
			static constexpr std::pair<std::string_view, std::string_view> messages[] = {
			  { "div.zero", "division by zero" },
			  { "int.overflow", "integer overflow" },
			  { "shift.range", "shift by a negative amount, or by at least the width of the type" },
			  { "as.range", "value does not fit the type it is converted to" },
			  { "as.codepoint", "number is not a Unicode scalar value" },
			  { "as.enum", "number is not a value of the enum" },
			  { "pop.empty", "pop of an empty array" },
			  { "resize.negative", "resize to a negative size" },
			  { "reserve.negative", "reserve of a negative size" },
			  { "array.count", "array size is negative or too large" },
			  { "alloc.size", "array size is too large" },
			  { "alloc.failed", "out of memory" },
			  { "utf8.invalid", "text is not valid UTF-8" } };
			for( auto const &[check, message] : messages ) {
				if( check == name ) {
					return std::string( message );
				}
			}
			return std::format( "precondition violation ({})", name );
		}

		/// The name the program knows a function by, or nothing for those that the
		/// library has for itself
		[[nodiscard]] std::string shown_name( ast::ASTNodeStatementFunctionUser const &f ) {
			auto name = std::string_view( f.name );
			for( auto const prefix : { std::string_view( "__integer_" ), std::string_view( "__vector_" ),
			                           std::string_view( "__array_" ), std::string_view( "__float_" ) } ) {
				if( name.starts_with( prefix ) ) {
					name.remove_prefix( prefix.size( ) );
				}
			}
			if( name.empty( ) or name.starts_with( "__" ) or name.find( ".__" ) != std::string_view::npos or
			    std::string_view( f.intrinsic ).starts_with( "trap" ) ) {
				return { };
			}
			if( f.owner and std::string_view( f.owner->name ).starts_with( "lambda at " ) ) {
				return "the " + f.owner->name;
			}
			auto const first = static_cast<unsigned char>( name.front( ) );
			auto shown = std::string( name );
			if( std::isalpha( first ) == 0 and first < 128U ) {
				shown = "operator " + shown;
			}
			return f.owner ? std::format( "{}.{}", f.owner->name, shown ) : shown;
		}
	} // namespace

	bool generate_code_state::passes_place( ast::ASTNodeStatementFunctionUser const &f ) const {
		if( f.intrinsic == "syscall" ) {
			// Gives the system every argument it has
			return false;
		}
		return trap_messages and not evaluating and ast::is_system( f.file ) and f.foreign_name.empty( ) and
		       not std::string_view( f.intrinsic ).starts_with( "llvm." ) and not called_directly.contains( &f );
	}

	llvm::Constant *generate_code_state::text_constant( std::string const &text ) {
		auto &known = texts[text];
		if( not known ) {
			known = builder.CreateGlobalString( text, "text" );
		}
		return known;
	}

	llvm::Constant *generate_code_state::known_place( ast::ASTNodeStatementFunctionUser const *callee ) {
		auto *ptr = builder.getPtrTy( );
		auto *unknown = llvm::ConstantPointerNull::get( ptr );
		auto const *f = current_function;
		// Not in the functions the compiler makes, such as those that copy
		if( not f or ast::is_system( f->file ) or not functions.contains( f ) or
		    functions.at( f ) != builder.GetInsertBlock( )->getParent( ) ) {
			return unknown;
		}
		auto const &at = impl::error_location;
		auto const file = static_cast<std::size_t>( at.file );
		if( at.line == 0 or file >= source_paths.size( ) ) {
			return unknown;
		}
		auto name = callee ? shown_name( *callee ) : std::string( );
		if( name.empty( ) ) {
			name = shown_name( *f );
		}
		auto const where = std::format( "{}:{}", source_paths[file], at.line );
		auto &known = places[{ where, name }];
		if( not known ) {
			auto *text = text_constant( where );
			auto *in = text_constant( name.empty( ) ? std::string( ) : " in " + name );
			auto *value = llvm::ConstantStruct::getAnon( ctx, { text, in } );
			auto *global = new llvm::GlobalVariable( *module, value->getType( ), true, llvm::GlobalValue::PrivateLinkage,
			                                         value, "place" );
			global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
			known = global;
		}
		return known;
	}

	llvm::Value *generate_code_state::place( ast::ASTNodeStatementFunctionUser const *callee ) {
		if( caller_place and current_function and functions.contains( current_function ) and
		    functions.at( current_function ) == builder.GetInsertBlock( )->getParent( ) ) {
			return caller_place;
		}
		return known_place( callee );
	}

	void generate_code_state::trap( std::string const &what, llvm::Value *at ) {
		trap( trap_messages and not evaluating ? text_constant( what ) : llvm::ConstantPointerNull::get( builder.getPtrTy( ) ),
		      builder.getInt64( what.size( ) ), at );
	}

	void generate_code_state::trap( llvm::Value *units, llvm::Value *size, llvm::Value *at ) {
		if( trap_messages and not evaluating ) {
			report_violation( at ? at : place( ), units, builder.CreateTrunc( size, builder.getInt32Ty( ) ) );
		}
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
	}

	void generate_code_state::report_violation( llvm::Value *at, llvm::Value *units, llvm::Value *size ) {
		auto *ptr = builder.getPtrTy( );
		auto *i32 = builder.getInt32Ty( );
		auto *report = module->getFunction( "basically.violation" );
		if( not report ) {
			// Prints "place: what in function", or only what
			report = llvm::Function::Create(
			  llvm::FunctionType::get( builder.getVoidTy( ), { ptr, ptr, i32 }, false ),
			  llvm::Function::InternalLinkage, "basically.violation", module.get( ) );
			report->addFnAttr( llvm::Attribute::NoInline );
			report->addFnAttr( llvm::Attribute::Cold );
			report->addFnAttr( llvm::Attribute::NoUnwind );
			// The program ends after it, so nothing can see what else it changes.
			// This lets code around a check be optimized as if it was not there
			report->setMemoryEffects( llvm::MemoryEffects::readOnly( ) |
			                          llvm::MemoryEffects::inaccessibleMemOnly( ) );
			auto b = llvm::IRBuilder<>( llvm::BasicBlock::Create( ctx, "entry", report ) );
			auto *known = llvm::BasicBlock::Create( ctx, "known", report );
			auto *unknown = llvm::BasicBlock::Create( ctx, "unknown", report );
			auto print = module->getOrInsertFunction( "dprintf", llvm::FunctionType::get( i32, { i32, ptr }, true ) );
			auto *where = report->getArg( 0 );
			auto *message = report->getArg( 1 );
			auto *length = report->getArg( 2 );
			b.CreateCondBr( b.CreateIsNull( where ), unknown, known );
			b.SetInsertPoint( known );
			auto *pair = llvm::StructType::get( ctx, { ptr, ptr } );
			b.CreateCall( print, { b.getInt32( 2 ), text_constant( "%s: %.*s%s\n" ), b.CreateLoad( ptr, where ), length,
			                       message, b.CreateLoad( ptr, b.CreateStructGEP( pair, where, 1 ) ) } );
			b.CreateRetVoid( );
			b.SetInsertPoint( unknown );
			b.CreateCall( print, { b.getInt32( 2 ), text_constant( "%.*s\n" ), length, message } );
			b.CreateRetVoid( );
		}
		builder.CreateCall( report, { at, units, size } );
	}

	void generate_code_state::trap_with( std::string const &format, std::vector<llvm::Value *> numbers,
	                                     llvm::Value *at ) {
		if( not trap_messages or evaluating ) {
			trap( std::string( ), at );
			return;
		}
		auto *ptr = builder.getPtrTy( );
		auto *i64 = builder.getInt64Ty( );
		auto *i32 = builder.getInt32Ty( );
		auto *describe = module->getFunction( "basically.violation.numbers" );
		if( not describe ) {
			// Makes the message on the stack, then prints it as any other.  C
			// ignores the numbers that the format does not use
			describe = llvm::Function::Create(
			  llvm::FunctionType::get( builder.getVoidTy( ), { ptr, ptr, i64, i64, i64 }, false ),
			  llvm::Function::InternalLinkage, "basically.violation.numbers", module.get( ) );
			describe->addFnAttr( llvm::Attribute::NoInline );
			describe->addFnAttr( llvm::Attribute::Cold );
			describe->addFnAttr( llvm::Attribute::NoUnwind );
			// As for basically.violation
			describe->setMemoryEffects( llvm::MemoryEffects::readOnly( ) | llvm::MemoryEffects::inaccessibleMemOnly( ) );
			auto const saved = llvm::IRBuilder<>::InsertPointGuard( builder );
			auto const saved_location = builder.getCurrentDebugLocation( );
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", describe ) );
			builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			// Three numbers of 20 characters and the longest format fit
			constexpr std::uint64_t capacity = 192;
			auto *buffer = builder.CreateAlloca( llvm::ArrayType::get( builder.getInt8Ty( ), capacity ) );
			auto print = module->getOrInsertFunction( "snprintf",
			                                          llvm::FunctionType::get( i32, { ptr, i64, ptr }, true ) );
			auto *size = builder.CreateCall( print, { buffer, builder.getInt64( capacity ), describe->getArg( 1 ),
			                                          describe->getArg( 2 ), describe->getArg( 3 ),
			                                          describe->getArg( 4 ) } );
			report_violation( describe->getArg( 0 ), buffer, size );
			builder.CreateRetVoid( );
			builder.SetCurrentDebugLocation( saved_location );
		}
		numbers.resize( 3, builder.getInt64( 0 ) );
		builder.CreateCall( describe, { at ? at : place( ), text_constant( format ), numbers[0], numbers[1], numbers[2] } );
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
	}

	void generate_code_state::trap_if( llvm::Value *condition, daw::string_view name, std::string const &what,
	                                   std::vector<llvm::Value *> const &numbers, llvm::Value *at ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto const n = static_cast<std::string>( name );
		if( condition->getType( )->isVectorTy( ) ) {
			// A check of each lane of a vector fails when any lane does
			condition = builder.CreateOrReduce( condition );
		}
		if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition ); known and known->isZero( ) ) {
			return;
		}
		auto *stop = llvm::BasicBlock::Create( ctx, n, f );
		auto *cont = llvm::BasicBlock::Create( ctx, n + ".ok", f );
		builder.CreateCondBr( condition, stop, cont );
		builder.SetInsertPoint( stop );
		if( evaluating ) {
			// Says which check, and where
			forbidden( std::format( "it reached a precondition violation ({})", n ), false );
		} else if( not numbers.empty( ) ) {
			trap_with( what, numbers, at );
		} else {
			trap( what.empty( ) ? describe_check( n ) : what, at );
		}
		builder.CreateUnreachable( );
		builder.SetInsertPoint( cont );
	}

	namespace {
		/// The LLVM intrinsic that gives a wrapped result and whether it did not
		/// fit
		[[nodiscard]] llvm::Intrinsic::ID with_overflow( ArithmeticOp op, bool is_signed ) {
			switch( op ) {
			case ArithmeticOp::Add:
				return is_signed ? llvm::Intrinsic::sadd_with_overflow : llvm::Intrinsic::uadd_with_overflow;
			case ArithmeticOp::Subtract:
				return is_signed ? llvm::Intrinsic::ssub_with_overflow : llvm::Intrinsic::usub_with_overflow;
			case ArithmeticOp::Multiply:
				return is_signed ? llvm::Intrinsic::smul_with_overflow : llvm::Intrinsic::umul_with_overflow;
			case ArithmeticOp::Divide:
			case ArithmeticOp::Remainder:
				break;
			}
			impl::do_error( "Division has no overflow intrinsic" );
		}
	} // namespace

	llvm::Value *generate_code_state::arithmetic_overflows( ArithmeticOp op, check::TypePtr t, llvm::Value *l,
	                                                        llvm::Value *r ) {
		bool const is_signed = check::lane_is_signed( t );
		auto *type = l->getType( );
		switch( op ) {
		case ArithmeticOp::Add:
		case ArithmeticOp::Subtract:
		case ArithmeticOp::Multiply:
			return builder.CreateExtractValue(
			  builder.CreateIntrinsic( with_overflow( op, is_signed ), { type }, { l, r } ), 1 );
		case ArithmeticOp::Divide:
		case ArithmeticOp::Remainder: {
			// Only the lowest value divided by -1
			if( not is_signed ) {
				return llvm::Constant::getNullValue( llvm::CmpInst::makeCmpResultType( type ) );
			}
			auto const lowest = llvm::APInt::getSignedMinValue( type->getScalarSizeInBits( ) );
			return builder.CreateAnd( builder.CreateICmpEQ( l, llvm::ConstantInt::get( type, lowest ) ),
			                          builder.CreateICmpEQ( r, llvm::ConstantInt::getSigned( type, -1 ) ) );
		}
		}
		impl::do_error( "Unexpected arithmetic" );
	}

	llvm::Value *generate_code_state::integer_arithmetic( ArithmeticOp op, OnOverflow mode, check::TypePtr t,
	                                                      llvm::Value *l, llvm::Value *r ) {
		auto &b = builder;
		auto *type = l->getType( );
		bool const is_signed = check::lane_is_signed( t );
		auto const bits = type->getScalarSizeInBits( );
		auto *zero = llvm::Constant::getNullValue( type );
		auto *lowest = llvm::ConstantInt::get( type, llvm::APInt::getSignedMinValue( bits ) );
		auto *highest = llvm::ConstantInt::get( type, is_signed ? llvm::APInt::getSignedMaxValue( bits )
		                                                        : llvm::APInt::getMaxValue( bits ) );
		switch( op ) {
		case ArithmeticOp::Add:
		case ArithmeticOp::Subtract:
		case ArithmeticOp::Multiply: {
			if( mode == OnOverflow::Wrap ) {
				return op == ArithmeticOp::Add        ? b.CreateAdd( l, r )
				       : op == ArithmeticOp::Subtract ? b.CreateSub( l, r )
				                                      : b.CreateMul( l, r );
			}
			if( mode == OnOverflow::Saturate and op != ArithmeticOp::Multiply ) {
				bool const adds = op == ArithmeticOp::Add;
				auto const id = is_signed ? ( adds ? llvm::Intrinsic::sadd_sat : llvm::Intrinsic::ssub_sat )
				                          : ( adds ? llvm::Intrinsic::uadd_sat : llvm::Intrinsic::usub_sat );
				return b.CreateIntrinsic( id, { type }, { l, r } );
			}
			auto *pair = b.CreateIntrinsic( with_overflow( op, is_signed ), { type }, { l, r } );
			auto *value = b.CreateExtractValue( pair, 0 );
			auto *overflowed = b.CreateExtractValue( pair, 1 );
			if( mode == OnOverflow::Trap ) {
				trap_if( overflowed, "int.overflow", t->display_name( ) + " overflow" );
				return value;
			}
			// A product that does not fit is below the lowest value when the signs
			// differ
			auto *nearest = is_signed ? b.CreateSelect( b.CreateICmpSLT( b.CreateXor( l, r ), zero ), lowest, highest )
			                          : static_cast<llvm::Value *>( highest );
			return b.CreateSelect( overflowed, nearest, value );
		}
		case ArithmeticOp::Divide:
		case ArithmeticOp::Remainder: {
			trap_if( b.CreateICmpEQ( r, zero ), "div.zero" );
			bool const is_remainder = op == ArithmeticOp::Remainder;
			if( not is_signed ) {
				return is_remainder ? b.CreateURem( l, r ) : b.CreateUDiv( l, r );
			}
			if( mode == OnOverflow::Trap ) {
				trap_if( arithmetic_overflows( op, t, l, r ), "int.overflow", t->display_name( ) + " overflow" );
				return is_remainder ? b.CreateSRem( l, r ) : b.CreateSDiv( l, r );
			}
			// LLVM's sdiv and srem are undefined for the lowest value and -1, so -1
			// is replaced with 1.  Dividing by -1 is negation, and the remainder is 0
			// for either
			auto *is_neg_one = b.CreateICmpEQ( r, llvm::ConstantInt::getSigned( type, -1 ) );
			auto *divisor = b.CreateSelect( is_neg_one, llvm::ConstantInt::get( type, 1 ), r );
			if( is_remainder ) {
				return b.CreateSRem( l, divisor );
			}
			auto *negated = integer_arithmetic( ArithmeticOp::Subtract, mode, t, zero, l );
			return b.CreateSelect( is_neg_one, negated, b.CreateSDiv( l, divisor ) );
		}
		}
		impl::do_error( "Unexpected arithmetic" );
	}

	bool generate_code_state::block_terminated( ) {
		return builder.GetInsertBlock( )->getTerminator( ) != nullptr;
	}

	std::string generate_code_state::mangled_name(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto result = ( f.owner ? f.owner->name + "." : std::string( ) ) + f.name;
		if( f.name == "AS" ) {
			// Conversions differ only by the type they convert to
			result += ' ' + f.checked_result_type->display_name( );
		}
		// A class's own types are in its name
		for( std::size_t n = f.owner ? f.owner->type_bindings.size( ) : 0U; n < f.type_bindings.size( ); ++n ) {
			result += '[' + f.type_bindings[n].first + '=' + f.type_bindings[n].second->display_name( ) + ']';
		}
		result += '(';
		bool first = true;
		for( auto const &p : f.params ) {
			if( not first ) {
				result += ',';
			}
			first = false;
			result += p->checked_type->display_name( );
		}
		result += ')';
		return result;
	}

	// ************************************************************
	// Classes
	// ************************************************************
	check::class_info const &generate_code_state::class_info( check::TypePtr t ) const {
		return prog->classes.at( t );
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
			st->setBody( std::vector<llvm::Type *>( ci.captures.size( ) * 2, llvm::PointerType::getUnqual( ctx ) ) );
			return st;
		}
		struct field {
			llvm::Type *type;
			ast::ASTNode const *member;
		};
		auto fields = std::vector<field>( );
		for( auto const *m : ci.members ) {
			fields.push_back( { ci.is_boxed ? builder.getPtrTy( ) : llvm_type( m->checked_type ), m } );
		}
		switch( ci.decl->layout ) {
		case ast::ClassLayout::Compiler: {
			// Largest to smallest, to minimize padding.  Equal sizes keep their
			// declaration order
			auto const &layout = module->getDataLayout( );
			std::stable_sort( fields.begin( ), fields.end( ),
			                  [&]( field const &a, field const &b ) {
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
			auto const &layout = module->getDataLayout( );
			auto size = std::uint64_t{ 1 };
			auto align = std::uint64_t{ 1 };
			for( auto const &f : fields ) {
				member_index[f.member] = 0;
				size = std::max( size, layout.getTypeAllocSize( f.type ).getFixedValue( ) );
				align = std::max( align, layout.getABITypeAlign( f.type ).value( ) );
			}
			st->setBody( llvm::ArrayType::get( builder.getIntNTy( static_cast<unsigned>( align * 8U ) ),
			                                   ( size + align - 1U ) / align ) );
			return st;
		}
		}
		auto body = std::vector<llvm::Type *>( );
		for( auto const &f : fields ) {
			member_index[f.member] = static_cast<unsigned>( body.size( ) );
			body.push_back( f.type );
		}
		st->setBody( body );
		return st;
	}

	llvm::Value *generate_code_state::member_address( llvm::Value *object,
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

	llvm::Value *generate_code_state::has_maybe( check::class_info const &ci, llvm::Value *object ) {
		if( ci.is_boxed ) {
			return builder.CreateIsNotNull( member_address( object, ci.maybe ), "present" );
		}
		return builder.CreateLoad( builder.getInt1Ty( ), member_address( object, ci.present ), "present" );
	}

	llvm::Value *generate_code_state::make_boxed( check::class_info const &ci, llvm::Value *object ) {
		auto *place = capture_storage( ci.maybe->checked_type );
		builder.CreateStore( place, builder.CreateStructGEP( class_type( ci.type ), object, 0 ) );
		return place;
	}

	void generate_code_state::clear_boxed( check::class_info const &ci, llvm::Value *object ) {
		builder.CreateStore( llvm::ConstantPointerNull::get( builder.getPtrTy( ) ),
		                     builder.CreateStructGEP( class_type( ci.type ), object, 0 ) );
	}

	void generate_code_state::free_boxed( llvm::Value *place ) {
		auto free_fn = module->getOrInsertFunction(
		  "free", llvm::FunctionType::get( builder.getVoidTy( ), { builder.getPtrTy( ) }, false ) );
		builder.CreateCall( free_fn, { place } );
	}

	llvm::Value *generate_code_state::address_of( ast::ASTNodeExpression const &e ) {
		if( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e ); b ) {
			return address_of( *b->expression );
		}
		if( auto const *r = dynamic_cast<ast::ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
			return address_of( *r->value );
		}
		if( auto const *fc = dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e );
		    fc and fc->is_contract_old ) {
			return old_values.at( fc );
		}
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e ); id ) {
			if( dynamic_cast<ast::ASTNodeStatementClass const *>( id->declaration ) ) {
				// A FUNCTION's name as a value: an object with no members
				return object_temporary( e );
			}
			if( auto const *c = dynamic_cast<ast::ASTNodeStatementConst const *>( id->declaration ); c ) {
				if( check::is_fixed_array( e.checked_type ) ) {
					// An array CONST is in read-only data, which nothing changes
					return constant_array( *c );
				}
				// A CONST object, such as a String, is made where it is used
				return object_temporary( e );
			}
			if( prog->member_of.contains( id->declaration ) ) {
				// A member's name in a member function is self.name
				return member_address( current_me, id->declaration );
			}
			if( auto it = foreach_loops.find( id->declaration ); it != foreach_loops.end( ) ) {
				// A FOREACH element is the group's element at the loop's index
				auto const &fe = it->second;
				if( fe.element ) {
					return fe.element;
				}
				auto *group = fe.group ? fe.group : address_of( *fe.loop->group );
				auto *index = builder.CreateLoad( llvm::Type::getInt64Ty( ctx ), fe.index );
				if( auto const *getter = fe.loop->getter; getter ) {
					auto const changed = prog->changed_elements.contains( id );
					return class_element( *getter, changed ? fe.loop->setter : nullptr, group,
					                      { widen( index, int64_type( ),
					                               getter->params[0]->checked_type ) } );
				}
				if( prog->changed_elements.contains( id ) ) {
					own_elements( fe.loop->group->checked_type, group );
				}
				return checked_element( fe.loop->group->checked_type, group, index );
			}
			return storage.at( id->declaration );
		}
		if( auto const *m = dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( &e );
		    m ) {
			return member_address( address_of( *m->object ), m->declaration );
		}
		if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->getter ) {
			// An element of a class is a temporary copy, written back when changed
			auto *object = address_of( *ix->target );
			auto indices = std::vector<ast::ASTNodeExpression const *>( );
			for( auto const &i : ix->indices ) {
				indices.push_back( i.get( ) );
			}
			auto const changed = prog->changed_elements.contains( ix );
			return class_element( *ix->getter, changed ? ix->setter : nullptr, object,
			                      argument_values( *ix->getter, indices ) );
		}
		if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element and check::is_vector( ix->target->checked_type ) ) {
			// A lane of a vector in memory, whose lanes are next to each other
			auto const t = ix->target->checked_type;
			if( check::lane_kind( t ) == check::TypeKind::Boolean ) {
				impl::do_error( "A lane of a mask cannot be changed or passed as MUTABLE; use "
				                "std.simd.select to make another" );
			}
			auto *vector = address_of( *ix->target );
			auto *lane = lane_index( *ix->target, *ix->indices[0] );
			auto *lane_type = llvm::cast<llvm::FixedVectorType>( llvm_type( t ) )->getElementType( );
			return builder.CreateGEP( lane_type, vector, lane );
		}
		if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element ) {
			auto *array = address_of( *ix->target );
			if( check::is_fixed_array( ix->target->checked_type ) or ix->target->checked_type->rank > 1 ) {
				auto indices = std::vector<llvm::Value *>( );
				for( auto const &i : ix->indices ) {
					indices.push_back( generate_as( *i, int64_type( ) ) );
				}
				if( prog->changed_elements.contains( ix ) and not check::is_fixed_array( ix->target->checked_type ) ) {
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
		daw_fail_if( not check::is_object( e.checked_type ), "Expected an assignable value" );
		// A class or array value that is not a variable, such as a call's result
		return e.generate_code( *this );
	}

	void generate_code_state::generate_into( ast::ASTNodeExpression const &e,
	                                         llvm::Value *dest ) {
		auto const t = e.checked_type;
		if( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e ); b ) {
			generate_into( *b->expression, dest );
			return;
		}
		if( auto const *r = dynamic_cast<ast::ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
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
		if( auto const *l = dynamic_cast<ast::ASTNodeExpressionLambda const *>( &e ); l ) {
			build_lambda( *l, dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e ); c and c->object_call ) {
			generate_into( *c->object_call, dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionCall const *>( &e ); c and c->object_call ) {
			generate_into( *c->object_call, dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( &e ); c ) {
			if( c->is_contract_old ) {
				copy_object( t, dest, old_values.at( c ) );
				return;
			}
			if( c->constructs ) {
				if( not c->target and c->params.size( ) == 1 ) {
					// The implicit copy
					copy_object( t, dest, address_of( *c->params[0] ) );
					return;
				}
				// Member initializers run first, then the constructor
				builder.CreateCall( init_functions.at( t ), { dest } );
				if( c->target ) {
					(void)call( *c->target, arguments( c->params ), dest, nullptr, nullptr, c->is_noinline_call );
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
				(void)inline_contract_getter( *c->target, arguments( c->params ),
				                              c->target->owner ? current_me : nullptr, dest );
				return;
			}
			(void)call( *c->target, arguments( c->params ),
			            c->target->owner ? current_me : nullptr, dest, current_function, c->is_noinline_call );
			return;
		}
		if( auto const *m = dynamic_cast<ast::ASTNodeExpressionMethodCall const *>( &e ); m ) {
			if( m->object_call ) {
				generate_into( *m->object_call, dest );
				return;
			}
			if( m->is_view_create ) {
				auto const &vci = class_info( m->checked_type );
				auto const obj_t = m->object->checked_type;
				auto const *oci = check::is_class( obj_t ) ? &class_info( obj_t ) : nullptr;
				auto *obj_ptr = object_address( *m->object, m->is_mutable_view_create );
				auto *ptr_ty = llvm::PointerType::getUnqual( ctx );
				std::size_t const arr_rank =
				  check::is_array( obj_t ) ? obj_t->rank : check::is_fixed_array( obj_t ) ? obj_t->extents.size( ) : 0U;
				if( m->is_mutable_view_create and check::is_array( obj_t ) ) {
					own_elements( obj_t, obj_ptr );
				}
				if( vci.is_contiguous_view ) {
					// 16-byte { data_ptr, count } layout (fits in 2 registers)
					if( not( oci and oci->is_view ) and arr_rank >= 2 ) {
						llvm::Value *flat = builder.getInt64( 0 );
						for( std::size_t d = 0; d < arr_rank - 1; ++d ) {
							auto *idx = generate_as( *m->params[d], int64_type( ) );
							auto *ext = array_extent( obj_t, obj_ptr, static_cast<unsigned>( d ) );
							trap_if( builder.CreateICmpUGE( idx, ext ), "view.range",
							         "view index %lld out of range for extent %lld", { idx, ext } );
							flat = builder.CreateAdd( builder.CreateMul( flat, ext ), idx );
						}
						auto *last_ext = array_extent( obj_t, obj_ptr, static_cast<unsigned>( arr_rank - 1 ) );
						auto *data = array_data( obj_t, obj_ptr );
						auto *row_ptr = element_at( obj_t, data, builder.CreateMul( flat, last_ext ) );
						builder.CreateStore( row_ptr, member_address( dest, vci.members[0] ) );
						builder.CreateStore( last_ext, member_address( dest, vci.members[1] ) );
						return;
					}
					llvm::Value *base_ptr = nullptr;
					llvm::Value *total = nullptr;
					if( oci and oci->is_view ) {
						base_ptr = builder.CreateLoad( ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.data" );
						total = builder.CreateLoad( builder.getInt64Ty( ), member_address( obj_ptr, oci->members[1] ), "view.total" );
					} else {
						base_ptr = array_data( obj_t, obj_ptr );
						total = array_size( obj_t, obj_ptr );
					}
					auto *start = m->params.empty( ) ? builder.getInt64( 0 )
					                                 : generate_as( *m->params[0], int64_type( ) );
					trap_if( builder.CreateICmpUGT( start, total ), "view.range",
					         "view from %lld out of range for size %lld", { start, total } );
					auto *rest = builder.CreateSub( total, start );
					auto *count = m->params.size( ) < 2 ? rest
					                                    : generate_as( *m->params[1], int64_type( ) );
					if( m->params.size( ) >= 2 ) {
						trap_if( builder.CreateICmpUGT( count, rest ), "view.range",
						         "view of %lld elements from %lld out of range for size %lld", { count, start, total } );
					}
					auto *start_ptr = element_at( vci.viewed_type, base_ptr, start );
					builder.CreateStore( start_ptr, member_address( dest, vci.members[0] ) );
					builder.CreateStore( count, member_address( dest, vci.members[1] ) );
					return;
				}
				// 24-byte { obj_ptr, start, count } layout for arbitrary classes
				llvm::Value *target_ptr = nullptr;
				llvm::Value *base_start = nullptr;
				llvm::Value *total = nullptr;
				if( oci and oci->is_view ) {
					target_ptr = builder.CreateLoad( ptr_ty, member_address( obj_ptr, oci->members[0] ), "view.target" );
					base_start = builder.CreateLoad( builder.getInt64Ty( ), member_address( obj_ptr, oci->members[1] ), "view.base" );
					total = builder.CreateLoad( builder.getInt64Ty( ), member_address( obj_ptr, oci->members[2] ), "view.total" );
				} else {
					target_ptr = obj_ptr;
					base_start = builder.getInt64( 0 );
					total = call( *vci.view_size, { }, target_ptr );
				}
				auto *start = m->params.empty( ) ? builder.getInt64( 0 )
				                                 : generate_as( *m->params[0], int64_type( ) );
				trap_if( builder.CreateICmpUGT( start, total ), "view.range",
				         "view from %lld out of range for size %lld", { start, total } );
				auto *rest = builder.CreateSub( total, start );
				auto *count = m->params.size( ) < 2 ? rest
				                                    : generate_as( *m->params[1], int64_type( ) );
				if( m->params.size( ) >= 2 ) {
					trap_if( builder.CreateICmpUGT( count, rest ), "view.range",
					         "view of %lld elements from %lld out of range for size %lld", { count, start, total } );
				}
				builder.CreateStore( target_ptr, member_address( dest, vci.members[0] ) );
				builder.CreateStore( builder.CreateAdd( base_start, start ), member_address( dest, vci.members[1] ) );
				builder.CreateStore( count, member_address( dest, vci.members[2] ) );
				return;
			}
			if( m->array_method != ast::ArrayMethod::None ) {
				(void)array_method( *m, dest );
				return;
			}
			if( in_contract and m->target->is_contract_getter ) {
				(void)inline_contract_getter( *m->target, arguments( m->params ),
				                              object_address( *m->object, false ), dest );
				return;
			}
			(void)call( *m->target, arguments( m->params ),
			            object_address( *m->object, m->target->mutates_me ), dest,
			            root_of( *m->object ), m->is_noinline_call );
			return;
		}
		if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->created_element ) {
			build_array( *ix, nullptr, dest );
			return;
		}
		if( auto const *ix = dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
		    ix and ix->getter ) {
			(void)call( *ix->getter, arguments( ix->indices ), address_of( *ix->target ), dest );
			return;
		}
		if( auto const *c = dynamic_cast<ast::ASTNodeExpressionCall const *>( &e ); c ) {
			build_array( dynamic_cast<ast::ASTNodeExpressionIndex const &>( *c->callee ), c,
			             dest );
			return;
		}
		if( auto const *s = dynamic_cast<ast::ASTNodeExpressionValueString const *>( &e ); s ) {
			// Copying its bytes makes another String that borrows the units
			builder.CreateStore( string_literal( *s )->getInitializer( ), dest );
			return;
		}
		if( auto const *a = dynamic_cast<ast::ASTNodeExpressionArrayLiteral const *>( &e ); a ) {
			build_array_literal( *a, dest );
			return;
		}
		if( auto const *o = dynamic_cast<ast::ASTNodeExpressionConstantObject const *>( &e ); o ) {
			// Each member's value, in place.  An empty __Maybe has none for its
			// value
			auto const &ci = prog->classes.at( t );
			if( ci.is_boxed and o->values.empty( ) ) {
				clear_boxed( ci, dest );
			}
			for( std::size_t n = 0; n < o->values.size( ); ++n ) {
				auto const &value = *o->values[n];
				auto *at = ci.is_boxed ? make_boxed( ci, dest ) : member_address( dest, ci.members[n] );
				if( check::is_object( value.checked_type ) ) {
					generate_into( value, at );
				} else {
					builder.CreateStore( value.generate_code( *this ), at );
				}
			}
			return;
		}
		if( auto const *cv = dynamic_cast<ast::ASTNodeExpressionConvert const *>( &e ); cv ) {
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
				builder.CreateCall( init_functions.at( t ), { dest } );
				(void)call( *cv->constructor, { cv->expression.get( ) }, dest );
				return;
			}
			if( check::is_fixed_array( cv->expression->checked_type ) and check::is_array( t ) ) {
				// A copy of a fixed array's elements
				auto *copy = fixed_as_array( cv->expression->checked_type, address_of( *cv->expression ), t, true );
				move_object( t, dest, copy );
				return;
			}
			// {...} AS Type[], or a value converted to its own type
			generate_into( *cv->expression, dest );
			return;
		}
		if( auto const *op = dynamic_cast<ast::ASTNodeExpressionOperatorCall const *>( &e );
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
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e ); id ) {
			if( dynamic_cast<ast::ASTNodeStatementClass const *>( id->declaration ) ) {
				// A FUNCTION's name as a value
				construct_default( e.checked_type, dest );
				return;
			}
			if( auto const *c = dynamic_cast<ast::ASTNodeStatementConst const *>( id->declaration ); c ) {
				if( check::is_fixed_array( e.checked_type ) ) {
					copy_object( e.checked_type, dest, constant_array( *c ) );
					return;
				}
				generate_into( *c->value, dest );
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
		copy_object( t, dest, address_of( e ) );
	}

	llvm::Value *generate_code_state::object_temporary( ast::ASTNodeExpression const &e ) {
		if( auto const *view = check::view_call( &e ); view ) {
			return view_elements( *view );
		}
		if( auto const *slice = slice_view( &e ); slice ) {
			auto const [data, count] = slice_elements( *slice );
			// See view_elements
			auto *slot = create_local( llvm_type( e.checked_type ), "slice" );
			store_array( slot, data, count, builder.getInt64( static_cast<std::uint64_t>( -1 ) ) );
			return slot;
		}
		auto *slot = create_local( llvm_type( e.checked_type ), "temporary" );
		generate_into( e, slot );
		temporaries.push_back( { slot, e.checked_type, nullptr } );
		return slot;
	}

	ast::ASTNodeExpressionMethodCall const *
	generate_code_state::slice_view( ast::ASTNodeExpression const *e ) const {
		while( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
			e = b->expression.get( );
		}
		return prog->slice_views.contains( e ) ? dynamic_cast<ast::ASTNodeExpressionMethodCall const *>( e ) : nullptr;
	}

	ast::ASTNodeExpression const &generate_code_state::viewed( ast::ASTNodeExpression const &e ) const {
		if( auto const *view = check::view_call( &e ); view and view->params.size( ) >= 2 ) {
			return *view->params[view->params.size( ) - 2];
		}
		auto const *result = &e;
		while( auto const *slice = slice_view( result ) ) {
			result = slice->object.get( );
		}
		return *result;
	}

	llvm::Value *generate_code_state::view_elements( ast::ASTNodeExpressionFunctionCall const &e,
	                                                 bool any_alignment ) {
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
			auto const align = module->getDataLayout( ).getABITypeAlign( llvm_type( element_of( e.checked_type ) ) ).value( );
			if( align > 1 and not any_alignment ) {
				auto *address = builder.CreatePtrToInt( data, builder.getInt64Ty( ) );
				trap_if( builder.CreateIsNotNull( builder.CreateAnd( address, builder.getInt64( align - 1U ) ) ),
				         "view.align" );
			}
		}
		auto *count = generate_as( *e.params.back( ), int64_type( ) );
		trap_if( builder.CreateICmpSLT( count, builder.getInt64( 0 ) ), "view.count" );
		if( available ) {
			trap_if( builder.CreateICmpSGT( count, available ), "view.size" );
		}
		// No array has a capacity of -1, so this is not taken for one that
		// borrows constant elements, whose copies share them.  Nothing destroys it
		auto *slot = create_local( llvm_type( e.checked_type ), "view" );
		store_array( slot, data, count, builder.getInt64( static_cast<std::uint64_t>( -1 ) ) );
		return slot;
	}

	void generate_code_state::construct_default( check::TypePtr t, llvm::Value *dest ) {
		if( check::is_fixed_array( t ) ) {
			if( auto it = init_functions.find( t ); it != init_functions.end( ) ) {
				builder.CreateCall( it->second, { dest } );
			} else if( auto const element = element_of( t );
			           check::is_enum( element ) and element->enum_decl->values.front( ).number != 0 ) {
				auto *type = llvm_type( element );
				for_range( builder.getInt64( 0 ), builder.getInt64( static_cast<std::uint64_t>( check::fixed_count( t ) ) ),
				           false, [&]( llvm::Value *n ) {
					           builder.CreateStore( default_value( element ), builder.CreateInBoundsGEP( type, dest, n ) );
				           } );
			} else {
				builder.CreateMemSet( dest, builder.getInt8( 0 ), object_size( t ), llvm::MaybeAlign( ) );
			}
			return;
		}
		if( check::is_array( t ) ) {
			// An empty array owns no storage
			builder.CreateStore( llvm::Constant::getNullValue( llvm_type( t ) ), dest );
			return;
		}
		auto const &ci = class_info( t );
		builder.CreateCall( init_functions.at( t ), { dest } );
		if( ci.default_constructor ) {
			(void)call( *ci.default_constructor, { }, dest );
		} else if( ci.decl->invariant_fn ) {
			emit_invariants( *ci.decl, dest, false );
		}
	}

	void generate_code_state::copy_object( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *src ) {
		require_copyable( t, nullptr );
		builder.CreateCall( copy_functions.at( t ), { dest, src } );
	}

	bool generate_code_state::copyable( check::TypePtr t ) const {
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return copyable( element_of( t ) );
		}
		return not check::is_class( t ) or class_info( t ).copyable;
	}

	void generate_code_state::require_copyable( check::TypePtr t,
	                                            ast::ASTNodeExpression const *e ) {
		if( copyable( t ) ) {
			return;
		}
		auto const &ci = class_info( prog->types.innermost( t ) );
		auto why = std::string( );
		while( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
			e = b->expression.get( );
		}
		if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( e ); id ) {
			auto const *decl = id->declaration;
			auto const *param = dynamic_cast<ast::ASTNodeStatementFunctionParam const *>( decl );
			if( prog->member_of.contains( decl ) ) {
				why = std::format( "  {} is a member variable; take( ) moves it out", id->identifier_name );
			} else if( dynamic_cast<ast::ASTNodeStatementLoopForEach const *>( decl ) ) {
				why = std::format( "  {} is an element; take( ) moves it out", id->identifier_name );
			} else if( decl == current_function ) {
				why = "  self is not a variable of the function, so it is not moved";
			} else if( param and not param->is_owned ) {
				why = std::format( "  {} is a parameter the function only reads, which belongs to "
				                   "the caller",
				                   id->identifier_name );
			} else {
				why = std::format( "  {} is used again later, so it is not moved", id->identifier_name );
			}
		} else if( dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( e ) ) {
			why = "  A member variable is not moved; take( ) moves it out";
		} else if( dynamic_cast<ast::ASTNodeExpressionIndex const *>( e ) ) {
			why = "  An element is not moved; take( ) moves it out";
		}
		auto const where =
		  current_function ? std::format( "In {}: ", current_function->name ) : std::string( );
		if( ci.is_lambda ) {
			bool const stays = std::any_of( ci.captures.begin( ), ci.captures.end( ),
			                                []( auto const &c ) { return c.stays; } );
			impl::do_error( std::format( "{}The {} cannot be copied{}, as {}{}{}", where, t->display_name( ),
			                             stays ? " or returned" : "", ci.not_copyable_reason,
			                             stays or why.empty( ) ? "" : ".", stays ? "" : why ) );
		}
		impl::do_error( std::format( "{}{} cannot be copied, as {}.{}", where, t->display_name( ),
		                             ci.not_copyable_reason, why ) );
	}

	void generate_code_state::move_object( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *src ) {
		if( check::is_fixed_array( t ) ) {
			// Moving copies the bytes, as for any object, without loading a large
			// array as one value
			builder.CreateMemCpy( dest, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ), object_size( t ) );
			return;
		}
		if( not check::is_array( t ) and holds_captures( t ) ) {
			require_leavable( t );
			builder.CreateCall( leave_functions.at( t ), { dest, src } );
			return;
		}
		auto *st = llvm_type( t );
		(void)mark_number( builder.CreateStore( mark_number( builder.CreateLoad( st, src ) ), dest ) );
	}

	void generate_code_state::make_drop_flag( ast::ASTNode const *decl, check::TypePtr t ) {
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

	llvm::Value *generate_code_state::take_moved( ast::ASTNodeExpression const &e ) {
		auto const *inner = &e;
		while( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( inner ) ) {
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

	void generate_code_state::destroy_object( check::TypePtr t, llvm::Value *object ) {
		if( auto it = destroy_functions.find( t ); it != destroy_functions.end( ) ) {
			builder.CreateCall( it->second, { object } );
		}
	}

	void generate_code_state::push_scope( ) {
		scopes.emplace_back( );
	}

	void generate_code_state::pop_scope( ) {
		scopes.pop_back( );
	}

	void generate_code_state::emit_cleanups( std::size_t depth, ast::ASTNode const *skip,
	                                         bool unwinding ) {
		for( auto s = scopes.size( ); s > depth; --s ) {
			// A copy, as running a FINALLY changes the scopes for a while
			auto const objects = scopes[s - 1];
			for( auto it = objects.rbegin( ); it != objects.rend( ); ++it ) {
				if( it->finally ) {
					generate_finally( *it->finally, s - 1, unwinding );
					continue;
				}
				if( it->decl != nullptr and it->decl == skip ) {
					continue;
				}
				auto const destroy_it = [&] {
					if( it->error_value ) {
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
				builder.CreateCondBr( builder.CreateLoad( builder.getInt1Ty( ), it->flag ), destroy,
				                      done );
				builder.SetInsertPoint( destroy );
				destroy_it( );
				builder.CreateBr( done );
				builder.SetInsertPoint( done );
			}
		}
	}

	// ************************************************************
	// Errors
	// ************************************************************
	llvm::StructType *generate_code_state::error_type( ) {
		if( error_struct ) {
			return error_struct;
		}
		// Big enough for any thrown type on any target: pointers are at most 64
		// bits, which the default layout has
		auto const layout = llvm::DataLayout( "" );
		std::uint64_t size = 8;
		for( auto const t : prog->thrown_types ) {
			size = std::max<std::uint64_t>( size, layout.getTypeAllocSize( llvm_type( t ) ) );
		}
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		error_struct = llvm::StructType::create(
		  ctx, { i64, i64, llvm::ArrayType::get( llvm::Type::getInt8Ty( ctx ), size ) }, "Error" );
		return error_struct;
	}

	bool generate_code_state::can_throw( ast::ASTNodeStatementFunctionUser const &f ) const {
		return prog->throws.contains( &f );
	}

	llvm::Value *generate_code_state::current_error_slot( ) {
		if( not error_slot ) {
			// A function that cannot throw, but calls one inside a TRY
			auto *f = builder.GetInsertBlock( )->getParent( );
			auto &entry = f->getEntryBlock( );
			auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
			auto *slot = entry_builder.CreateAlloca( error_type( ), nullptr, "error" );
			slot->setAlignment( llvm::Align( 16 ) );
			error_slot = slot;
		}
		return error_slot;
	}

	llvm::Value *generate_code_state::error_tag( llvm::Value *slot ) {
		return builder.CreateStructGEP( error_type( ), slot, 0, "tag" );
	}

	llvm::Value *generate_code_state::error_value( llvm::Value *slot ) {
		return builder.CreateStructGEP( error_type( ), slot, 2, "thrown" );
	}

	unsigned generate_code_state::tag_of( check::TypePtr t ) const {
		auto const &types = prog->thrown_types;
		auto it = std::find( types.begin( ), types.end( ), t );
		daw_fail_if( it == types.end( ), "Unexpected type that is not thrown" );
		return static_cast<unsigned>( it - types.begin( ) ) + 1U;
	}

	void generate_code_state::destroy_error( llvm::Value *slot ) {
		if( not error_destroy ) {
			auto saved_block = builder.GetInsertBlock( );
			auto saved_point = builder.GetInsertPoint( );
			auto saved_location = builder.getCurrentDebugLocation( );
			builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			error_destroy = llvm::Function::Create(
			  llvm::FunctionType::get( llvm::Type::getVoidTy( ctx ), { ptr }, false ),
			  llvm::Function::InternalLinkage, "error.destroy", module.get( ) );
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", error_destroy ) );
			auto *arg = error_destroy->getArg( 0 );
			auto *done = llvm::BasicBlock::Create( ctx, "done", error_destroy );
			auto *sw = builder.CreateSwitch( builder.CreateLoad( builder.getInt64Ty( ), error_tag( arg ) ),
			                                 done );
			for( auto const t : prog->thrown_types ) {
				if( not needs_destroy( t ) ) {
					continue;
				}
				auto *block = llvm::BasicBlock::Create( ctx, "destroy", error_destroy );
				sw->addCase( builder.getInt64( tag_of( t ) ), block );
				builder.SetInsertPoint( block );
				destroy_object( t, error_value( arg ) );
				builder.CreateBr( done );
			}
			builder.SetInsertPoint( done );
			builder.CreateRetVoid( );
			builder.SetInsertPoint( saved_block, saved_point );
			builder.SetCurrentDebugLocation( saved_location );
		}
		builder.CreateCall( error_destroy, { slot } );
	}

	llvm::Type *generate_code_state::result_type( ast::ASTNodeStatementFunctionUser const &f ) {
		auto const t = f.checked_result_type;
		auto *result = t and not check::is_object( t ) ? llvm_type( t ) : nullptr;
		if( not can_throw( f ) ) {
			return result ? result : builder.getVoidTy( );
		}
		auto *failed = builder.getInt1Ty( );
		return result ? static_cast<llvm::Type *>( llvm::StructType::get( ctx, { result, failed } ) ) : failed;
	}

	void generate_code_state::give_result( llvm::Value *result ) {
		if( not current_function or not can_throw( *current_function ) ) {
			if( result ) {
				builder.CreateRet( result );
			} else {
				builder.CreateRetVoid( );
			}
			return;
		}
		if( not result ) {
			builder.CreateRet( builder.getFalse( ) );
			return;
		}
		auto *given = builder.GetInsertBlock( )->getParent( )->getReturnType( );
		auto *both = builder.CreateInsertValue( llvm::PoisonValue::get( given ), result, 0 );
		builder.CreateRet( builder.CreateInsertValue( both, builder.getFalse( ), 1 ) );
	}

	void generate_code_state::give_error( ) {
		auto *given = builder.GetInsertBlock( )->getParent( )->getReturnType( );
		if( not given->isStructTy( ) ) {
			builder.CreateRet( builder.getTrue( ) );
			return;
		}
		builder.CreateRet( builder.CreateInsertValue( llvm::PoisonValue::get( given ), builder.getTrue( ), 1 ) );
	}

	generate_code_state::call_outcome generate_code_state::split_outcome( llvm::Value *given ) {
		if( not given->getType( )->isStructTy( ) ) {
			return { nullptr, given };
		}
		return { builder.CreateExtractValue( given, 0 ), builder.CreateExtractValue( given, 1, "failed" ) };
	}

	void generate_code_state::check_error( llvm::Value *has_failed, bool traced ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *failed = llvm::BasicBlock::Create( ctx, "failed", f );
		auto *ok = llvm::BasicBlock::Create( ctx, "ok", f );
		builder.CreateCondBr( has_failed, failed, ok,
		                      llvm::MDBuilder( ctx ).createUnlikelyBranchWeights( ) );
		builder.SetInsertPoint( failed );
		if( traced ) {
			trace_error( current_error_slot( ) );
		}
		propagate( );
		builder.SetInsertPoint( ok );
	}

	void generate_code_state::propagate( ) {
		// The temporaries made so far, which are not written back
		for( auto n = temporaries.size( ); n > 0; --n ) {
			auto const &c = temporaries[n - 1];
			destroy_object( c.type, c.object );
		}
		if( not try_targets.empty( ) ) {
			auto const target = try_targets.back( );
			emit_cleanups( target.depth, nullptr, true );
			builder.CreateBr( target.handler );
			return;
		}
		daw_fail_if( not current_function or not can_throw( *current_function ),
		             "Unexpected error in " +
		               ( current_function ? mangled_name( *current_function ) : std::string( "main" ) ) +
		               ", which cannot throw" );
		emit_cleanups( 0, nullptr, true );
		if( current_function->is_constructor ) {
			// The object was never made, so its destructor does not run, but its
			// member variables were
			for( auto const &[t, ci] : prog->classes ) {
				if( ci.decl != current_function->owner ) {
					continue;
				}
				for( auto it = ci.members.rbegin( ); it != ci.members.rend( ); ++it ) {
					if( check::is_object( ( *it )->checked_type ) ) {
						destroy_object( ( *it )->checked_type, member_address( current_me, *it ) );
					}
				}
			}
		}
		give_error( );
	}

	void generate_code_state::generate_finally( ast::ASTNodeStatementTry const &t,
	                                            std::size_t depth, bool unwinding ) {
		// It runs outside the TRY, so an error in it, which it catches itself,
		// does not come back here
		auto saved_scopes = scopes;
		auto saved_targets = try_targets;
		auto saved_temporaries = std::exchange( temporaries, { } );
		scopes.resize( depth );
		std::erase_if( try_targets, [&]( try_target const &target ) { return target.depth > depth; } );
		llvm::Value *kept = nullptr;
		auto *slot = unwinding ? current_error_slot( ) : nullptr;
		auto *size = llvm::ConstantExpr::getSizeOf( error_type( ) );
		if( unwinding ) {
			kept = create_local( error_type( ), "kept" );
			llvm::cast<llvm::AllocaInst>( kept )->setAlignment( llvm::Align( 16 ) );
			builder.CreateMemCpy( kept, llvm::Align( 16 ), slot, llvm::Align( 16 ), size );
		}
		(void)t.finally_body->generate_code( *this );
		if( unwinding and not block_terminated( ) ) {
			builder.CreateMemCpy( slot, llvm::Align( 16 ), kept, llvm::Align( 16 ), size );
		}
		scopes = std::move( saved_scopes );
		try_targets = std::move( saved_targets );
		temporaries = std::move( saved_temporaries );
	}

	void generate_code_state::add_cleanup( llvm::Value *object, check::TypePtr t,
	                                       ast::ASTNode const *decl ) {
		if( needs_destroy( t ) ) {
			auto c = cleanup{ object, t, decl };
			if( auto it = drop_flags.find( decl ); decl and it != drop_flags.end( ) ) {
				c.flag = it->second;
			}
			scopes.back( ).push_back( std::move( c ) );
		}
	}

	void generate_code_state::flush_temporaries( std::size_t mark ) {
		if( not block_terminated( ) ) {
			// Most recent first: an element is written back before the object it
			// is an element of, and before its temporary is destroyed
			while( temporaries.size( ) > mark ) {
				// Taken off first, so that an error in a write back does not destroy
				// it again
				auto const c = temporaries.back( );
				temporaries.pop_back( );
				if( c.setter ) {
					auto values = c.indices;
					values.push_back( check::passed_by_pointer( c.type )
					                    ? c.object
					                    : builder.CreateLoad( llvm_type( c.type ), c.object ) );
					(void)call_with( *c.setter, values, c.me, nullptr );
				} else {
					destroy_object( c.type, c.object );
				}
			}
		}
		temporaries.resize( mark );
	}

	llvm::Value *generate_code_state::class_element(
	  ast::ASTNodeStatementFunctionUser const &getter,
	  ast::ASTNodeStatementFunctionUser const *setter, llvm::Value *me,
	  std::vector<llvm::Value *> const &indices ) {
		auto const t = getter.checked_result_type;
		auto *slot = create_local( llvm_type( t ), "element" );
		if( check::is_object( t ) ) {
			(void)call_with( getter, indices, me, slot );
			temporaries.push_back( { slot, t, nullptr } );
		} else {
			builder.CreateStore( call_with( getter, indices, me, nullptr ), slot );
		}
		if( setter ) {
			temporaries.push_back( { slot, t, nullptr, setter, me, indices } );
		}
		return slot;
	}

	void generate_code_state::generate_object_functions( ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *void_t = llvm::Type::getVoidTy( ctx );
		// A class still being checked, and arrays of one, are left out
		auto skipped = [&]( check::TypePtr t ) {
			while( check::is_array( t ) or check::is_fixed_array( t ) ) {
				t = element_of( t );
			}
			return prog->incomplete.contains( t );
		};
		auto const &layout = module->getDataLayout( );
		auto mark_ptr = [&]( llvm::Function *fn, unsigned index, llvm::Type *pointee, bool writable ) {
			fn->addParamAttr( index, llvm::Attribute::NonNull );
			fn->addParamAttr( index, llvm::Attribute::NoUndef );
			fn->addParamAttr( index, llvm::Attribute::getWithAlignment( ctx, layout.getABITypeAlign( pointee ) ) );
			if( auto const bytes = layout.getTypeAllocSize( pointee ).getFixedValue( ); bytes > 0 ) {
				fn->addParamAttr( index, llvm::Attribute::getWithDereferenceableBytes( ctx, bytes ) );
			}
			if( writable ) {
				fn->addParamAttr( index, llvm::Attribute::Writable );
			}
		};
		auto declare = [&]( std::string const &name, unsigned params, llvm::Type *pointee ) {
			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get( void_t, std::vector<llvm::Type *>( params, ptr ), false ),
			  llvm::Function::InternalLinkage, name, module.get( ) );
			mark_ptr( fn, 0, pointee, true );
			if( params > 1 ) {
				mark_ptr( fn, 1, pointee, false );
			}
			return fn;
		};
		for( auto const &[t, ci] : prog->classes ) {
			if( skipped( t ) ) {
				continue;
			}
			auto const &name = ci.decl->name;
			auto *pointee = class_type( t );
			init_functions[t] = declare( name + ".$init", 1, pointee );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			if( ci.is_lambda and not ci.captures.empty( ) ) {
				leave_functions[t] = declare( name + ".$leave", 2, pointee );
			}
			if( ci.needs_destroy ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		}
		auto array_types = std::vector<check::TypePtr>( );
		auto fixed_types = std::vector<check::TypePtr>( );
		for( auto const &t : prog->types.types ) {
			if( t->number ) {
				// Not a type, but a number given to a generic class
				continue;
			}
			if( skipped( t.get( ) ) ) {
				continue;
			}
			if( t->rank > 0 ) {
				array_types.push_back( t.get( ) );
			} else if( check::is_fixed_array( t.get( ) ) ) {
				fixed_types.push_back( t.get( ) );
			}
		}
		for( auto const t : fixed_types ) {
			// Plain elements are set with memset and copied with memcpy
			auto const name = t->display_name( );
			auto const element = element_of( t );
			auto *pointee = llvm_type( t );
			if( check::is_object( element ) ) {
				init_functions[t] = declare( name + ".$init", 1, pointee );
			}
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			if( needs_destroy( element ) ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		}
		for( auto const t : array_types ) {
			auto const name = t->display_name( );
			auto *pointee = array_type( t->rank );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			reserve_functions[t] = llvm::Function::Create(
			  llvm::FunctionType::get( void_t, { ptr, llvm::Type::getInt64Ty( ctx ), llvm::Type::getInt64Ty( ctx ) }, false ),
			  llvm::Function::InternalLinkage, name + ".$reserve", module.get( ) );
			mark_ptr( reserve_functions[t], 0, pointee, true );
			// A count for each dimension
			auto resize_params = std::vector<llvm::Type *>( t->rank + 1U, llvm::Type::getInt64Ty( ctx ) );
			resize_params[0] = ptr;
			resize_functions[t] = llvm::Function::Create(
			  llvm::FunctionType::get( void_t, resize_params, false ),
			  llvm::Function::InternalLinkage, name + ".$resize", module.get( ) );
			mark_ptr( resize_functions[t], 0, pointee, true );
		}
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
			try_targets.clear( );
			scopes.clear( );
			push_scope( );
		};
		for( auto const &[t, ci] : prog->classes ) {
			if( skipped( t ) ) {
				continue;
			}
			if( ci.is_lambda and not ci.captures.empty( ) ) {
				// Only the lambda expression makes one
				begin( init_functions.at( t ) );
				builder.CreateRetVoid( );
				define_lambda_functions( t );
				continue;
			}
			// Member initializers, in declaration order
			auto *init = init_functions.at( t );
			begin( init );
			bool const is_union = not ci.is_lambda and ci.decl->layout == ast::ClassLayout::Union;
			if( is_union ) {
				(void)mark_number( builder.CreateStore( default_value( t ), init->getArg( 0 ) ) );
			}
			for( auto const *m : ci.members ) {
				if( is_union ) {
					break;
				}
				if( m == ci.maybe ) {
					// Made when it is assigned
					if( ci.is_boxed ) {
						clear_boxed( ci, init->getArg( 0 ) );
					}
					continue;
				}
				auto *field = member_address( init->getArg( 0 ), m );
				auto const mt = m->checked_type;
				if( check::is_object( mt ) ) {
					if( m->rhs ) {
						generate_into( *m->rhs, field );
					} else {
						construct_default( mt, field );
					}
				} else {
					builder.CreateStore( m->rhs ? generate_as( *m->rhs, mt ) : default_value( mt ),
					                     field );
				}
				flush_temporaries( 0 );
			}
			builder.CreateRetVoid( );

			// Goes on only when there is a value, which returns otherwise
			auto when_present = [&]( llvm::Value *object ) {
				auto *f = builder.GetInsertBlock( )->getParent( );
				auto *has_value = llvm::BasicBlock::Create( ctx, "has_value", f );
				auto *empty = llvm::BasicBlock::Create( ctx, "empty", f );
				builder.CreateCondBr( has_maybe( ci, object ), has_value, empty );
				builder.SetInsertPoint( empty );
				builder.CreateRetVoid( );
				builder.SetInsertPoint( has_value );
			};

			// A copy copies each member.  A class that cannot be copied is never
			// copied, and one with a copy constructor runs it
			auto *copy = copy_functions.at( t );
			begin( copy );
			auto *dest = copy->getArg( 0 );
			auto *src = copy->getArg( 1 );
			if( ci.copy_constructor ) {
				auto copy_args = std::vector<llvm::Value *>{ src };
				builder.CreateCall( init_functions.at( t ), { dest } );
				emit_contracts( *ci.copy_constructor, false, nullptr, &copy_args, dest );
				auto const saved_old = capture_contract_old( *ci.copy_constructor, &copy_args, dest );
				builder.CreateCall( functions.at( ci.copy_constructor ), { dest, src } );
				emit_contracts( *ci.copy_constructor, true, nullptr, &copy_args, dest );
				restore_contract_old( saved_old );
				if( ci.decl->invariant_fn ) {
					emit_invariants( *ci.decl, dest, true, true );
				}
				builder.CreateRetVoid( );
			} else if( not ci.copyable ) {
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				builder.CreateUnreachable( );
			} else if( is_union ) {
				// The bytes, whatever they are
				(void)mark_number( builder.CreateStore( mark_number( builder.CreateLoad( class_type( t ), src ) ), dest ) );
				builder.CreateRetVoid( );
			}
			for( auto const *m : ci.members ) {
				if( block_terminated( ) ) {
					break;
				}
				auto const mt = m->checked_type;
				if( m == ci.maybe ) {
					if( ci.is_boxed ) {
						clear_boxed( ci, dest );
					}
					when_present( src );
				}
				auto *to = ci.is_boxed ? make_boxed( ci, dest ) : member_address( dest, m );
				auto *from = member_address( src, m );
				if( check::is_object( mt ) ) {
					copy_object( mt, to, from );
				} else {
					builder.CreateStore( builder.CreateLoad( llvm_type( mt ), from ), to );
				}
			}
			if( not block_terminated( ) ) {
				builder.CreateRetVoid( );
			}

			if( not ci.needs_destroy ) {
				continue;
			}
			// The destructor, then the members in reverse order of declaration
			auto *destroy = destroy_functions.at( t );
			begin( destroy );
			auto *object = destroy->getArg( 0 );
			if( ci.destructor ) {
				builder.CreateCall( functions.at( ci.destructor ), { object } );
			}
			if( ci.maybe ) {
				when_present( object );
			}
			for( auto it = ci.members.rbegin( ); it != ci.members.rend( ); ++it ) {
				if( check::is_object( ( *it )->checked_type ) ) {
					destroy_object( ( *it )->checked_type, member_address( object, *it ) );
				}
			}
			if( ci.is_boxed ) {
				free_boxed( member_address( object, ci.maybe ) );
			}
			builder.CreateRetVoid( );
		}
		for( auto const t : array_types ) {
			define_array_functions( t );
		}
		for( auto const t : fixed_types ) {
			define_fixed_functions( t );
		}
		scopes.clear( );
	}

	namespace {
		/// Writes text to standard error
		void write_error( generate_code_state &state, llvm::Value *data, llvm::Value *size ) {
			auto &b = state.builder;
			auto write = state.module->getOrInsertFunction(
			  "write", llvm::FunctionType::get( b.getInt64Ty( ),
			                                    { b.getInt32Ty( ), b.getPtrTy( ), b.getInt64Ty( ) }, false ) );
			b.CreateCall( write, { b.getInt32( 2 ), data, size } );
		}

		void write_error( generate_code_state &state, std::string const &text ) {
			write_error( state, state.builder.CreateGlobalString( text, "message" ),
			             state.builder.getInt64( text.size( ) ) );
		}

		/// An error that escapes Main: prints its type, its message( ) when it has
		/// one, and its stack_trace( ) on the next lines, then destroys it
		void report_uncaught( generate_code_state &state,
		                      ast::ASTNodeStatementFunctionUser const &main, llvm::Value *slot,
		                      llvm::Function *fn ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *done = llvm::BasicBlock::Create( ctx, "reported", fn );
			auto *sw = b.CreateSwitch( b.CreateLoad( b.getInt64Ty( ), state.error_tag( slot ) ), done );
			for( auto const t : state.prog->throws.at( &main ) ) {
				auto *block = llvm::BasicBlock::Create( ctx, "report", fn );
				sw->addCase( b.getInt64( state.tag_of( t ) ), block );
				b.SetInsertPoint( block );
				write_error( state, "Error: " + t->display_name( ) );
				auto write_text = [&]( std::string_view name, std::string const &before, bool when_empty ) {
					if( not check::is_class( t ) ) {
						return;
					}
					ast::ASTNodeStatementFunctionUser const *method = nullptr;
					for( auto const *m : state.class_info( t ).methods ) {
						if( m->name == name and m->params.empty( ) and m->checked_result_type == state.prog->string_type and
						    not state.can_throw( *m ) ) {
							method = m;
						}
					}
					if( not method ) {
						return;
					}
					auto *text = state.call_with( *method, { }, state.error_value( slot ), nullptr );
					auto const units = state.units_of( text );
					auto *size = b.getInt64( before.size( ) );
					write_error( state, state.text_constant( before ),
					             when_empty ? static_cast<llvm::Value *>( size )
					                        : b.CreateSelect( b.CreateIsNull( units.size ), b.getInt64( 0 ), size ) );
					write_error( state, units.data, units.size );
					state.flush_temporaries( 0 );
				};
				write_text( "message", ": ", true );
				write_text( "stack_trace", "\n", false );
				write_error( state, "\n" );
				b.CreateBr( done );
			}
			b.SetInsertPoint( done );
			state.destroy_error( slot );
		}

		/// The C entry point: builds the String[] for Main from argc and argv,
		/// calls Main and returns its result as the exit code
		void generate_c_main( generate_code_state &state,
		                      ast::ASTNodeStatementFunctionUser const &main ) {
			auto &ctx = state.ctx;
			auto &b = state.builder;
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto const strings_t = state.prog->types.find( "String", 1 );
			auto const units_t = state.prog->types.find( "Char8", 1 );
			auto *main_function = state.functions.at( &main );

			state.error_slot = nullptr;
			state.try_targets.clear( );
			state.current_function = nullptr;
			// From Main's body, as debug information makes the parameter look used
			bool const takes_args = not main.params.empty( );
			bool const uses_args = takes_args and main.params[0]->is_used;
			// Making the arguments is a function of its own with no debug
			// information, which a debugger steps over as a whole.  Otherwise
			// stepping from main goes into malloc, when the C library has debug
			// information, rather than into Main
			llvm::Function *make_args = nullptr;
			if( uses_args ) {
				make_args = llvm::Function::Create(
				  llvm::FunctionType::get( llvm::Type::getVoidTy( ctx ), { ptr, i32, ptr }, false ),
				  llvm::Function::InternalLinkage, "Main.$arguments", state.module.get( ) );
				make_args->addFnAttr( llvm::Attribute::NoInline );
				auto *args = make_args->getArg( 0 );
				auto *argc = make_args->getArg( 1 );
				auto *argv = make_args->getArg( 2 );
				b.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", make_args ) );
				b.SetCurrentDebugLocation( llvm::DebugLoc( ) );
				auto strlen_fn = state.module->getOrInsertFunction(
				  "strlen", llvm::FunctionType::get( i64, { ptr }, false ) );
				auto *count = b.CreateSExt( argc, i64, "count" );
				auto *data = state.allocate_elements( strings_t, count );
				auto *units = state.create_local( state.llvm_type( units_t ), "units" );
				state.for_range( llvm::ConstantInt::get( i64, 0 ), count, false, [&]( llvm::Value *i ) {
					// C's strings end in a 0 and last as long as the program, so the
					// units borrow them, as those of string literals do
					auto *c_str = b.CreateLoad( ptr, b.CreateGEP( ptr, argv, { i } ), "c_str" );
					auto *length = b.CreateCall( strlen_fn, { c_str }, "length" );
					state.store_array( units, c_str, length, llvm::ConstantInt::get( i64, 0 ) );
					auto *element = state.element_at( strings_t, data, i );
					(void)state.call_with( *state.prog->string_from_argument, { units }, nullptr,
					                       element );
				} );
				state.store_array( args, data, count, count );
				b.CreateRetVoid( );
			}

			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get( i32, { i32, ptr }, false ),
			  llvm::Function::ExternalLinkage, "main", state.module.get( ) );
			auto *argc = fn->getArg( 0 );
			auto *argv = fn->getArg( 1 );
			argc->setName( "argc" );
			argv->setName( "argv" );
			b.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", fn ) );
			// main is at the line of Main, so that a debugger stops there
			state.debug_begin_entry( fn, main.line );
			auto *args = takes_args ? state.create_local( state.llvm_type( strings_t ), "args" ) : nullptr;
			// The exit code, which is 0 when Main has no result
			auto exit_code = [&]( llvm::Value *result ) -> llvm::Value * {
				return main.checked_result_type ? result : b.getInt32( 0 );
			};
			// Calls Main, and reports an error that escapes it
			auto call_main = [&] {
				auto main_args = std::vector<llvm::Value *>( );
				if( takes_args ) {
					main_args.push_back( args );
				}
				state.emit_contracts( main, false, nullptr, &main_args );
				bool const throws = state.can_throw( main );
				if( throws ) {
					main_args.push_back( state.current_error_slot( ) );
				}
				auto *result = b.CreateCall( main_function, main_args );
				if( not throws ) {
					state.emit_contracts( main, true, result, &main_args );
					return static_cast<llvm::Value *>( result );
				}
				auto *failed = llvm::BasicBlock::Create( ctx, "uncaught", fn );
				auto *ok = llvm::BasicBlock::Create( ctx, "ok", fn );
				auto const outcome = state.split_outcome( result );
				b.CreateCondBr( outcome.failed, failed, ok );
				b.SetInsertPoint( failed );
				state.call_marker( uncaught_marker, { } );
				report_uncaught( state, main, state.current_error_slot( ), fn );
				b.CreateRet( b.getInt32( 1 ) );
				b.SetInsertPoint( ok );
				state.emit_contracts( main, true, outcome.result, &main_args );
				return outcome.result;
			};
			if( not uses_args ) {
				// Main does not look at them, so there is no need to make them
				if( takes_args ) {
					state.construct_default( strings_t, args );
				}
				b.CreateRet( exit_code( call_main( ) ) );
				state.debug_end_function( );
				return;
			}
			b.CreateCall( make_args, { args, argc, argv } );
			auto *result = call_main( );
			if( not main.params[0]->is_owned ) {
				// Otherwise Main destroys them
				state.destroy_object( strings_t, args );
			}
			b.CreateRet( exit_code( result ) );
			state.debug_end_function( );
		}

		/// Removes the functions that main never reaches, such as the parts of the
		/// prelude the program does not use.  What they use, such as utf8proc, is
		/// then not needed to run it
		void remove_unused_functions( llvm::Module &module, std::vector<std::string> const &roots = { "main" } ) {
			auto used = std::set<llvm::Function *>( );
			auto pending = std::vector<llvm::Function *>( );
			for( auto const &root : roots ) {
				pending.push_back( module.getFunction( root ) );
			}
			while( not pending.empty( ) ) {
				auto *f = pending.back( );
				pending.pop_back( );
				if( not used.insert( f ).second ) {
					continue;
				}
				for( auto &block : *f ) {
					for( auto &instruction : block ) {
						for( auto &operand : instruction.operands( ) ) {
							if( auto *callee = llvm::dyn_cast<llvm::Function>( operand.get( ) ); callee ) {
								pending.push_back( callee );
							}
						}
					}
				}
			}
			auto unused = std::vector<llvm::Function *>( );
			for( auto &f : module ) {
				if( not used.contains( &f ) ) {
					// They can call each other, so all bodies go first
					f.dropAllReferences( );
					unused.push_back( &f );
				}
			}
			for( auto *f : unused ) {
				f->eraseFromParent( );
			}
			// A String constant uses the constant with its units, so repeat until
			// nothing more is unused
			while( true ) {
				auto globals = std::vector<llvm::GlobalVariable *>( );
				for( auto &g : module.globals( ) ) {
					g.removeDeadConstantUsers( );
					if( g.use_empty( ) ) {
						globals.push_back( &g );
					}
				}
				if( globals.empty( ) ) {
					break;
				}
				for( auto *g : globals ) {
					g->eraseFromParent( );
				}
			}
		}
	} // namespace

	std::string generate_code_state::evaluation_place( ) const {
		auto const *f = current_function;
		if( f and ast::is_system( f->file ) ) {
			// The prelude's hidden functions mean nothing to the program
			auto const hidden = f->name.starts_with( "__" ) or f->name.find( ".__" ) != std::string::npos;
			return hidden ? std::string( ) : std::format( " in {}", f->name );
		}
		auto const line = impl::error_location.line;
		if( f and line != 0 ) {
			return std::format( " in {} at line {}", f->name, line );
		}
		return line != 0 ? std::format( " at line {}", line ) : std::string( );
	}

	llvm::GlobalVariable *generate_code_state::evaluation_caller( ) {
		auto *ptr = builder.getPtrTy( );
		if( auto *g = module->getGlobalVariable( "basically.ctfe.caller", true ); g ) {
			return g;
		}
		return new llvm::GlobalVariable( *module, ptr, false, llvm::GlobalValue::InternalLinkage,
		                                 llvm::ConstantPointerNull::get( ptr ), "basically.ctfe.caller" );
	}

	void generate_code_state::stop_evaluation( std::string const &why, bool reached, bool cannot ) {
		auto *ptr = builder.getPtrTy( );
		auto handler = module->getOrInsertFunction(
		  "basically_ctfe_stop",
		  llvm::FunctionType::get( builder.getVoidTy( ), { ptr, ptr, builder.getInt1Ty( ) }, false ) );
		// Where it is reached from, when it is not in one of the program's
		// functions: the last of those entered
		auto *caller = reached ? static_cast<llvm::Value *>( builder.CreateLoad( ptr, evaluation_caller( ) ) )
		                       : llvm::ConstantPointerNull::get( ptr );
		builder.CreateCall( handler, { builder.CreateGlobalString( why, "why" ), caller, builder.getInt1( cannot ) } );
		// The handler does not return.  What follows is unreachable, but is left
		// to finish its block
	}

	void generate_code_state::forbidden( std::string const &why, bool cannot ) {
		bool const in_program = current_function and not ast::is_system( current_function->file ) and
		                        current_function->intrinsic.empty( );
		stop_evaluation( why + ( in_program ? evaluation_place( ) : std::string( ) ), not in_program, cannot );
	}

	void generate_code_state::generate_evaluation( ast::ASTNodeExpression const &e, std::size_t index ) {
		auto *ptr = builder.getPtrTy( );
		auto *i64 = builder.getInt64Ty( );
		auto *void_t = builder.getVoidTy( );
		auto *entry = llvm::Function::Create( llvm::FunctionType::get( void_t, { }, false ),
		                                      llvm::Function::ExternalLinkage,
		                                      std::format( "basically_ctfe_entry_{}", index ), module.get( ) );
		builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", entry ) );
		current_function = nullptr;
		current_me = nullptr;
		error_slot = nullptr;
		try_targets.clear( );
		scopes.clear( );
		push_scope( );
		// An error that is not caught ends the evaluation
		auto *uncaught = llvm::BasicBlock::Create( ctx, "uncaught", entry );
		try_targets.push_back( { scopes.size( ), uncaught } );
		auto const t = e.checked_type;
		auto *place = create_local( llvm_type( t ), "value" );
		if( check::is_object( t ) ) {
			generate_into( e, place );
		} else {
			builder.CreateStore( e.generate_code( *this ), place );
		}
		flush_temporaries( 0 );
		auto handler = [&]( std::string const &name, std::vector<llvm::Type *> params ) {
			return module->getOrInsertFunction( name, llvm::FunctionType::get( void_t, params, false ) );
		};
		auto give_int = handler( "basically_ctfe_int", { i64, builder.getInt1Ty( ) } );
		auto give_float = handler( "basically_ctfe_float", { builder.getDoubleTy( ) } );
		auto give_text = handler( "basically_ctfe_text", { ptr, i64 } );
		auto begin = handler( "basically_ctfe_begin", { i64 } );
		// Passes the value at place out, by its type
		auto give = [&]( auto &self, check::TypePtr type, llvm::Value *at ) -> void {
			auto const info = check::get_type_info( type );
			auto elements = [&]( check::TypePtr element, llvm::Value *data, llvm::Value *count ) {
				builder.CreateCall( begin, { count } );
				auto *f = builder.GetInsertBlock( )->getParent( );
				auto *position = create_local( i64, "n" );
				builder.CreateStore( builder.getInt64( 0 ), position );
				auto *test = llvm::BasicBlock::Create( ctx, "element.test", f );
				auto *body = llvm::BasicBlock::Create( ctx, "element", f );
				auto *done = llvm::BasicBlock::Create( ctx, "elements.done", f );
				builder.CreateBr( test );
				builder.SetInsertPoint( test );
				auto *n = builder.CreateLoad( i64, position );
				builder.CreateCondBr( builder.CreateICmpSLT( n, count ), body, done );
				builder.SetInsertPoint( body );
				self( self, element, builder.CreateGEP( llvm_type( element ), data, n ) );
				builder.CreateStore( builder.CreateAdd( n, builder.getInt64( 1 ) ), position );
				builder.CreateBr( test );
				builder.SetInsertPoint( done );
			};
			if( ( info.kind == check::TypeKind::SignedInteger or info.kind == check::TypeKind::UnsignedInteger ) and
			    info.bits > 64U ) {
				// In two halves, low then high
				auto *value = builder.CreateLoad( llvm_type( type ), at );
				auto *low = builder.CreateTrunc( value, i64 );
				auto *high = builder.CreateTrunc( builder.CreateLShr( value, 64U ), i64 );
				builder.CreateCall( handler( "basically_ctfe_wide_int", { i64, i64, builder.getInt1Ty( ) } ),
				                    { low, high, builder.getInt1( info.kind == check::TypeKind::SignedInteger ) } );
				return;
			}
			switch( info.kind ) {
			case check::TypeKind::Enum: {
				bool const is_signed = check::lane_is_signed( type );
				auto *number = builder.CreateLoad( llvm_type( type ), at );
				builder.CreateCall( give_int, { builder.CreateIntCast( number, i64, is_signed ), builder.getInt1( is_signed ) } );
				return;
			}
			case check::TypeKind::SignedInteger:
				builder.CreateCall( give_int, { builder.CreateSExt( builder.CreateLoad( llvm_type( type ), at ), i64 ),
				                                builder.getInt1( true ) } );
				return;
			case check::TypeKind::UnsignedInteger:
			case check::TypeKind::Boolean:
			case check::TypeKind::Byte:
			case check::TypeKind::Char8:
			case check::TypeKind::CodePoint:
				builder.CreateCall( give_int, { builder.CreateZExt( builder.CreateLoad( llvm_type( type ), at ), i64 ),
				                                builder.getInt1( false ) } );
				return;
			case check::TypeKind::Float:
				builder.CreateCall( give_float,
				                    { builder.CreateFPExt( builder.CreateLoad( llvm_type( type ), at ), builder.getDoubleTy( ) ) } );
				return;
			case check::TypeKind::Array:
				elements( element_of( type ), array_data( type, at ), array_size( type, at ) );
				return;
			case check::TypeKind::FixedArray: {
				auto count = std::int64_t{ 1 };
				for( auto const extent : type->extents ) {
					count *= static_cast<std::int64_t>( extent );
				}
				elements( element_of( type ), at, builder.getInt64( static_cast<std::uint64_t>( count ) ) );
				return;
			}
			case check::TypeKind::Class:
				if( type == prog->string_type ) {
					auto const units = units_of( at );
					builder.CreateCall( give_text, { units.data, units.size } );
					return;
				}
				// Each member, in order
				builder.CreateCall( handler( "basically_ctfe_object", { } ), { } );
				{
					auto const &ci = prog->classes.at( type );
					for( auto const *m : ci.members ) {
						if( m != ci.maybe ) {
							self( self, m->checked_type, member_address( at, m ) );
							continue;
						}
						auto *f = builder.GetInsertBlock( )->getParent( );
						auto *has_value = llvm::BasicBlock::Create( ctx, "has_value", f );
						auto *done = llvm::BasicBlock::Create( ctx, "value.done", f );
						auto *present = has_maybe( ci, at );
						if( ci.is_boxed ) {
							// It has no member that says so
							builder.CreateCall( give_int, { builder.CreateZExt( present, i64 ), builder.getInt1( false ) } );
						}
						builder.CreateCondBr( present, has_value, done );
						builder.SetInsertPoint( has_value );
						self( self, m->checked_type, member_address( at, m ) );
						builder.CreateBr( done );
						builder.SetInsertPoint( done );
					}
				}
				return;
			case check::TypeKind::Handle:
			case check::TypeKind::Any:
			case check::TypeKind::Vector:
				forbidden( std::format( "its value is a {}, which cannot be a constant", type->display_name( ) ) );
				return;
			}
		};
		give( give, t, place );
		builder.CreateRetVoid( );
		builder.SetInsertPoint( uncaught );
		stop_evaluation( "it throws an error that nothing catches", false, false );
		builder.CreateUnreachable( );
		(void)ptr;
	}

	void generate_code_state::instrument_evaluation( ) {
		auto *ptr = builder.getPtrTy( );
		// Each of the program's functions says it is the last entered, and puts
		// back the one before when it returns
		for( auto const &[f, fn] : functions ) {
			if( ast::is_system( f->file ) or fn->isDeclaration( ) or not f->foreign_name.empty( ) or
			    not f->intrinsic.empty( ) ) {
				continue;
			}
			auto *g = evaluation_caller( );
			auto &first = fn->getEntryBlock( );
			auto entry_builder = llvm::IRBuilder<>( &first, first.getFirstInsertionPt( ) );
			auto *before = entry_builder.CreateLoad( ptr, g, "caller" );
			entry_builder.CreateStore( entry_builder.CreateGlobalString( f->name, "name" ), g );
			for( auto &block : *fn ) {
				if( auto *ret = llvm::dyn_cast<llvm::ReturnInst>( block.getTerminator( ) ); ret ) {
					llvm::IRBuilder<>( ret ).CreateStore( before, g );
				}
			}
		}
	}

	// Expand checked bodies before handing IR to the optimizer. Each expansion
	// also replaces calls inside other macros, so a cycle eventually
	// becomes a direct recursive call.
	static void expand_macros( llvm::Module &module ) {
		for( auto &fn : llvm::make_early_inc_range( module ) ) {
			if( not fn.hasFnAttribute( "basically.macro" ) ) {
				continue;
			}
			// Check every use first. Expanding a recursive call into another
			// caller would keep creating new calls to the same function.
			for( auto *user : fn.users( ) ) {
				auto *call = llvm::dyn_cast<llvm::CallBase>( user );
				if( not call or call->getCalledFunction( ) != &fn ) {
					impl::do_error( "A MACRO must be called directly: " + fn.getName( ).str( ) );
				}
				if( call->getFunction( ) == &fn ) {
					impl::do_error( "Recursive MACRO: " + fn.getName( ).str( ) );
				}
			}
			while( not fn.use_empty( ) ) {
				auto *call = llvm::cast<llvm::CallBase>( fn.user_back( ) );
				auto info = llvm::InlineFunctionInfo( );
				auto result = llvm::InlineFunction( *call, info );
				if( not result.isSuccess( ) ) {
					impl::do_error( "Cannot expand MACRO " + fn.getName( ).str( ) + ": " +
					                result.getFailureReason( ) );
				}
			}
			fn.eraseFromParent( );
		}
	}

	std::uint64_t abi_alignment( check::program const &prog, check::TypePtr type,
	                            std::string const &data_layout ) {
		auto state = generate_code_state( );
		state.prog = &prog;
		state.module->setDataLayout( data_layout );
		return state.module->getDataLayout( ).getABITypeAlign( state.llvm_type( type ) ).value( );
	}

	std::string compile( check::program const &prog, compile_options const &options ) {
		auto state = generate_code_state( );
		state.prog = &prog;
		state.stack_limit = options.stack_limit;
		// A constant is the same however the program is compiled
		state.trap_overflow = options.trap_overflow or not options.evaluate.empty( );
		state.has_avx = options.has_avx;
		state.check_std_post = options.check_std_post or not options.evaluate.empty( );
		state.trap_messages = options.trap_messages;
		state.source_paths = options.source_paths;
		for( auto const *f : prog.functions ) {
			for( auto const &p : f->params ) {
				state.called_directly.insert(
				  static_cast<ast::ASTNodeStatementFunctionUser const *>( p->callback_adapter ) );
			}
			state.called_directly.insert( dynamic_cast<ast::ASTNodeStatementFunctionUser const *>( f->foreign_free ) );
		}
		for( auto const &[t, ci] : prog.classes ) {
			state.called_directly.insert( ci.copy_constructor );
			state.called_directly.insert( ci.destructor );
		}
		state.evaluating = not options.evaluate.empty( );
		if( not options.triple.empty( ) ) {
			state.module->setTargetTriple( llvm::Triple( options.triple ) );
		}
		if( not options.data_layout.empty( ) ) {
			state.module->setDataLayout( options.data_layout );
		}
		if( options.debug ) {
			state.debug_begin( options.source_paths );
		}
		// Declare every function first, so that calls can come before
		// definitions and functions can be recursive
		for( auto const *f : prog.functions ) {
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto param_types = std::vector<llvm::Type *>( );
			// An empty object is not passed, see is_empty_object
			bool const result_passed = state.passes_result( *f );
			bool const me_passed = state.passes_me( *f );
			if( result_passed ) {
				// A class or array result is built in storage the caller passes
				param_types.push_back( ptr );
			}
			if( me_passed ) {
				auto const owner_t = prog.types.find( f->owner->name, 0 );
				param_types.push_back( state.passes_me_by_value( *f ) ? state.register_object_type( owner_t ) : ptr );
			}
			for( auto const &p : f->params ) {
				if( not state.passes_param( *p ) ) {
					continue;
				}
				if( state.passes_param_by_value( *f, *p ) ) {
					param_types.push_back( state.register_object_type( p->checked_type ) );
				} else {
					// A MUTABLE parameter is a pointer to the argument
					param_types.push_back( p->is_mutable ? ptr : state.llvm_param_type( p->checked_type ) );
				}
			}
			if( state.can_throw( *f ) ) {
				// Where it puts an error
				param_types.push_back( ptr );
			}
			if( state.passes_place( *f ) ) {
				// Where the program called the library
				param_types.push_back( ptr );
			}
			auto *result = state.result_type( *f );
			auto *fn = llvm::Function::Create( llvm::FunctionType::get( result, param_types, false ),
			                                   llvm::Function::InternalLinkage,
			                                   generate_code_state::mangled_name( *f ),
			                                   state.module.get( ) );
			state.functions[f] = fn;
			if( f->is_cold ) {
				fn->addFnAttr( llvm::Attribute::NoInline );
				fn->addFnAttr( llvm::Attribute::Cold );
			}
			if( f->is_macro ) {
				fn->addFnAttr( "basically.macro" );
			} else if( f->is_noinline or ( options.no_inline and not ast::is_system( f->file ) ) ) {
				fn->addFnAttr( llvm::Attribute::NoInline );
			}
			// No other pointer reaches what these point to during the call, which
			// lets LLVM keep their values in registers across stores through
			// other pointers:
			//   * the result storage, which is always new storage or a temporary
			//   * a read-only object, which is copied when the same object is also
			//     a MUTABLE argument or the changed object of a member function
			//   * an object the function owns, which is its own copy
			//   * the error slot
			// MUTABLE parameters and the object of a member function are not
			// marked noalias: two can refer to the same object, as in swap( a[i], a[j] )
			auto const &layout = state.module->getDataLayout( );
			auto mark_object_ptr = [&]( unsigned index, llvm::Type *pointee, bool writable ) {
				fn->addParamAttr( index, llvm::Attribute::NonNull );
				fn->addParamAttr( index, llvm::Attribute::NoUndef );
				fn->addParamAttr( index,
				                  llvm::Attribute::getWithAlignment( state.ctx, layout.getABITypeAlign( pointee ) ) );
				if( auto const bytes = layout.getTypeAllocSize( pointee ).getFixedValue( ); bytes > 0 ) {
					fn->addParamAttr( index, llvm::Attribute::getWithDereferenceableBytes( state.ctx, bytes ) );
				}
				if( writable ) {
					fn->addParamAttr( index, llvm::Attribute::Writable );
				}
			};
			unsigned arg = 0;
			if( result_passed ) {
				fn->addParamAttr( arg, llvm::Attribute::NoAlias );
				mark_object_ptr( arg, state.llvm_type( f->checked_result_type ), true );
				++arg;
			}
			if( me_passed ) {
				if( not state.passes_me_by_value( *f ) ) {
					auto const owner_t = prog.types.find( f->owner->name, 0 );
					mark_object_ptr( arg, state.class_type( owner_t ), false );
				}
				++arg;
			}
			for( auto const &p : f->params ) {
				if( not state.passes_param( *p ) ) {
					continue;
				}
				if( not state.passes_param_by_value( *f, *p ) ) {
					if( p->is_mutable ) {
						mark_object_ptr( arg, state.llvm_type( p->checked_type ), true );
					} else if( check::passed_by_pointer( p->checked_type ) ) {
						fn->addParamAttr( arg, llvm::Attribute::NoAlias );
						mark_object_ptr( arg, state.llvm_type( p->checked_type ), false );
					} else if( auto *pt = fn->getFunctionType( )->getParamType( arg );
					           pt->isIntegerTy( ) or pt->isFloatingPointTy( ) ) {
						fn->addParamAttr( arg, llvm::Attribute::NoUndef );
					}
				}
				++arg;
			}
			if( state.can_throw( *f ) ) {
				fn->addParamAttr( arg, llvm::Attribute::NoAlias );
				mark_object_ptr( arg, state.error_type( ), true );
			}
			if( result->isIntegerTy( ) or result->isFloatingPointTy( ) ) {
				fn->addRetAttr( llvm::Attribute::NoUndef );
			}
		}
		state.generate_object_functions( );
		for( auto const *f : prog.functions ) {
			if( prog.incomplete.empty( ) ) {
				(void)f->generate_code( state );
				continue;
			}
			// A function that uses a class that is still being checked cannot be
			// part of what is worked out now
			auto leave_out = [&] {
				auto *fn = state.functions.at( f );
				fn->deleteBody( );
				fn->setLinkage( llvm::Function::InternalLinkage );
				state.builder.SetInsertPoint( llvm::BasicBlock::Create( fn->getContext( ), "entry", fn ) );
				state.builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				state.builder.CreateUnreachable( );
			};
			try {
				(void)f->generate_code( state );
			} catch( std::out_of_range const & ) {
				leave_out( );
			} catch( impl::compile_error const & ) {
				leave_out( );
			}
		}
		// The function of an ASM statement that is not called, such as one in a
		// branch for another target, is not kept, as its assembly could be
		// another target's
		for( auto &fn : llvm::make_early_inc_range( *state.module ) ) {
			if( fn.getName( ).starts_with( "__asm." ) and fn.use_empty( ) ) {
				fn.eraseFromParent( );
			}
		}
		// Nor are the functions of the declarations of intrinsics whose calls are
		// made where they are used
		for( auto const *f : prog.functions ) {
			if( f->intrinsic.starts_with( "llvm." ) or f->intrinsic == "target_has" ) {
				if( auto it = state.functions.find( f ); it != state.functions.end( ) and it->second->use_empty( ) ) {
					it->second->eraseFromParent( );
					state.functions.erase( it );
				}
			}
		}
		if( state.evaluating ) {
			auto roots = std::vector<std::string>( );
			for( std::size_t n = 0; n < options.evaluate.size( ); ++n ) {
				state.generate_evaluation( *options.evaluate[n], n );
				roots.push_back( std::format( "basically_ctfe_entry_{}", n ) );
			}
			state.instrument_evaluation( );
			remove_unused_functions( *state.module, roots );
		} else if( prog.main ) {
			generate_c_main( state, *prog.main );
			remove_unused_functions( *state.module );
			for( auto const &[fn, why] : state.unsupported ) {
				if( std::any_of( state.module->begin( ), state.module->end( ),
				                 [&]( llvm::Function const &f ) { return &f == fn; } ) ) {
					impl::do_error( why );
				}
			}
		} else {
			// A library keeps every function, so the program's own must all be
			// supported.  The prelude's that are not give a precondition violation
			for( auto const &[fn, why] : state.unsupported ) {
				for( auto const &[f, llvm_fn] : state.functions ) {
					if( llvm_fn == fn and not ast::is_system( f->file ) ) {
						impl::do_error( why );
					}
				}
			}
		}
		// The libraries that are needed, for the linker
		auto libraries = std::set<std::string>( );
		for( auto const &[name, library] : state.foreign_libraries ) {
			if( state.module->getFunction( name ) ) {
				libraries.insert( library );
			}
		}
		// The prelude's __utf8proc intrinsics call utf8proc
		for( auto const &f : *state.module ) {
			if( f.isDeclaration( ) and f.getName( ).starts_with( "utf8proc_" ) ) {
				libraries.insert( "utf8proc" );
				break;
			}
		}
		// Tasks call the runtime library
		for( auto const &f : *state.module ) {
			if( f.isDeclaration( ) and f.getName( ).starts_with( "basically_task_" ) ) {
				libraries.insert( "basically_runtime" );
				break;
			}
		}
		for( auto const &library : libraries ) {
			state.module->getOrInsertNamedMetadata( "llvm.dependent-libraries" )
			  ->addOperand( llvm::MDNode::get( state.ctx, llvm::MDString::get( state.ctx, library ) ) );
		}
		state.debug_finish( );
		expand_macros( *state.module );
		auto result = std::string( );
		auto os = llvm::raw_string_ostream( result );
		state.module->print( os, nullptr );
		auto errors = std::string( );
		auto es = llvm::raw_string_ostream( errors );
		if( llvm::verifyModule( *state.module, &es ) ) {
			impl::do_error( "Generated invalid IR:\n" + errors + "\n" + result );
		}
		return result;
	}
} // namespace daw::basically::compile
