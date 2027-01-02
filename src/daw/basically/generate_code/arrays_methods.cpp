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

		llvm::Instruction *mark_non_negative( llvm::Instruction *load ) {
			auto metadata = llvm::MDBuilder( load->getContext( ) );
			load->setMetadata(
			  llvm::LLVMContext::MD_range,
			  metadata.createRange( llvm::APInt( 64, 0 ),
			                        llvm::APInt( 64, std::uint64_t{ 1 } << 63U ) ) );
			return load;
		}
	} // namespace

	std::pair<llvm::Value *, llvm::Value *> generate_code_state::slice_elements(
	  ast::ASTNodeExpressionMethodCall const &m ) {
		auto const t = m.object->checked_type;
		auto *array = address_of( *m.object );
		auto *start = generate_as( *m.params[0], int64_type( ) );
		auto *given = m.params.size( ) > 1
		                ? generate_as( *m.params[1], int64_type( ) )
		                : nullptr;
		auto *size = array_size( t, array );
		trap_if( builder.CreateICmpUGT( start, size ),
		         "slice.range",
		         "slice from %lld out of range for size %lld",
		         { start, size } );
		auto *rest = builder.CreateSub( size, start );
		if( given ) {
			trap_if( builder.CreateICmpUGT( given, rest ),
			         "slice.range",
			         "slice of %lld from %lld out of range for size %lld",
			         { given, start, size } );
		}
		return { element_at( t, array_data( t, array ), start ),
		         given ? given : rest };
	}

	llvm::Value *
	generate_code_state::array_method( ast::ASTNodeExpressionMethodCall const &m,
	                                   llvm::Value *dest ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		auto *one = llvm::ConstantInt::get( i64, 1 );
		auto const t = m.object->checked_type;
		auto const element = element_of( t );
		auto *element_type = llvm_type( element );
		auto *element_size = llvm::ConstantExpr::getSizeOf( element_type );
		// A slice finds its own
		auto *array = m.array_method == ast::ArrayMethod::Slice
		                ? nullptr
		                : address_of( *m.object );
		auto int_arg = [&]( std::size_t n ) {
			return generate_as( *m.params[n], int64_type( ) );
		};
		auto set_size = [&]( llvm::Value *size ) {
			set_array_size( t, array, size );
		};
		auto reserve = [&]( llvm::Value *count ) {
			ensure_object_functions_declared( t );
			builder.CreateCall( reserve_functions.at( t ), { array, count, zero } );
		};
		/// Reserve for elements that are added, which others are likely to follow
		auto make_room = [&]( llvm::Value *count ) {
			ensure_object_functions_declared( t );
			builder.CreateCall( reserve_functions.at( t ),
			                    { array, count, first_capacity( t ) } );
		};
		/// Copies count elements from src to uninitialized storage at dst
		auto copy_elements =
		  [&]( llvm::Value *dst, llvm::Value *src, llvm::Value *count ) {
			  if( check::is_object( element ) ) {
				  for_range( zero, count, false, [&]( llvm::Value *i ) {
					  copy_object(
					    element, element_at( t, dst, i ), element_at( t, src, i ) );
				  } );
			  } else {
				  builder.CreateMemCpy( dst,
				                        llvm::MaybeAlign( ),
				                        src,
				                        llvm::MaybeAlign( ),
				                        builder.CreateMul( count, element_size ) );
			  }
		  };
		switch( m.array_method ) {
		case ast::ArrayMethod::Size: {
			if( check::is_fixed_array( t ) and not m.params.empty( ) ) {
				// The size of one dimension, from a table of them
				auto sizes = std::vector<llvm::Constant *>( );
				for( auto const e : t->extents ) {
					sizes.push_back(
					  llvm::ConstantInt::get( i64, static_cast<std::uint64_t>( e ) ) );
				}
				auto *table_t = llvm::ArrayType::get( i64, sizes.size( ) );
				auto *table =
				  new llvm::GlobalVariable( *module,
				                            table_t,
				                            true,
				                            llvm::GlobalValue::PrivateLinkage,
				                            llvm::ConstantArray::get( table_t, sizes ),
				                            "sizes" );
				table->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
				auto *dimension = int_arg( 0 );
				auto *dimensions = llvm::ConstantInt::get( i64, sizes.size( ) );
				trap_if( builder.CreateICmpUGE( dimension, dimensions ),
				         "size.dimension",
				         "dimension %lld out of range for %lld dimensions",
				         { dimension, dimensions } );
				return builder.CreateLoad(
				  i64, builder.CreateGEP( table_t, table, { zero, dimension } ) );
			}
			if( not m.params.empty( ) and t->rank > 1 ) {
				auto *dimension = int_arg( 0 );
				auto *dimensions = llvm::ConstantInt::get( i64, t->rank );
				trap_if( builder.CreateICmpUGE( dimension, dimensions ),
				         "size.dimension",
				         "dimension %lld out of range for %lld dimensions",
				         { dimension, dimensions } );
				return mark_non_negative( mark_array_field(
				  builder.CreateLoad( i64, extent_address( t, array, dimension ) ) ) );
			}
			if( not m.params.empty( ) ) {
				// A one dimensional array has only dimension 0
				auto *dimension = int_arg( 0 );
				trap_if( builder.CreateICmpNE( dimension, zero ),
				         "size.dimension",
				         "dimension %lld out of range for 1 dimension",
				         { dimension } );
			}
			return array_size( t, array );
		}
		case ast::ArrayMethod::IsEmpty:
			return builder.CreateICmpEQ( array_size( t, array ), zero );
		case ast::ArrayMethod::Rank:
			return check::is_fixed_array( t )
			         ? llvm::ConstantInt::get(
			             i64, static_cast<std::uint64_t>( t->extents.size( ) ) )
			         : llvm::ConstantInt::get( i64, t->rank );
		case ast::ArrayMethod::Append: {
			// The value is made before the storage can move, so a.append( a[0] )
			// works
			auto *value = prepare_element( element, *m.params[0] );
			auto *size = array_size( t, array );
			make_room( builder.CreateAdd( size, one ) );
			place_element(
			  element, value, element_at( t, array_data( t, array ), size ) );
			set_size( builder.CreateAdd( size, one ) );
			return nullptr;
		}
		case ast::ArrayMethod::AppendAll: {
			auto const *view = check::view_call( m.params[0].get( ) );
			auto *values = static_cast<llvm::Value *>( nullptr );
			if( view and root_of( *view->params[view->params.size( ) - 2] ) and
			    root_of( *view->params[view->params.size( ) - 2] ) ==
			      root_of( *m.object ) ) {
				// Part of what grows, whose elements can move
				values = create_local( llvm_type( t ), "copy" );
				copy_object( t, values, view_elements( *view ) );
				temporaries.push_back( { values, t, nullptr } );
			} else {
				values = address_of( *m.params[0] );
			}
			auto *size = array_size( t, array );
			auto *count = array_size( t, values );
			make_room( builder.CreateAdd( size, count ) );
			// Read after reserving, as values can be this array
			auto *data = array_data( t, array );
			copy_elements(
			  element_at( t, data, size ), array_data( t, values ), count );
			set_size( builder.CreateAdd( size, count ) );
			return nullptr;
		}
		case ast::ArrayMethod::Insert: {
			auto *index = int_arg( 0 );
			auto *value = prepare_element( element, *m.params[1] );
			auto *size = array_size( t, array );
			trap_if( builder.CreateICmpUGT( index, size ),
			         "insert.range",
			         "insert at %lld out of range for size %lld",
			         { index, size } );
			make_room( builder.CreateAdd( size, one ) );
			auto *data = array_data( t, array );
			auto *at = element_at( t, data, index );
			builder.CreateMemMove(
			  element_at( t, data, builder.CreateAdd( index, one ) ),
			  llvm::MaybeAlign( ),
			  at,
			  llvm::MaybeAlign( ),
			  builder.CreateMul( builder.CreateSub( size, index ), element_size ) );
			place_element( element, value, at );
			set_size( builder.CreateAdd( size, one ) );
			return nullptr;
		}
		case ast::ArrayMethod::Remove: {
			auto *index = int_arg( 0 );
			auto *count = m.params.size( ) == 2 ? int_arg( 1 ) : one;
			auto *size = array_size( t, array );
			// Unsigned, so negative values are out of range too
			trap_if( builder.CreateICmpUGT( index, size ),
			         "remove.range",
			         "remove from %lld out of range for size %lld",
			         { index, size } );
			trap_if( builder.CreateICmpUGT( count, builder.CreateSub( size, index ) ),
			         "remove.range",
			         "remove of %lld from %lld out of range for size %lld",
			         { count, index, size } );
			own_elements( t, array );
			auto *data = array_data( t, array );
			auto *end = builder.CreateAdd( index, count );
			if( needs_destroy( element ) ) {
				for_range( index, end, true, [&]( llvm::Value *i ) {
					destroy_object( element, element_at( t, data, i ) );
				} );
			}
			builder.CreateMemMove(
			  element_at( t, data, index ),
			  llvm::MaybeAlign( ),
			  element_at( t, data, end ),
			  llvm::MaybeAlign( ),
			  builder.CreateMul( builder.CreateSub( size, end ), element_size ) );
			set_size( builder.CreateSub( size, count ) );
			return nullptr;
		}
		case ast::ArrayMethod::Pop: {
			auto *size = array_size( t, array );
			trap_if( builder.CreateICmpEQ( size, zero ), "pop.empty" );
			own_elements( t, array );
			auto *last = builder.CreateSub( size, one );
			// The last element is moved out, so it is not destroyed
			auto *p = element_at( t, array_data( t, array ), last );
			auto *value = builder.CreateLoad( element_type, p );
			set_size( last );
			if( check::is_object( element ) ) {
				daw_fail_if( not dest, "Expected storage for the popped element" );
				builder.CreateStore( value, dest );
				return dest;
			}
			return value;
		}
		case ast::ArrayMethod::Resize:
		case ast::ArrayMethod::Clear: {
			auto args = std::vector<llvm::Value *>{ array };
			for( unsigned n = 0; n < t->rank; ++n ) {
				args.push_back(
				  m.array_method == ast::ArrayMethod::Clear ? zero : int_arg( n ) );
			}
			ensure_object_functions_declared( t );
			builder.CreateCall( resize_functions.at( t ), args );
			auto *fn = builder.GetInsertBlock( )->getParent( );
			auto assume_eq = [&]( llvm::Value *actual, llvm::Value *expected ) {
				auto *ok = llvm::BasicBlock::Create( ctx, "resize.post.ok", fn );
				auto *impossible =
				  llvm::BasicBlock::Create( ctx, "resize.post.unreachable", fn );
				builder.CreateCondBr(
				  builder.CreateICmpEQ( actual, expected ), ok, impossible );
				builder.SetInsertPoint( impossible );
				builder.CreateUnreachable( );
				builder.SetInsertPoint( ok );
			};
			if( t->rank == 1U ) {
				assume_eq( array_size( t, array ), args[1] );
			} else {
				for( unsigned n = 0; n < t->rank; ++n ) {
					assume_eq( array_extent( t, array, n ), args[n + 1U] );
				}
			}
			return nullptr;
		}
		case ast::ArrayMethod::Reserve: {
			auto *count = int_arg( 0 );
			trap_if( builder.CreateICmpSLT( count, zero ), "reserve.negative" );
			reserve( count );
			return nullptr;
		}
		case ast::ArrayMethod::Fill: {
			auto *value = prepare_element( element, *m.params[0] );
			own_elements( t, array );
			auto *data = array_data( t, array );
			for_range( zero, array_size( t, array ), false, [&]( llvm::Value *i ) {
				auto *p = element_at( t, data, i );
				if( check::is_object( element ) ) {
					destroy_object( element, p );
					copy_object( element, p, value );
				} else {
					builder.CreateStore( value, p );
				}
			} );
			if( check::is_object( element ) ) {
				destroy_object( element, value );
			}
			return nullptr;
		}
		case ast::ArrayMethod::Reverse: {
			own_elements( t, array );
			auto *size = array_size( t, array );
			auto *data = array_data( t, array );
			auto *last = builder.CreateSub( size, one );
			// Swapping moves the elements, which copies their bytes
			for_range(
			  zero, builder.CreateLShr( size, one ), false, [&]( llvm::Value *i ) {
				  auto *a = element_at( t, data, i );
				  auto *b = element_at( t, data, builder.CreateSub( last, i ) );
				  auto *va = builder.CreateLoad( element_type, a );
				  auto *vb = builder.CreateLoad( element_type, b );
				  builder.CreateStore( vb, a );
				  builder.CreateStore( va, b );
			  } );
			return nullptr;
		}
		case ast::ArrayMethod::Slice: {
			daw_fail_if( not dest, "Expected storage for the slice" );
			auto const [from, count] = slice_elements( m );
			// A fixed array's slice is an array of its elements
			auto const slice_t =
			  check::is_fixed_array( t ) ? prog->types.find( t->identifier, 1 ) : t;
			auto *data = allocate_elements( slice_t, count );
			copy_elements( data, from, count );
			store_array(
			  dest, data, count, count, default_array_alignment( slice_t ) );
			terminate( slice_t, dest );
			return dest;
		}
		case ast::ArrayMethod::None:
			break;
		}
		impl::do_error( "Unexpected array method" );
	}
} // namespace daw::basically::compile

namespace daw::basically::ast {
	/// Type[count] makes an array.  array[index] is an element: its address for
	/// a class, otherwise its value
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionIndex::generate_code(
	  compile::generate_code_state &state ) const {
		if( created_element or ( getter and check::is_object( checked_type ) ) ) {
			return state.object_temporary( *this );
		}
		if( getter ) {
			// An element of a class: its OPERATOR []
			auto args = std::vector<ASTNodeExpression const *>( );
			for( auto const &i : indices ) {
				args.push_back( i.get( ) );
			}
			return state.call( *getter, args, state.address_of( *target ) );
		}
		if( check::is_vector( target->checked_type ) ) {
			// A lane of a vector value
			auto &b = state.builder;
			auto *vector = target->generate_code( state );
			auto *lane = state.lane_index( *target, *indices[0] );
			return b.CreateExtractElement( vector, lane );
		}
		if( auto const *view = check::view_call( target.get( ) );
		    view and not check::passed_by_pointer( checked_type ) ) {
			// Read where it is, so its memory need not be aligned
			auto *array = state.view_elements( *view, true );
			auto *index = state.generate_as( *indices[0], state.int64_type( ) );
			return state.builder.CreateAlignedLoad(
			  state.llvm_type( checked_type ),
			  state.checked_element( target->checked_type, array, index ),
			  llvm::Align( 1 ) );
		}
		auto *address = state.address_of( *this );
		if( check::passed_by_pointer( checked_type ) ) {
			return address;
		}
		return state.mark_number(
		  state.builder.CreateLoad( state.llvm_type( checked_type ), address ) );
	}

	/// Type[count]( args )
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionCall::generate_code(
	  compile::generate_code_state &state ) const {
		if( object_call ) {
			// An object's OPERATOR ()
			return object_call->generate_code( state );
		}
		return state.object_temporary( *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionArrayLiteral::generate_code(
	  compile::generate_code_state &state ) const {
		return state.object_temporary( *this );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionConstantObject::generate_code(
	  compile::generate_code_state &state ) const {
		return state.object_temporary( *this );
	}
} // namespace daw::basically::ast
