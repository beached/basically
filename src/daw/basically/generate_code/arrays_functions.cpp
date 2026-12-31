// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/certain_violation.h"
#include "daw/basically/compile/generate_code_state.h"

#include <array>
#include <bit>
#include <format>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/MDBuilder.h>

#include <vector>

// Arrays are { elements, size, capacity, alignment_log2 }.  Alignment is zero
// for malloc storage and gives log2(alignment) for aligned_alloc storage or an
// empty array that will use it.  A capacity of 0 means the array
// owns no storage: it is empty, or borrows its elements from read-only data, as
// those of string literals do.  An empty array is all zero.
//
// A multidimensional array, Type[,], is also the size of each dimension.  Its
// elements are together, with the last index changing fastest, and its size is
// the number of all of them
//
// A fixed array, Type[const 3, 4], is its elements in place, as an LLVM array
// of all of them with the last index changing fastest.  The functions here that
// take an array's address also take a fixed array's, which is its first element
//
// A Char8[] always has a 0 after its last element, so that it can be passed to
// C as a string.  Neither its size nor its capacity counts the 0, and one
// without elements may have no storage, and so no 0

namespace daw::basically::compile {
	namespace {
		enum ArrayField : unsigned {
			Data = 0,
			Size = 1,
			Capacity = 2,
			Alignment = 3,
			Extents = 4
		};
	} // namespace

	void generate_code_state::define_shaped_resize( check::TypePtr t ) {
		// Always new storage, as the elements that stay move to other places.  A
		// row is the elements that differ only in the last index
		auto *f = resize_functions.at( t );
		auto const element = element_of( t );
		auto *zero = builder.getInt64( 0 );
		auto *element_size = llvm::ConstantExpr::getSizeOf( llvm_type( element ) );
		auto *array = f->getArg( 0 );
		auto const leading = t->rank - 1U;
		auto old_extents = std::vector<llvm::Value *>( );
		auto new_extents = std::vector<llvm::Value *>( );
		for( unsigned n = 0; n < t->rank; ++n ) {
			old_extents.push_back( array_extent( t, array, n ) );
			new_extents.push_back( f->getArg( n + 1U ) );
		}
		auto *count = checked_count( new_extents );
		auto *old_last = old_extents[leading];
		auto *new_last = new_extents[leading];
		// None when there are no elements, however many empty rows there are
		auto rows_of = [&]( std::vector<llvm::Value *> const &extents,
		                    llvm::Value *total ) {
			auto *rows = extents[0];
			for( unsigned n = 1; n < leading; ++n ) {
				rows = builder.CreateMul( rows, extents[n] );
			}
			return builder.CreateSelect(
			  builder.CreateICmpEQ( total, zero ), zero, rows, "rows" );
		};
		auto *smallest = builder.CreateSelect(
		  builder.CreateICmpSLT( old_last, new_last ), old_last, new_last );
		/// For a row of an array of extents from: whether an array of extents to
		/// has it too, and which row of that it is
		auto find_row = [&]( llvm::Value *row,
		                     std::vector<llvm::Value *> const &from,
		                     std::vector<llvm::Value *> const &to ) {
			auto indices = std::vector<llvm::Value *>( leading );
			for( unsigned n = leading; n-- > 1; ) {
				indices[n] = builder.CreateURem( row, from[n] );
				row = builder.CreateUDiv( row, from[n] );
			}
			indices[0] = row;
			llvm::Value *has = builder.getTrue( );
			llvm::Value *other = zero;
			for( unsigned n = 0; n < leading; ++n ) {
				has =
				  builder.CreateAnd( has, builder.CreateICmpULT( indices[n], to[n] ) );
				other =
				  builder.CreateAdd( builder.CreateMul( other, to[n] ), indices[n] );
			}
			return std::pair{ has, builder.CreateSelect( has, other, zero ) };
		};
		auto *old_size = array_size( t, array );
		auto *old_data = array_data( t, array );
		auto *old_rows = rows_of( old_extents, old_size );
		auto *alignment =
		  builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax,
		                                 array_alignment( array ),
		                                 default_array_alignment( t ) );
		auto *data = allocate_elements( t, count, alignment );
		if( needs_destroy( element ) ) {
			for_range( zero, old_rows, true, [&]( llvm::Value *row ) {
				auto const has = find_row( row, old_extents, new_extents ).first;
				auto *start = builder.CreateMul( row, old_last );
				for_range(
				  builder.CreateSelect( has, smallest, zero ),
				  old_last,
				  true,
				  [&]( llvm::Value *i ) {
					  destroy_object(
					    element,
					    element_at( t, old_data, builder.CreateAdd( start, i ) ) );
				  } );
			} );
		}
		for_range(
		  zero, rows_of( new_extents, count ), false, [&]( llvm::Value *row ) {
			  auto const [has, old_row] = find_row( row, new_extents, old_extents );
			  auto *start = builder.CreateMul( row, new_last );
			  auto *kept = builder.CreateSelect( has, smallest, zero, "kept" );
			  // Moving an element copies its bytes
			  builder.CreateMemCpy(
			    element_at( t, data, start ),
			    llvm::MaybeAlign( ),
			    element_at( t, old_data, builder.CreateMul( old_row, old_last ) ),
			    llvm::MaybeAlign( ),
			    builder.CreateMul( kept, element_size ) );
			  for_range( kept, new_last, false, [&]( llvm::Value *i ) {
				  construct_element(
				    element, element_at( t, data, builder.CreateAdd( start, i ) ) );
			  } );
		  } );
		free_elements( array_storage( t, array ), array_capacity( t, array ) );
		store_array( array, data, count, count, alignment );
		store_extents( t, array, new_extents );
		builder.CreateRetVoid( );
	}

	void generate_code_state::construct_element( check::TypePtr element,
	                                             llvm::Value *p ) {
		auto const *constructor = check::is_class( element )
		                            ? class_info( element ).default_constructor
		                            : nullptr;
		if( constructor and not has_function( constructor ) ) {
			// Of a generic class, and nothing makes a default one, so it was not
			// checked.  The size then never grows here
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
		} else if( check::is_object( element ) ) {
			construct_default( element, p );
		} else {
			builder.CreateStore( default_value( element ), p );
		}
	}

	llvm::Value *generate_code_state::fixed_as_array( check::TypePtr t,
	                                                  llvm::Value *array,
	                                                  check::TypePtr to,
	                                                  bool copy ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *slot = create_local( llvm_type( to ), "elements" );
		auto *count = array_size( t, array );
		auto extents = std::vector<llvm::Value *>( );
		for( auto const e : t->extents ) {
			extents.push_back(
			  llvm::ConstantInt::get( i64, static_cast<std::uint64_t>( e ) ) );
		}
		store_extents( to, slot, extents );
		if( not copy ) {
			// A capacity of 0 owns nothing, so nothing is freed
			store_array( slot, array, count, llvm::ConstantInt::get( i64, 0 ) );
			return slot;
		}
		auto const element = element_of( t );
		auto *data = allocate_elements( to, count );
		if( check::is_object( element ) ) {
			for_range(
			  llvm::ConstantInt::get( i64, 0 ), count, false, [&]( llvm::Value *i ) {
				  copy_object(
				    element, element_at( t, data, i ), element_at( t, array, i ) );
			  } );
		} else {
			builder.CreateMemCpy( data,
			                      llvm::MaybeAlign( ),
			                      array,
			                      llvm::MaybeAlign( ),
			                      object_size( t ) );
		}
		store_array( slot, data, count, count, default_array_alignment( to ) );
		terminate( to, slot );
		return slot;
	}

	namespace {
		ast::ASTNodeExpression const *
		unwrap_const_expr( ast::ASTNodeExpression const *expr ) {
			while( expr ) {
				if( auto const *b =
				      dynamic_cast<ast::ASTNodeExpressionBracketed const *>( expr );
				    b ) {
					expr = b->expression.get( );
				} else if( auto const *cv =
				             dynamic_cast<ast::ASTNodeExpressionConvert const *>(
				               expr );
				           cv and not cv->target and not cv->function and
				           not cv->constructor and
				           ( check::is_fixed_array( cv->checked_type ) or
				             cv->expression->checked_type == cv->checked_type ) ) {
					expr = cv->expression.get( );
				} else {
					break;
				}
			}
			return expr;
		}
	} // namespace

	llvm::GlobalVariable *
	generate_code_state::constant_array( ast::ASTNodeStatementConst const &c ) {
		auto *g = constant_object( c );
		daw_fail_if( not g, "Expected a constant element of an array CONST" );
		return g;
	}

	llvm::GlobalVariable *
	generate_code_state::constant_object( ast::ASTNodeStatementConst const &c ) {
		if( auto it = constant_arrays.find( &c ); it != constant_arrays.end( ) ) {
			return it->second;
		}
		auto const is_rodata = [&]( auto &self,
		                            ast::ASTNodeExpression const *expr,
		                            check::TypePtr t ) -> bool {
			expr = unwrap_const_expr( expr );
			if( not expr or not t ) {
				return false;
			}
			if( check::is_fixed_array( t ) ) {
				auto const *a =
				  dynamic_cast<ast::ASTNodeExpressionArrayLiteral const *>( expr );
				if( not a ) {
					return false;
				}
				auto const elem = element_of( t );
				for( auto const *leaf : a->leaves( ) ) {
					if( not self( self, leaf, elem ) ) {
						return false;
					}
				}
				return true;
			}
			if( check::is_class( t ) ) {
				auto const *o =
				  dynamic_cast<ast::ASTNodeExpressionConstantObject const *>( expr );
				if( not o ) {
					return false;
				}
				auto const &ci = class_info( t );
				if( ci.is_boxed or ci.is_lambda or ci.is_view or
				    ci.decl->layout == ast::ClassLayout::Union or
				    ci.decl->layout == ast::ClassLayout::Variant or
				    o->values.size( ) != ci.members.size( ) ) {
					return false;
				}
				for( std::size_t n = 0; n < o->values.size( ); ++n ) {
					if( not self(
					      self, o->values[n].get( ), ci.members[n]->checked_type ) ) {
						return false;
					}
				}
				return true;
			}
			if( check::is_object( t ) ) {
				return false;
			}
			// Non-object leaf inside a CONST is already checked to be a compile-time
			// constant
			return true;
		};
		auto const root_t = c.value ? c.value->checked_type : nullptr;
		if( not is_rodata( is_rodata, c.value.get( ), root_t ) ) {
			constant_arrays[&c] = nullptr;
			return nullptr;
		}
		auto const build_rodata = [&]( auto &self,
		                               ast::ASTNodeExpression const *expr,
		                               check::TypePtr t ) -> llvm::Constant * {
			expr = unwrap_const_expr( expr );
			if( check::is_fixed_array( t ) ) {
				auto const &a =
				  dynamic_cast<ast::ASTNodeExpressionArrayLiteral const &>( *expr );
				auto const elem = element_of( t );
				auto values = std::vector<llvm::Constant *>( );
				auto const leaves = a.leaves( );
				values.reserve( leaves.size( ) );
				for( auto const *leaf : leaves ) {
					auto *v = self( self, leaf, elem );
					if( not v ) {
						return nullptr;
					}
					values.push_back( v );
				}
				auto *array_t = llvm::cast<llvm::ArrayType>( llvm_type( t ) );
				return llvm::ConstantArray::get( array_t, values );
			}
			if( check::is_class( t ) ) {
				auto const &o =
				  dynamic_cast<ast::ASTNodeExpressionConstantObject const &>( *expr );
				auto const &ci = class_info( t );
				auto *struct_t = llvm::cast<llvm::StructType>( llvm_type( t ) );
				auto fields =
				  std::vector<llvm::Constant *>( struct_t->getNumElements( ), nullptr );
				for( std::size_t n = 0; n < o.values.size( ); ++n ) {
					auto *v =
					  self( self, o.values[n].get( ), ci.members[n]->checked_type );
					if( not v ) {
						return nullptr;
					}
					fields[member_index.at( ci.members[n] )] = v;
				}
				for( unsigned i = 0; i < struct_t->getNumElements( ); ++i ) {
					if( not fields[i] ) {
						fields[i] =
						  llvm::Constant::getNullValue( struct_t->getElementType( i ) );
					}
				}
				return llvm::ConstantStruct::get( struct_t, fields );
			}
			return llvm::dyn_cast<llvm::Constant>( generate_as( *expr, t ) );
		};
		auto *init = build_rodata( build_rodata, c.value.get( ), root_t );
		if( not init ) {
			constant_arrays[&c] = nullptr;
			return nullptr;
		}
		auto *global = new llvm::GlobalVariable( *module,
		                                         init->getType( ),
		                                         true,
		                                         llvm::GlobalValue::PrivateLinkage,
		                                         init,
		                                         c.name );
		global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
		auto const align = std::max( type_align( root_t ), c.requested_alignment );
		if( align > 1U ) {
			global->setAlignment( llvm::Align( align ) );
		}
		constant_arrays[&c] = global;
		return global;
	}

	void generate_code_state::define_fixed_functions( check::TypePtr t ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const element = element_of( t );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		auto *count = array_size( t, nullptr );
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
			try_targets.clear( );
			scopes.clear( );
			temporaries.clear( );
			push_scope( );
		};
		if( auto it = init_functions.find( t ); it != init_functions.end( ) ) {
			// Each element made as a VAR of its type with no value is
			begin( it->second );
			auto *array = it->second->getArg( 0 );
			for_range( zero, count, false, [&]( llvm::Value *i ) {
				auto const *constructor = check::is_class( element )
				                            ? class_info( element ).default_constructor
				                            : nullptr;
				if( constructor and not has_function( constructor ) ) {
					// As for a resize: nothing makes one
					builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
					return;
				}
				construct_default( element, element_at( t, array, i ) );
			} );
			builder.CreateRetVoid( );
		}
		{
			auto *f = copy_functions.at( t );
			begin( f );
			if( not copyable( t ) ) {
				// Never called: copying one is a compile error
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				builder.CreateUnreachable( );
			} else {
				auto *dest = f->getArg( 0 );
				auto *src = f->getArg( 1 );
				if( check::is_object( element ) ) {
					for_range( zero, count, false, [&]( llvm::Value *i ) {
						copy_object(
						  element, element_at( t, dest, i ), element_at( t, src, i ) );
					} );
				} else {
					builder.CreateMemCpy( dest,
					                      llvm::MaybeAlign( ),
					                      src,
					                      llvm::MaybeAlign( ),
					                      object_size( t ) );
				}
				builder.CreateRetVoid( );
			}
		}
		if( auto it = destroy_functions.find( t );
		    it != destroy_functions.end( ) ) {
			// In reverse order, as an array's elements are
			begin( it->second );
			auto *array = it->second->getArg( 0 );
			for_range( zero, count, true, [&]( llvm::Value *i ) {
				destroy_object( element, element_at( t, array, i ) );
			} );
			builder.CreateRetVoid( );
		}
	}

	void generate_code_state::define_array_functions( check::TypePtr t ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const element = element_of( t );
		auto *element_size = llvm::ConstantExpr::getSizeOf( llvm_type( element ) );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
			try_targets.clear( );
			scopes.clear( );
			temporaries.clear( );
			push_scope( );
		};

		// A copy copies each element.  Arrays of objects that cannot be copied
		// are never copied
		if( not copyable( t ) ) {
			begin( copy_functions.at( t ) );
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			builder.CreateUnreachable( );
		} else {
			auto *f = copy_functions.at( t );
			begin( f );
			auto *dest = f->getArg( 0 );
			auto *src = f->getArg( 1 );
			auto *size = array_size( t, src );
			auto *alignment =
			  builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax,
			                                 array_alignment( src ),
			                                 default_array_alignment( t ) );
			auto extents = std::vector<llvm::Value *>( );
			for( unsigned n = 0; n < t->rank; ++n ) {
				extents.push_back( array_extent( t, src, n ) );
			}
			store_extents( t, dest, extents );
			if( can_borrow( t ) ) {
				// A copy of an array that borrows its elements borrows them too
				auto *borrow = llvm::BasicBlock::Create( ctx, "borrow", f );
				auto *copy = llvm::BasicBlock::Create( ctx, "copy", f );
				builder.CreateCondBr(
				  builder.CreateICmpEQ(
				    builder.CreateLoad( i64, array_field( src, Capacity ) ), zero ),
				  borrow,
				  copy );
				builder.SetInsertPoint( borrow );
				store_array( dest, array_storage( t, src ), size, zero, alignment );
				builder.CreateRetVoid( );
				builder.SetInsertPoint( copy );
			}
			auto *data = allocate_elements( t, size, alignment );
			auto *from = array_data( t, src );
			if( check::is_object( element ) ) {
				for_range( zero, size, false, [&]( llvm::Value *i ) {
					copy_object(
					  element, element_at( t, data, i ), element_at( t, from, i ) );
				} );
			} else {
				builder.CreateMemCpy( data,
				                      llvm::MaybeAlign( ),
				                      from,
				                      llvm::MaybeAlign( ),
				                      builder.CreateMul( size, element_size ) );
			}
			store_array( dest, data, size, size, alignment );
			terminate( t, dest );
			builder.CreateRetVoid( );
		}

		// Destroying destroys each element, in reverse order, then frees the
		// storage
		{
			auto *f = destroy_functions.at( t );
			begin( f );
			auto *array = f->getArg( 0 );
			if( needs_destroy( element ) ) {
				auto *data = array_data( t, array );
				for_range( zero, array_size( t, array ), true, [&]( llvm::Value *i ) {
					destroy_object( element, element_at( t, data, i ) );
				} );
			}
			free_elements( array_storage( t, array ), array_capacity( t, array ) );
			builder.CreateRetVoid( );
		}

		// Reserve makes room for at least count elements.  Growing at least
		// doubles the capacity, and moves the elements, which copies their bytes.
		// When it grows, there is room for at least least elements
		{
			auto *f = reserve_functions.at( t );
			begin( f );
			auto *array = f->getArg( 0 );
			auto *count = f->getArg( 1 );
			auto *capacity = array_capacity( t, array );
			auto *grow = llvm::BasicBlock::Create( ctx, "grow", f );
			auto *done = llvm::BasicBlock::Create( ctx, "done", f );
			builder.CreateCondBr(
			  builder.CreateICmpSLE( count, capacity ), done, grow );
			builder.SetInsertPoint( grow );
			// Moving to larger storage is rare, so it has a function that is not
			// put into its callers.  They are then small enough to be put into
			// theirs, such as String.append.  It takes the array's fields and not
			// its address, which would keep them in memory
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto *grow_storage = llvm::Function::Create(
			  llvm::FunctionType::get(
			    ptr, { ptr, i64, i64, i64, builder.getInt8Ty( ) }, false ),
			  llvm::Function::InternalLinkage,
			  t->display_name( ) + ".$grow",
			  module.get( ) );
			grow_storage->addFnAttr( llvm::Attribute::NoInline );
			grow_storage->addFnAttr( llvm::Attribute::Cold );
			auto *size = array_size( t, array );
			auto *doubled = builder.CreateShl( capacity, 1 );
			auto *larger_count = builder.CreateSelect(
			  builder.CreateICmpSGT( doubled, count ), doubled, count );
			auto *least = f->getArg( 2 );
			auto *new_capacity =
			  builder.CreateSelect( builder.CreateICmpSGT( larger_count, least ),
			                        larger_count,
			                        least,
			                        "new.capacity" );
			auto *alignment =
			  builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax,
			                                 array_alignment( array ),
			                                 default_array_alignment( t ) );
			auto *data = builder.CreateCall(
			  grow_storage,
			  { array_storage( t, array ), size, capacity, new_capacity, alignment },
			  "data" );
			store_array( array, data, size, new_capacity, alignment );
			terminate( t, array );
			builder.CreateBr( done );
			builder.SetInsertPoint( done );
			builder.CreateRetVoid( );

			begin( grow_storage );
			auto *old_storage = grow_storage->getArg( 0 );
			auto const align = type_align( element );
			auto const element_bytes = module->getDataLayout( )
			                             .getTypeAllocSize( llvm_type( element ) )
			                             .getFixedValue( );
			// Zero sized elements have no storage, and realloc of 0 bytes can free
			// and return null
			if( align <= 16U and element_bytes != 0 ) {
				// Storage of its own can often grow where it is, and moving elements
				// only copies their bytes, which realloc does when it cannot
				auto *own = llvm::BasicBlock::Create( ctx, "own", grow_storage );
				auto *borrowed =
				  llvm::BasicBlock::Create( ctx, "borrowed", grow_storage );
				// malloc and free are quicker than realloc for the small blocks that C
				// libraries keep lists of
				constexpr std::uint64_t least_bytes = 1024;
				auto const least_elements = least_bytes / element_bytes;
				auto *large = builder.CreateICmpSGT(
				  grow_storage->getArg( 2 ), builder.getInt64( least_elements ) );
				auto *ordinary = builder.CreateIsNull( grow_storage->getArg( 4 ) );
				builder.CreateCondBr(
				  builder.CreateAnd( large, ordinary ), own, borrowed );
				builder.SetInsertPoint( own );
				auto *product = builder.CreateIntrinsic(
				  llvm::Intrinsic::umul_with_overflow,
				  { i64 },
				  { grow_storage->getArg( 3 ), element_size } );
				trap_if( builder.CreateExtractValue( product, 1 ), "alloc.size" );
				auto *bytes = builder.CreateExtractValue( product, 0, "bytes" );
				if( is_terminated( t ) ) {
					trap_if(
					  builder.CreateICmpEQ( bytes, builder.getInt64( UINT64_MAX ) ),
					  "alloc.size" );
					bytes = builder.CreateAdd( bytes, builder.getInt64( 1 ) );
				}
				auto realloc_fn = module->getOrInsertFunction(
				  "realloc", llvm::FunctionType::get( ptr, { ptr, i64 }, false ) );
				auto *moved =
				  builder.CreateCall( realloc_fn, { old_storage, bytes }, "moved" );
				trap_if( builder.CreateIsNull( moved ),
				         "alloc.failed",
				         std::format( "out of memory allocating %llu bytes for {}",
				                      t->display_name( ) ),
				         { bytes } );
				builder.CreateRet( moved );
				builder.SetInsertPoint( borrowed );
			}
			auto *larger = allocate_elements(
			  t, grow_storage->getArg( 3 ), grow_storage->getArg( 4 ) );
			builder.CreateMemCpy(
			  larger,
			  llvm::MaybeAlign( ),
			  old_storage,
			  llvm::MaybeAlign( ),
			  builder.CreateMul( grow_storage->getArg( 1 ), element_size ) );
			free_elements( old_storage, grow_storage->getArg( 2 ) );
			builder.CreateRet( larger );
		}

		// Resize destroys the elements past count, or adds default constructed
		// ones up to it
		if( t->rank > 1 ) {
			begin( resize_functions.at( t ) );
			define_shaped_resize( t );
		} else {
			auto *f = resize_functions.at( t );
			begin( f );
			auto *array = f->getArg( 0 );
			auto *count = f->getArg( 1 );
			trap_if( builder.CreateICmpSLT( count, zero ), "resize.negative" );
			auto *size = array_size( t, array );
			auto *shrink = llvm::BasicBlock::Create( ctx, "shrink", f );
			auto *grow = llvm::BasicBlock::Create( ctx, "grow", f );
			auto *done = llvm::BasicBlock::Create( ctx, "done", f );
			builder.CreateCondBr(
			  builder.CreateICmpSLT( count, size ), shrink, grow );
			builder.SetInsertPoint( shrink );
			own_elements( t, array );
			if( needs_destroy( element ) ) {
				auto *data = array_data( t, array );
				for_range( count, size, true, [&]( llvm::Value *i ) {
					destroy_object( element, element_at( t, data, i ) );
				} );
			}
			builder.CreateBr( done );
			builder.SetInsertPoint( grow );
			builder.CreateCall( reserve_functions.at( t ), { array, count, zero } );
			auto *data = array_data( t, array );
			for_range( size, count, false, [&]( llvm::Value *i ) {
				construct_element( element, element_at( t, data, i ) );
			} );
			builder.CreateBr( done );
			builder.SetInsertPoint( done );
			set_array_size( t, array, count );
			builder.CreateRetVoid( );
		}
	}

	void
	generate_code_state::build_array( ast::ASTNodeExpressionIndex const &create,
	                                  ast::ASTNodeExpressionCall const *call,
	                                  llvm::Value *dest ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const t = create.checked_type;
		auto const element = create.created_element;
		auto extents = std::vector<llvm::Value *>( );
		for( auto const &index : create.indices ) {
			extents.push_back( generate_as( *index, int64_type( ) ) );
		}
		auto *count = checked_count( extents );
		auto *alignment = default_array_alignment( t );
		if( create.requested_alignment != 0 ) {
			auto const natural = type_align( element );
			if( create.requested_alignment < natural ) {
				impl::do_error( std::format(
				  "Array alignment {} is less than the element alignment {}",
				  create.requested_alignment,
				  natural ) );
			}
			auto *overaligned = builder.CreateICmpUGT(
			  builder.getInt64( create.requested_alignment ), malloc_alignment( ) );
			alignment = builder.CreateSelect(
			  overaligned,
			  builder.getInt8( static_cast<std::uint8_t>(
			    std::countr_zero( create.requested_alignment ) ) ),
			  alignment );
		}
		// The arguments are evaluated once, and every element is made with them
		llvm::Value *value = nullptr;
		llvm::Value *copy_from = nullptr;
		auto constructor_args = std::vector<llvm::Value *>( );
		if( call and call->copies ) {
			copy_from = address_of( *call->params[0] );
		} else if( call and call->constructor ) {
			auto args = std::vector<ast::ASTNodeExpression const *>( );
			for( auto const &p : call->params ) {
				args.push_back( p.get( ) );
			}
			constructor_args = argument_values( *call->constructor, args );
		} else if( not check::is_object( element ) ) {
			value = call and not call->params.empty( )
			          ? generate_as( *call->params[0], element )
			          : default_value( element );
		}
		auto *data = allocate_elements( t, count, alignment );
		// Never expose uninitialized compiler memory during constant evaluation.
		if( create.deferred_initialization and not evaluating ) {
			store_array( dest, data, count, count, alignment );
			store_extents( t, dest, extents );
			terminate( t, dest );
			return;
		}
		for_range(
		  llvm::ConstantInt::get( i64, 0 ), count, false, [&]( llvm::Value *i ) {
			  auto *p = element_at( t, data, i );
			  if( value ) {
				  builder.CreateStore( value, p );
			  } else if( copy_from ) {
				  copy_object( element, p, copy_from );
			  } else if( call and call->constructor ) {
				  // Member initializers run first, then the constructor
				  ensure_object_functions_declared( element );
				  builder.CreateCall( init_functions.at( element ), { p } );
				  (void)call_with( *call->constructor, constructor_args, p, nullptr );
			  } else {
				  construct_default( element, p );
			  }
		  } );
		store_array( dest, data, count, count, alignment );
		store_extents( t, dest, extents );
		terminate( t, dest );
	}

	void generate_code_state::build_array_literal(
	  ast::ASTNodeExpressionArrayLiteral const &literal, llvm::Value *dest ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const t = literal.checked_type;
		auto const element = element_of( t );
		auto const elements = literal.leaves( );
		auto *count = llvm::ConstantInt::get( i64, elements.size( ) );
		if( check::is_array( t ) ) {
			auto extents = std::vector<llvm::Value *>( );
			for( auto const e : literal.shape ) {
				extents.push_back( llvm::ConstantInt::get( i64, e ) );
			}
			store_extents( t, dest, extents );
		}
		if( check::is_fixed_array( t ) ) {
			// In place: constants are copied from read-only data, and other
			// elements are made in their places
			if( literal.read_only ) {
				auto values = std::vector<llvm::Constant *>( );
				for( auto const *e : elements ) {
					if( auto *c =
					      llvm::dyn_cast<llvm::Constant>( generate_as( *e, element ) );
					    c ) {
						values.push_back( c );
					}
				}
				if( values.size( ) == elements.size( ) ) {
					auto *array_t = llvm::cast<llvm::ArrayType>( llvm_type( t ) );
					auto *global = new llvm::GlobalVariable(
					  *module,
					  array_t,
					  true,
					  llvm::GlobalValue::PrivateLinkage,
					  llvm::ConstantArray::get( array_t, values ),
					  "elements" );
					global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
					builder.CreateMemCpy( dest,
					                      llvm::MaybeAlign( ),
					                      global,
					                      llvm::MaybeAlign( ),
					                      object_size( t ) );
					return;
				}
			}
			for( std::size_t n = 0; n < elements.size( ); ++n ) {
				auto *p = element_at( t, dest, llvm::ConstantInt::get( i64, n ) );
				auto const &e = *elements[n];
				if( check::is_object( element ) ) {
					generate_into( e, p );
				} else {
					builder.CreateStore( generate_as( e, element ), p );
				}
			}
			return;
		}
		if( literal.read_only and can_borrow( t ) ) {
			// The elements in read-only data, which the array borrows: a capacity
			// of 0 owns nothing, and the first change copies them to the heap
			auto values = std::vector<llvm::Constant *>( );
			for( auto const *e : elements ) {
				if( auto *c =
				      llvm::dyn_cast<llvm::Constant>( generate_as( *e, element ) );
				    c ) {
					values.push_back( c );
				}
			}
			if( values.size( ) == elements.size( ) ) {
				auto *element_type = llvm_type( element );
				if( is_terminated( t ) ) {
					// A Char8[] is followed by a 0
					values.push_back( llvm::Constant::getNullValue( element_type ) );
				}
				auto *array_t = llvm::ArrayType::get( element_type, values.size( ) );
				auto *global =
				  new llvm::GlobalVariable( *module,
				                            array_t,
				                            true,
				                            llvm::GlobalValue::PrivateLinkage,
				                            llvm::ConstantArray::get( array_t, values ),
				                            "elements" );
				global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
				store_array( dest, global, count, llvm::ConstantInt::get( i64, 0 ) );
				return;
			}
		}
		auto *data = allocate_elements( t, count );
		for( std::size_t n = 0; n < elements.size( ); ++n ) {
			auto *p = element_at( t, data, llvm::ConstantInt::get( i64, n ) );
			auto const &e = *elements[n];
			if( check::is_object( element ) ) {
				generate_into( e, p );
			} else {
				builder.CreateStore( generate_as( e, element ), p );
			}
		}
		store_array( dest, data, count, count, default_array_alignment( t ) );
		terminate( t, dest );
	}

	void generate_code_state::build_embedded_file( std::size_t index,
	                                               llvm::Value *dest ) {
		auto const &ef = prog->embedded_files.at( index );
		if( ef.type == prog->string_type ) {
			builder.CreateStore(
			  string_literal_from_units( ef.bytes, ef.is_ascii )->getInitializer( ),
			  dest );
			return;
		}
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const element = element_of( ef.type );
		auto *element_type = llvm_type( element );
		auto const elem_bytes = static_cast<std::size_t>(
		  module->getDataLayout( ).getTypeStoreSize( element_type ) );
		auto const count = ef.bytes.size( ) / elem_bytes;
		bool const terminated = is_terminated( ef.type );
		if( count == 0 and not terminated ) {
			store_array(
			  dest,
			  llvm::ConstantPointerNull::get( llvm::PointerType::getUnqual( ctx ) ),
			  llvm::ConstantInt::get( i64, 0 ),
			  llvm::ConstantInt::get( i64, 0 ) );
			return;
		}
		auto &global = embedded_globals[index];
		if( not global ) {
			bool const target_be = module->getDataLayout( ).isBigEndian( );
			bool const file_be = ef.endian == 1   ? true
			                     : ef.endian == 0 ? false
			                                      : target_be;
			llvm::Constant *init = nullptr;
			if( elem_bytes <= 8U ) {
				bool const need_swap = elem_bytes > 1U and ( file_be != target_be );
				auto buffer = std::string( );
				auto data = std::string_view( ef.bytes );
				if( need_swap or terminated ) {
					buffer = ef.bytes;
					if( need_swap ) {
						for( std::size_t n = 0; n < count; ++n ) {
							auto *first = buffer.data( ) + n * elem_bytes;
							std::reverse( first, first + elem_bytes );
						}
					}
					if( terminated ) {
						buffer.push_back( '\0' );
					}
					data = buffer;
				}
				auto const total_elems = terminated ? count + 1U : count;
				init = llvm::ConstantDataArray::getRaw(
				  llvm::StringRef( data.data( ), data.size( ) ),
				  total_elems,
				  element_type );
			} else {
				// 128-bit integers (Int128 / UInt128)
				auto read_u64 = [&]( std::size_t offset, bool be ) {
					auto result = std::uint64_t{ 0 };
					for( std::size_t b = 0; b < 8U; ++b ) {
						auto const byte = static_cast<std::uint64_t>(
						  static_cast<unsigned char>( ef.bytes[offset + b] ) );
						result |= byte << ( ( be ? 7U - b : b ) * 8U );
					}
					return result;
				};
				auto values = std::vector<llvm::Constant *>( );
				values.reserve( count );
				for( std::size_t n = 0; n < count; ++n ) {
					auto const off = n * 16U;
					auto const lo =
					  file_be ? read_u64( off + 8U, true ) : read_u64( off, false );
					auto const hi =
					  file_be ? read_u64( off, true ) : read_u64( off + 8U, false );
					values.push_back( llvm::ConstantInt::get(
					  element_type,
					  llvm::APInt( 128U, llvm::ArrayRef<std::uint64_t>{ lo, hi } ) ) );
				}
				init = llvm::ConstantArray::get(
				  llvm::ArrayType::get( element_type, count ), values );
			}
			global = new llvm::GlobalVariable( *module,
			                                   init->getType( ),
			                                   true,
			                                   llvm::GlobalValue::PrivateLinkage,
			                                   init,
			                                   "embedded" );
			global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
			global->setAlignment(
			  module->getDataLayout( ).getABITypeAlign( element_type ) );
		}
		store_array( dest,
		             global,
		             llvm::ConstantInt::get( i64, count ),
		             llvm::ConstantInt::get( i64, 0 ) );
	}
} // namespace daw::basically::compile
