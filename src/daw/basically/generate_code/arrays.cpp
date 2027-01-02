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

		[[nodiscard]] llvm::FunctionCallee
		malloc_function( generate_code_state &state ) {
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto callee = state.module->getOrInsertFunction(
			  "malloc",
			  llvm::FunctionType::get(
			    ptr, { llvm::Type::getInt64Ty( state.ctx ) }, false ) );
			// New storage, which nothing else points to
			if( auto *fn = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) );
			    fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  state.ctx,
				  llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr(
				  llvm::Attribute::getWithAllocSizeArgs( state.ctx, 0, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			return callee;
		}

		[[nodiscard]] llvm::FunctionCallee
		free_function( generate_code_state &state ) {
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto callee = state.module->getOrInsertFunction(
			  "free",
			  llvm::FunctionType::get(
			    llvm::Type::getVoidTy( state.ctx ), { ptr }, false ) );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) );
			    fn ) {
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  state.ctx, llvm::AllocFnKind::Free ) );
				fn->addFnAttr( "alloc-family", "malloc" );
				fn->addParamAttr( 0, llvm::Attribute::AllocatedPointer );
			}
			return callee;
		}
	} // namespace

	check::TypePtr generate_code_state::element_of( check::TypePtr array ) const {
		return prog->types.element_of( array );
	}

	check::TypePtr generate_code_state::int64_type( ) const {
		return prog->types.find( "Int64" );
	}

	llvm::Value *generate_code_state::array_field( llvm::Value *array,
	                                               unsigned field ) {
		return builder.CreateStructGEP( array_type( ), array, field );
	}

	check::TypePtr generate_code_state::text_type( ) const {
		return prog->text_type;
	}

	namespace {
		// A tag tells LLVM that the access cannot alias one with another tag, so
		// a tag for a field has to be on every access of it.  A view's __count
		// and __target are class members that are also stored as such, so they
		// have no tag of their own: the count is a "number", and the pointer is
		// not tagged.  Untagged accesses, and unsafe code that reads or writes an
		// array header as numbers, are the limits of this
		void mark( llvm::Instruction *access, char const *kind ) {
			auto &ctx = access->getContext( );
			auto metadata = llvm::MDBuilder( ctx );
			auto *type = metadata.createTBAAScalarTypeNode(
			  kind, metadata.createTBAARoot( "basically" ) );
			access->setMetadata( llvm::LLVMContext::MD_tbaa,
			                     metadata.createTBAAStructTagNode( type, type, 0 ) );
		}

		llvm::Instruction *mark_non_negative( llvm::Instruction *load ) {
			auto metadata = llvm::MDBuilder( load->getContext( ) );
			load->setMetadata(
			  llvm::LLVMContext::MD_range,
			  metadata.createRange( llvm::APInt( 64, 0 ),
			                        llvm::APInt( 64, std::uint64_t{ 1 } << 63U ) ) );
			return load;
		}
	} // namespace

	llvm::Instruction *
	generate_code_state::mark_array_field( llvm::Instruction *access ) {
		mark( access, "array field" );
		return access;
	}

	llvm::Instruction *
	generate_code_state::mark_number( llvm::Instruction *access ) {
		// A vector's lanes are numbers too
		auto const *type = llvm::getLoadStoreType( access )->getScalarType( );
		if( type->isIntegerTy( ) or type->isFloatingPointTy( ) ) {
			mark( access, "number" );
		}
		return access;
	}

	llvm::Value *generate_code_state::array_size( check::TypePtr t,
	                                              llvm::Value *array ) {
		if( check::is_fixed_array( t ) ) {
			return llvm::ConstantInt::get(
			  llvm::Type::getInt64Ty( ctx ),
			  static_cast<std::uint64_t>( check::fixed_count( t ) ) );
		}
		return mark_non_negative( mark_array_field( builder.CreateLoad(
		  llvm::Type::getInt64Ty( ctx ), array_field( array, Size ), "size" ) ) );
	}

	llvm::Value *generate_code_state::array_capacity( check::TypePtr,
	                                                  llvm::Value *array ) {
		return mark_array_field( builder.CreateLoad( llvm::Type::getInt64Ty( ctx ),
		                                             array_field( array, Capacity ),
		                                             "capacity" ) );
	}

	llvm::Value *generate_code_state::array_alignment( llvm::Value *array ) {
		return mark_array_field(
		  builder.CreateLoad( builder.getInt8Ty( ),
		                      array_field( array, Alignment ),
		                      "alignment.log2" ) );
	}

	llvm::Value *
	generate_code_state::default_array_alignment( check::TypePtr t ) {
		auto const natural = type_align( element_of( t ) );
		return builder.getInt8( static_cast<std::uint8_t>(
		  natural > 16U ? std::countr_zero( natural ) : 0 ) );
	}

	llvm::Value *generate_code_state::malloc_alignment( ) {
		// 64-bit targets (Linux, macOS, Windows) guarantee 16-byte malloc
		// alignment; 32-bit targets guarantee 8-byte alignment.
		auto const align = module->getDataLayout( ).getPointerSize( ) >= 8U
		                     ? std::uint64_t{ 16 }
		                     : std::uint64_t{ 8 };
		return builder.getInt64( align );
	}

	llvm::Value *generate_code_state::buffer_alignment( check::TypePtr t,
	                                                    llvm::Value *array ) {
		auto *alignment = array_alignment( array );
		auto const natural = type_align( element_of( t ) );
		auto *element_alignment = builder.getInt64( natural );
		auto *ordinary = builder.CreateBinaryIntrinsic(
		  llvm::Intrinsic::umax, element_alignment, malloc_alignment( ) );
		auto *borrowed =
		  builder.CreateAnd( builder.CreateICmpSLE( array_capacity( t, array ),
		                                            builder.getInt64( 0 ) ),
		                     builder.CreateIsNotNull( array_storage( t, array ) ) );
		auto *aligned = builder.CreateShl(
		  builder.getInt64( 1 ),
		  builder.CreateZExt( alignment, builder.getInt64Ty( ) ) );
		auto *owned = builder.CreateSelect(
		  builder.CreateIsNull( alignment ), ordinary, aligned );
		return builder.CreateSelect( borrowed, element_alignment, owned );
	}

	void generate_code_state::require_matching_array_alignment(
	  check::TypePtr t, llvm::Value *target, llvm::Value *value ) {
		auto *fallback = default_array_alignment( t );
		auto *before = builder.CreateBinaryIntrinsic(
		  llvm::Intrinsic::umax, array_alignment( target ), fallback );
		auto *after = builder.CreateBinaryIntrinsic(
		  llvm::Intrinsic::umax, array_alignment( value ), fallback );
		trap_if( builder.CreateICmpNE( before, after ),
		         "array.alignment",
		         "Cannot assign an array buffer with a different alignment" );
	}

	void generate_code_state::set_array_size( check::TypePtr t,
	                                          llvm::Value *array,
	                                          llvm::Value *size ) {
		(void)mark_array_field(
		  builder.CreateStore( size, array_field( array, Size ) ) );
		terminate( t, array );
	}

	llvm::Value *generate_code_state::array_storage( check::TypePtr,
	                                                 llvm::Value *array ) {
		return mark_array_field(
		  builder.CreateLoad( llvm::PointerType::getUnqual( ctx ),
		                      array_field( array, Data ),
		                      "storage" ) );
	}

	llvm::Value *generate_code_state::array_data( check::TypePtr t,
	                                              llvm::Value *array ) {
		if( check::is_fixed_array( t ) ) {
			return array;
		}
		if( not is_terminated( t ) ) {
			return array_storage( t, array );
		}
		return terminated_data( array );
	}

	llvm::Value *generate_code_state::terminated_data( llvm::Value *array ) {
		// For no elements, a 0 in read-only memory
		auto *data = array_storage( text_type( ), array );
		return builder.CreateSelect( builder.CreateIsNull( data ),
		                             builder.CreateGlobalString( "", "empty" ),
		                             data,
		                             "data" );
	}
	llvm::Value *generate_code_state::element_at( check::TypePtr t,
	                                              llvm::Value *data,
	                                              llvm::Value *index ) {
		return builder.CreateInBoundsGEP(
		  llvm_type( element_of( t ) ), data, { index }, "element" );
	}

	llvm::Value *
	generate_code_state::lane_index( ast::ASTNodeExpression const &vector,
	                                 ast::ASTNodeExpression const &index ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *lane = generate_as( index, int64_type( ) );
		auto const lanes = check::get_type_info( vector.checked_type ).lanes;
		auto *count = llvm::ConstantInt::get( i64, lanes );
		trap_if( builder.CreateICmpUGE( lane, count ),
		         "lane.range",
		         "lane %lld out of range for %lld lanes",
		         { lane, count } );
		return lane;
	}

	llvm::Value *generate_code_state::lanes_address( check::TypePtr t,
	                                                 llvm::Value *array,
	                                                 llvm::Value *index,
	                                                 unsigned lanes ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *count = llvm::ConstantInt::get( i64, lanes );
		llvm::Value *size = nullptr;
		llvm::Value *data = nullptr;
		llvm::Type *elem_ty = nullptr;
		if( t and prog->classes.contains( t ) and prog->classes.at( t ).is_view and
		    prog->classes.at( t ).is_contiguous_view ) {
			auto const &vci = class_info( t );
			data = builder.CreateLoad( builder.getPtrTy( ),
			                           member_address( array, vci.members[0] ),
			                           "view.data" );
			size = mark_number( builder.CreateLoad(
			  i64, member_address( array, vci.members[1] ), "view.count" ) );
			elem_ty = llvm_type( vci.view_element_type );
		} else {
			size = array_size( t, array );
			data = array_data( t, array );
			elem_ty = llvm_type( element_of( t ) );
		}
		auto *last = builder.CreateSub( size, count );
		trap_if( builder.CreateOr(
		           builder.CreateICmpSLT( index, llvm::ConstantInt::get( i64, 0 ) ),
		           builder.CreateICmpSGT( index, last ) ),
		         "lanes.range",
		         "%lld lanes from index %lld out of range for size %lld",
		         { count, index, size } );
		return builder.CreateInBoundsGEP( elem_ty, data, index );
	}

	llvm::Value *
	generate_code_state::load_lanes( check::TypePtr t, llvm::Value *array,
	                                 llvm::Value *index,
	                                 llvm::FixedVectorType *vector ) {
		auto *address = lanes_address( t, array, index, vector->getNumElements( ) );
		// Elements are only as aligned as one element
		return mark_number( builder.CreateAlignedLoad(
		  vector,
		  address,
		  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) ) ) );
	}

	llvm::Value *generate_code_state::load_partial_lanes(
	  check::TypePtr t, llvm::Value *array, llvm::Value *index,
	  llvm::Value *count, llvm::FixedVectorType *vector ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		auto const lanes = vector->getNumElements( );
		auto *lanes_val = llvm::ConstantInt::get( i64, lanes );
		llvm::Value *size = nullptr;
		llvm::Value *data = nullptr;
		llvm::Type *elem_ty = nullptr;
		if( t and prog->classes.contains( t ) and prog->classes.at( t ).is_view and
		    prog->classes.at( t ).is_contiguous_view ) {
			auto const &vci = class_info( t );
			data = builder.CreateLoad( builder.getPtrTy( ),
			                           member_address( array, vci.members[0] ),
			                           "view.data" );
			size = mark_number( builder.CreateLoad(
			  i64, member_address( array, vci.members[1] ), "view.count" ) );
			elem_ty = llvm_type( vci.view_element_type );
		} else {
			size = array_size( t, array );
			data = array_data( t, array );
			elem_ty = llvm_type( element_of( t ) );
		}
		trap_if( builder.CreateOr( builder.CreateICmpSLT( count, zero ),
		                           builder.CreateICmpSGT( count, lanes_val ) ),
		         "lanes.count",
		         "partial load count %lld out of range for %lld lanes",
		         { count, lanes_val } );
		auto *last = builder.CreateSub( size, count );
		trap_if( builder.CreateOr( builder.CreateICmpSLT( index, zero ),
		                           builder.CreateICmpSGT( index, last ) ),
		         "lanes.range",
		         "%lld lanes from index %lld out of range for size %lld",
		         { count, index, size } );
		auto *src = builder.CreateInBoundsGEP( elem_ty, data, index );
		auto const elem_align =
		  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) );
		auto *func = builder.GetInsertBlock( )->getParent( );
		auto *full_bb = llvm::BasicBlock::Create( ctx, "load_partial.full", func );
		auto *tail_bb = llvm::BasicBlock::Create( ctx, "load_partial.tail", func );
		auto *done_bb = llvm::BasicBlock::Create( ctx, "load_partial.done", func );
		builder.CreateCondBr(
		  builder.CreateICmpEQ( count, lanes_val ), full_bb, tail_bb );

		builder.SetInsertPoint( full_bb );
		auto *full_val =
		  mark_number( builder.CreateAlignedLoad( vector, src, elem_align ) );
		builder.CreateBr( done_bb );

		builder.SetInsertPoint( tail_bb );
		auto *slot = create_local( vector, "load_partial.buf" );
		builder.CreateStore( llvm::ConstantAggregateZero::get( vector ), slot );
		auto const elem_bytes = module->getDataLayout( )
		                          .getTypeAllocSize( vector->getElementType( ) )
		                          .getFixedValue( );
		auto *bytes =
		  elem_bytes == 1
		    ? count
		    : builder.CreateMul( count, llvm::ConstantInt::get( i64, elem_bytes ) );
		builder.CreateMemCpy( slot, llvm::Align( 1 ), src, elem_align, bytes );
		auto *tail_val = builder.CreateLoad( vector, slot );
		builder.CreateBr( done_bb );

		builder.SetInsertPoint( done_bb );
		auto *phi = builder.CreatePHI( vector, 2, "load_partial.res" );
		phi->addIncoming( full_val, full_bb );
		phi->addIncoming( tail_val, tail_bb );
		return phi;
	}

	llvm::Value *
	generate_code_state::load_low_lanes( check::TypePtr t, llvm::Value *array,
	                                     llvm::Value *index,
	                                     llvm::FixedVectorType *vector ) {
		auto const half_lanes = vector->getNumElements( ) / 2U;
		auto *address = lanes_address( t, array, index, half_lanes );
		auto const elem_align =
		  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) );
		auto *lo = mark_number(
		  builder.CreateAlignedLoad( builder.getInt64Ty( ), address, elem_align ) );
		auto *v2i64 = llvm::FixedVectorType::get( builder.getInt64Ty( ), 2 );
		auto *zero = llvm::ConstantAggregateZero::get( v2i64 );
		auto *pair = builder.CreateInsertElement( zero, lo, builder.getInt32( 0 ) );
		return builder.CreateBitCast( pair, vector );
	}

	void generate_code_state::store_lanes( check::TypePtr t, llvm::Value *array,
	                                       llvm::Value *index,
	                                       llvm::Value *value ) {
		auto *vector = llvm::cast<llvm::FixedVectorType>( value->getType( ) );
		bool const is_view =
		  t and prog->classes.contains( t ) and prog->classes.at( t ).is_view;
		if( not is_view ) {
			own_elements( t, array );
		}
		auto *address = lanes_address( t, array, index, vector->getNumElements( ) );
		(void)mark_number( builder.CreateAlignedStore(
		  value,
		  address,
		  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) ) ) );
	}

	llvm::Value *generate_code_state::checked_element( check::TypePtr t,
	                                                   llvm::Value *array,
	                                                   llvm::Value *index ) {
		// Compared unsigned, so a negative index is out of range too
		auto *size = array_size( t, array );
		trap_if( builder.CreateICmpUGE( index, size ),
		         "index.range",
		         "index %lld out of range for size %lld",
		         { index, size } );
		return element_at( t, array_data( t, array ), index );
	}

	llvm::Value *
	generate_code_state::allocate_elements( check::TypePtr t, llvm::Value *count,
	                                        llvm::Value *alignment ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *element_size =
		  llvm::ConstantExpr::getSizeOf( llvm_type( element_of( t ) ) );
		auto *product = builder.CreateIntrinsic(
		  llvm::Intrinsic::umul_with_overflow, { i64 }, { count, element_size } );
		trap_if( builder.CreateExtractValue( product, 1 ), "alloc.size" );
		auto *bytes = builder.CreateExtractValue( product, 0, "bytes" );
		bool const has_terminator = is_terminated( t );
		// No storage for no elements, so that a capacity of 0 owns nothing
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *before = builder.GetInsertBlock( );
		auto *allocate = llvm::BasicBlock::Create( ctx, "alloc", f );
		auto *done = llvm::BasicBlock::Create( ctx, "alloc.done", f );
		builder.CreateCondBr(
		  builder.CreateICmpEQ( bytes, llvm::ConstantInt::get( i64, 0 ) ),
		  done,
		  allocate );
		builder.SetInsertPoint( allocate );
		if( has_terminator ) {
			trap_if( builder.CreateICmpEQ( bytes, builder.getInt64( UINT64_MAX ) ),
			         "alloc.size" );
			bytes =
			  builder.CreateAdd( bytes, builder.getInt64( 1 ), "terminated.bytes" );
		}
		if( not alignment ) {
			alignment = default_array_alignment( t );
		}
		auto malloc_data = [&] {
			return builder.CreateCall( malloc_function( *this ), { bytes }, "data" );
		};
		auto aligned_data = [&] {
			// Round up for aligned_alloc, while retaining the logical capacity.
			auto *aligned_alloc =
			  module
			    ->getOrInsertFunction(
			      "aligned_alloc",
			      llvm::FunctionType::get( ptr, { i64, i64 }, false ) )
			    .getCallee( );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( aligned_alloc ); fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addParamAttr( 0, llvm::Attribute::AllocAlign );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr(
				  llvm::Attribute::getWithAllocSizeArgs( ctx, 1, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			auto *align = builder.CreateShl( builder.getInt64( 1 ),
			                                 builder.CreateZExt( alignment, i64 ) );
			auto *rounding = builder.CreateSub( align, builder.getInt64( 1 ) );
			auto *rounded = builder.CreateAnd( builder.CreateAdd( bytes, rounding ),
			                                   builder.CreateNot( rounding ) );
			trap_if( builder.CreateICmpULT( rounded, bytes ), "alloc.size" );
			return builder.CreateCall(
			  llvm::FunctionType::get( ptr, { i64, i64 }, false ),
			  aligned_alloc,
			  { align, rounded },
			  "data" );
		};
		llvm::Value *data = nullptr;
		if( auto *known = llvm::dyn_cast<llvm::ConstantInt>( alignment ) ) {
			data = known->isZero( ) ? malloc_data( ) : aligned_data( );
		} else {
			auto *ordinary = llvm::BasicBlock::Create( ctx, "alloc.ordinary", f );
			auto *aligned = llvm::BasicBlock::Create( ctx, "alloc.aligned", f );
			auto *join = llvm::BasicBlock::Create( ctx, "alloc.join", f );
			builder.CreateCondBr(
			  builder.CreateIsNull( alignment ), ordinary, aligned );
			builder.SetInsertPoint( ordinary );
			auto *ordinary_data = malloc_data( );
			builder.CreateBr( join );
			builder.SetInsertPoint( aligned );
			auto *overaligned_data = aligned_data( );
			auto *aligned_end = builder.GetInsertBlock( );
			builder.CreateBr( join );
			builder.SetInsertPoint( join );
			auto *selected = builder.CreatePHI( ptr, 2, "data" );
			selected->addIncoming( ordinary_data, ordinary );
			selected->addIncoming( overaligned_data, aligned_end );
			data = selected;
		}
		trap_if(
		  builder.CreateICmpEQ( data, llvm::ConstantPointerNull::get( ptr ) ),
		  "alloc.failed",
		  std::format( "out of memory allocating %llu bytes for {}",
		               t->display_name( ) ),
		  { bytes } );
		auto *allocated = builder.GetInsertBlock( );
		builder.CreateBr( done );
		builder.SetInsertPoint( done );
		auto *result = builder.CreatePHI( ptr, 2, "storage" );
		result->addIncoming( llvm::ConstantPointerNull::get( ptr ), before );
		result->addIncoming( data, allocated );
		return result;
	}

	bool generate_code_state::is_terminated( check::TypePtr t ) const {
		return check::is_array( t ) and t->rank == 1 and
		       check::get_type_info( element_of( t ) ).kind ==
		         check::TypeKind::Char8;
	}

	bool generate_code_state::can_borrow( check::TypePtr t ) const {
		return is_terminated( t ) or prog->borrowed_arrays.contains( t );
	}

	void generate_code_state::terminate( check::TypePtr t, llvm::Value *array ) {
		if( not is_terminated( t ) ) {
			return;
		}
		// Borrowed elements are already followed by a 0, and cannot be changed
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *owned = llvm::BasicBlock::Create( ctx, "terminate", f );
		auto *done = llvm::BasicBlock::Create( ctx, "terminated", f );
		auto *capacity = array_capacity( t, array );
		builder.CreateCondBr(
		  builder.CreateICmpNE( capacity, llvm::ConstantInt::get( i64, 0 ) ),
		  owned,
		  done );
		builder.SetInsertPoint( owned );
		builder.CreateStore(
		  builder.getInt8( 0 ),
		  element_at( t, array_data( t, array ), array_size( t, array ) ) );
		builder.CreateBr( done );
		builder.SetInsertPoint( done );
	}

	void generate_code_state::fill_from_c( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *source,
	                                       llvm::Value *count ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		trap_if( builder.CreateICmpSLT( count, zero ), "c.count" );
		trap_if( builder.CreateAnd( builder.CreateIsNull( source ),
		                            builder.CreateICmpNE( count, zero ) ),
		         "c.null" );
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *empty = llvm::BasicBlock::Create( ctx, "c.empty", f );
		auto *copy = llvm::BasicBlock::Create( ctx, "c.copy", f );
		auto *done = llvm::BasicBlock::Create( ctx, "c.done", f );
		builder.CreateCondBr( builder.CreateICmpEQ( count, zero ), empty, copy );
		// An empty array owns no storage
		builder.SetInsertPoint( empty );
		builder.CreateStore( llvm::Constant::getNullValue( llvm_type( t ) ), dest );
		builder.CreateBr( done );
		builder.SetInsertPoint( copy );
		auto *data = allocate_elements( t, count );
		auto *element_size =
		  llvm::ConstantExpr::getSizeOf( llvm_type( element_of( t ) ) );
		builder.CreateMemCpy( data,
		                      llvm::MaybeAlign( ),
		                      source,
		                      llvm::MaybeAlign( ),
		                      builder.CreateMul( count, element_size ) );
		store_array( dest, data, count, count, default_array_alignment( t ) );
		terminate( t, dest );
		builder.CreateBr( done );
		builder.SetInsertPoint( done );
	}

	llvm::Value *generate_code_state::first_capacity( check::TypePtr t ) {
		constexpr std::uint64_t first_bytes = 64;
		auto const size = module->getDataLayout( )
		                    .getTypeAllocSize( llvm_type( element_of( t ) ) )
		                    .getFixedValue( );
		return builder.getInt64( size == 0 ? 0 : first_bytes / size );
	}

	void generate_code_state::own_elements( check::TypePtr t,
	                                        llvm::Value *array ) {
		if( can_borrow( t ) ) {
			// The capacity of a borrowing array is less than its size, so Reserve
			// copies its elements.  Checked here, as it is on every change
			auto *size = array_size( t, array );
			auto *capacity = array_capacity( t, array );
			auto *f = builder.GetInsertBlock( )->getParent( );
			auto *borrowed = llvm::BasicBlock::Create( ctx, "borrowed", f );
			auto *owned = llvm::BasicBlock::Create( ctx, "owned", f );
			builder.CreateCondBr(
			  builder.CreateICmpSLT( capacity, size ), borrowed, owned );
			builder.SetInsertPoint( borrowed );
			ensure_object_functions_declared( t );
			builder.CreateCall(
			  reserve_functions.at( t ),
			  { array, size, llvm::ConstantInt::get( size->getType( ), 0 ) } );
			builder.CreateBr( owned );
			builder.SetInsertPoint( owned );
		}
	}

	generate_code_state::text_units
	generate_code_state::units_of( llvm::Value *text ) {
		// The prelude's String has them in the object, or a pointer and a size
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *store = member_address( text, prog->string_store );
		auto *last = builder.CreateLoad(
		  builder.getInt8Ty( ),
		  builder.CreateConstInBoundsGEP1_64( builder.getInt8Ty( ), store, 23 ) );
		auto *outside =
		  builder.CreateTrunc( last, builder.getInt1Ty( ), "outside" );
		auto *data =
		  builder.CreateSelect( outside,
		                        builder.CreateLoad( builder.getPtrTy( ), store ),
		                        store,
		                        "data" );
		auto *inside = builder.CreateZExt(
		  builder.CreateAnd( builder.CreateLShr( last, 1U ), 31U ), i64 );
		auto *size = builder.CreateSelect(
		  outside,
		  builder.CreateLoad(
		    i64,
		    builder.CreateConstInBoundsGEP1_64( builder.getInt8Ty( ), store, 8 ) ),
		  inside,
		  "size" );
		return { data, size };
	}

	std::pair<llvm::Value *, llvm::Value *>
	generate_code_state::known_string_size( llvm::Value *text ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *store = member_address( text, prog->string_store );
		auto *last = builder.CreateLoad(
		  builder.getInt8Ty( ),
		  builder.CreateConstInBoundsGEP1_64( builder.getInt8Ty( ), store, 23 ) );
		// state == 0 means all ASCII without "\r\n", so Char count == unit count.
		auto *is_ascii =
		  builder.CreateICmpULT( last, builder.getInt8( 64 ), "string.ascii" );
		auto *fn = builder.GetInsertBlock( )->getParent( );
		auto *ascii_bb = llvm::BasicBlock::Create( ctx, "string.size.ascii", fn );
		auto *inline_bb = llvm::BasicBlock::Create( ctx, "string.size.inline", fn );
		auto *heap_bb = llvm::BasicBlock::Create( ctx, "string.size.heap", fn );
		auto *check_places =
		  llvm::BasicBlock::Create( ctx, "string.size.places", fn );
		auto *has_places_bb =
		  llvm::BasicBlock::Create( ctx, "string.size.cached", fn );
		auto *done = llvm::BasicBlock::Create( ctx, "string.size.done", fn );
		builder.CreateCondBr( is_ascii, ascii_bb, check_places );

		builder.SetInsertPoint( ascii_bb );
		auto *is_inline = builder.CreateICmpEQ(
		  builder.CreateAnd( last, builder.getInt8( 1 ) ), builder.getInt8( 0 ) );
		builder.CreateCondBr( is_inline, inline_bb, heap_bb );

		builder.SetInsertPoint( inline_bb );
		auto *inside =
		  builder.CreateZExt( builder.CreateLShr( last, 1U ), i64, "inline.size" );
		builder.CreateBr( done );

		builder.SetInsertPoint( heap_bb );
		auto *heap_count = mark_non_negative( builder.CreateLoad(
		  i64,
		  builder.CreateConstInBoundsGEP1_64( builder.getInt8Ty( ), store, 8 ),
		  "heap.size" ) );
		builder.CreateBr( done );

		builder.SetInsertPoint( check_places );
		if( prog->string_places and prog->char_places_count ) {
			auto *places_slot = member_address( text, prog->string_places );
			auto const &boxed = class_info( prog->string_places->checked_type );
			auto *places_ptr = member_address( places_slot, boxed.maybe );
			auto *has_places = builder.CreateIsNotNull( places_ptr, "has.places" );
			builder.CreateCondBr( has_places, has_places_bb, done );

			builder.SetInsertPoint( has_places_bb );
			auto *cached_count = mark_non_negative( builder.CreateLoad(
			  i64,
			  member_address( places_ptr, prog->char_places_count ),
			  "places.count" ) );
			builder.CreateBr( done );

			builder.SetInsertPoint( done );
			auto *known = builder.CreatePHI( builder.getInt1Ty( ), 4, "size.known" );
			known->addIncoming( builder.getTrue( ), inline_bb );
			known->addIncoming( builder.getTrue( ), heap_bb );
			known->addIncoming( builder.getFalse( ), check_places );
			known->addIncoming( builder.getTrue( ), has_places_bb );
			auto *size = builder.CreatePHI( i64, 4, "string.size" );
			size->addIncoming( inside, inline_bb );
			size->addIncoming( heap_count, heap_bb );
			size->addIncoming( builder.getInt64( 0 ), check_places );
			size->addIncoming( cached_count, has_places_bb );
			return { known, size };
		}
		builder.CreateBr( done );
		builder.SetInsertPoint( has_places_bb );
		builder.CreateUnreachable( );
		builder.SetInsertPoint( done );
		auto *known = builder.CreatePHI( builder.getInt1Ty( ), 3, "size.known" );
		known->addIncoming( builder.getTrue( ), inline_bb );
		known->addIncoming( builder.getTrue( ), heap_bb );
		known->addIncoming( builder.getFalse( ), check_places );
		auto *size = builder.CreatePHI( i64, 3, "string.size" );
		size->addIncoming( inside, inline_bb );
		size->addIncoming( heap_count, heap_bb );
		size->addIncoming( builder.getInt64( 0 ), check_places );
		return { known, size };
	}

	llvm::GlobalVariable *generate_code_state::string_literal(
	  ast::ASTNodeExpressionValueString const &literal ) {
		return string_literal_from_units( literal.units, literal.is_ascii );
	}

	llvm::GlobalVariable *
	generate_code_state::string_literal_from_units( std::string const &units,
	                                                bool is_ascii ) {
		auto &global = string_literals[units];
		if( global ) {
			return global;
		}
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		// What the prelude's String keeps in its last byte: 1 for text that is not
		// in the object, 2 * length for text that is, and 64 * state, where 0 is
		// all ASCII and 3 is not known to be normal
		auto const size = units.size( );
		auto const state = std::uint64_t{ is_ascii ? 0U : 3U } * 64U;
		llvm::Constant *store = nullptr;
		if( size <= 22U ) {
			std::array<std::uint64_t, 3> words{ };
			auto const put = [&]( std::size_t at, std::uint64_t byte ) {
				auto const place =
				  module->getDataLayout( ).isLittleEndian( ) ? at % 8U : 7U - at % 8U;
				words[at / 8U] |= byte << ( place * 8U );
			};
			for( std::size_t n = 0; n < size; ++n ) {
				put( n, static_cast<unsigned char>( units[n] ) );
			}
			put( 23, size * 2U + state );
			store = llvm::ConstantStruct::getAnon(
			  { llvm::ConstantInt::get( i64, words[0] ),
			    llvm::ConstantInt::get( i64, words[1] ),
			    llvm::ConstantInt::get( i64, words[2] ) } );
		} else {
			// A capacity of 0 borrows the units.  This adds the terminating 0
			auto *data = builder.CreateGlobalString( units, "literal" );
			store = llvm::ConstantStruct::getAnon(
			  { data,
			    llvm::ConstantInt::get( i64, size ),
			    llvm::ConstantInt::get( i64, ( 1U + state ) << 56U ) } );
		}
		auto fields = std::vector<llvm::Constant *>(
		  class_type( prog->string_type )->getNumElements( ) );
		for( auto const *m : class_info( prog->string_type ).members ) {
			auto const t = m->checked_type;
			auto *constant =
			  m == prog->string_store
			    ? store
			    : llvm::dyn_cast<llvm::Constant>( m->rhs ? generate_as( *m->rhs, t )
			                                             : default_value( t ) );
			daw_fail_if(
			  not constant,
			  "The members of the prelude's String need constant initializers" );
			fields[member_index.at( m )] = constant;
		}
		// Laid out as a String is, whose first member says its size as words
		auto *value = llvm::ConstantStruct::getAnon( fields );
		auto *st = value->getType( );
		daw_fail_if( module->getDataLayout( ).getTypeAllocSize( st ) !=
		               module->getDataLayout( ).getTypeAllocSize(
		                 class_type( prog->string_type ) ),
		             "Unexpected layout of the prelude's String" );
		global = new llvm::GlobalVariable(
		  *module, st, true, llvm::GlobalValue::PrivateLinkage, value, "string" );
		global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
		return global;
	}

	llvm::Value *
	generate_code_state::object_address( ast::ASTNodeExpression const &e,
	                                     bool is_changed ) {
		auto const *inner = &e;
		while( auto const *b =
		         ast::dyn_cast<ast::ASTNodeExpressionBracketed>( inner ) ) {
			inner = b->expression.get( );
		}
		if( is_changed and
		    ast::dyn_cast<ast::ASTNodeExpressionValueString>( inner ) ) {
			return object_temporary( *inner );
		}
		return address_of( e );
	}

	void generate_code_state::free_elements( llvm::Value *data,
	                                         llvm::Value *capacity ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *owned = builder.CreateICmpNE(
		  capacity, llvm::ConstantInt::get( capacity->getType( ), 0 ) );
		builder.CreateCall(
		  free_function( *this ),
		  { builder.CreateSelect(
		    owned, data, llvm::ConstantPointerNull::get( ptr ) ) } );
	}

	void generate_code_state::store_array( llvm::Value *array, llvm::Value *data,
	                                       llvm::Value *size,
	                                       llvm::Value *capacity,
	                                       llvm::Value *alignment ) {
		(void)mark_array_field(
		  builder.CreateStore( data, array_field( array, Data ) ) );
		(void)mark_array_field(
		  builder.CreateStore( size, array_field( array, Size ) ) );
		(void)mark_array_field(
		  builder.CreateStore( capacity, array_field( array, Capacity ) ) );
		(void)mark_array_field(
		  builder.CreateStore( alignment ? alignment : builder.getInt8( 0 ),
		                       array_field( array, Alignment ) ) );
	}

	void generate_code_state::mark_finite_loop( llvm::BranchInst *back ) {
		auto *finite = llvm::MDNode::get(
		  ctx, llvm::MDString::get( ctx, finite_loop_metadata ) );
		// A loop's metadata starts with itself
		auto *loop = llvm::MDNode::getDistinct( ctx, { nullptr, finite } );
		loop->replaceOperandWith( 0, loop );
		back->setMetadata( llvm::LLVMContext::MD_loop, loop );
	}

	void generate_code_state::for_range(
	  llvm::Value *begin, llvm::Value *end, bool reverse,
	  std::function<void( llvm::Value * )> const &body ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *slot = create_local( i64, "i" );
		builder.CreateStore( reverse ? end : begin, slot );
		auto *cond = llvm::BasicBlock::Create( ctx, "range", f );
		auto *loop = llvm::BasicBlock::Create( ctx, "range.body", f );
		auto *done = llvm::BasicBlock::Create( ctx, "range.done", f );
		builder.CreateBr( cond );
		builder.SetInsertPoint( cond );
		auto *i = builder.CreateLoad( i64, slot, "i" );
		builder.CreateCondBr( reverse ? builder.CreateICmpSGT( i, begin )
		                              : builder.CreateICmpSLT( i, end ),
		                      loop,
		                      done );
		builder.SetInsertPoint( loop );
		auto *one = llvm::ConstantInt::get( i64, 1 );
		if( reverse ) {
			auto *previous = builder.CreateNSWSub( i, one );
			builder.CreateStore( previous, slot );
			body( previous );
		} else {
			body( i );
			builder.CreateStore( builder.CreateNSWAdd( i, one ), slot );
		}
		mark_finite_loop( builder.CreateBr( cond ) );
		builder.SetInsertPoint( done );
	}

	llvm::Value *
	generate_code_state::prepare_element( check::TypePtr element,
	                                      ast::ASTNodeExpression const &e ) {
		if( check::is_object( element ) ) {
			auto *slot = create_local( llvm_type( element ), "element" );
			generate_into( e, slot );
			return slot;
		}
		return generate_as( e, element );
	}

	void generate_code_state::place_element( check::TypePtr element,
	                                         llvm::Value *value,
	                                         llvm::Value *dest ) {
		if( check::is_object( element ) ) {
			// Moving an object copies its bytes
			value = builder.CreateLoad( llvm_type( element ), value );
		}
		builder.CreateStore( value, dest );
	}

	llvm::Value *generate_code_state::object_size( check::TypePtr t ) {
		return llvm::ConstantInt::get( llvm::Type::getInt64Ty( ctx ),
		                               module->getDataLayout( )
		                                 .getTypeAllocSize( llvm_type( t ) )
		                                 .getFixedValue( ) );
	}

	llvm::Value *generate_code_state::extent_address( check::TypePtr t,
	                                                  llvm::Value *array,
	                                                  llvm::Value *dimension ) {
		return builder.CreateInBoundsGEP(
		  array_type( t->rank ),
		  array,
		  { builder.getInt64( 0 ), builder.getInt32( Extents ), dimension },
		  "extent" );
	}

	llvm::Value *generate_code_state::array_extent( check::TypePtr t,
	                                                llvm::Value *array,
	                                                unsigned dimension ) {
		if( check::is_fixed_array( t ) ) {
			return builder.getInt64(
			  static_cast<std::uint64_t>( t->extents[dimension] ) );
		}
		if( t->rank == 1 ) {
			return array_size( t, array );
		}
		return mark_non_negative( mark_array_field( builder.CreateLoad(
		  builder.getInt64Ty( ),
		  extent_address( t, array, builder.getInt64( dimension ) ),
		  "extent" ) ) );
	}

	void generate_code_state::store_extents(
	  check::TypePtr t, llvm::Value *array,
	  std::vector<llvm::Value *> const &extents ) {
		if( t->rank < 2 ) {
			return;
		}
		for( std::size_t n = 0; n < extents.size( ); ++n ) {
			(void)mark_array_field( builder.CreateStore(
			  extents[n], extent_address( t, array, builder.getInt64( n ) ) ) );
		}
	}

	llvm::Value *generate_code_state::checked_count(
	  std::vector<llvm::Value *> const &extents ) {
		auto *i64 = builder.getInt64Ty( );
		llvm::Value *result = nullptr;
		for( auto *extent : extents ) {
			trap_if( builder.CreateICmpSLT( extent, builder.getInt64( 0 ) ),
			         "array.count" );
			if( not result ) {
				result = extent;
				continue;
			}
			auto *product = builder.CreateIntrinsic(
			  llvm::Intrinsic::smul_with_overflow, { i64 }, { result, extent } );
			trap_if( builder.CreateExtractValue( product, 1 ), "array.count" );
			result = builder.CreateExtractValue( product, 0, "count" );
		}
		return result;
	}

	llvm::Value *generate_code_state::shaped_element(
	  check::TypePtr t, llvm::Value *array,
	  std::vector<llvm::Value *> const &indices ) {
		// Compared unsigned, so a negative index is out of range too
		llvm::Value *flat = nullptr;
		for( std::size_t n = 0; n < indices.size( ); ++n ) {
			auto *extent = array_extent( t, array, static_cast<unsigned>( n ) );
			trap_if( builder.CreateICmpUGE( indices[n], extent ),
			         "index.range",
			         std::format(
			           "index %lld out of range for size %lld of dimension {}", n ),
			         { indices[n], extent } );
			flat = flat ? builder.CreateAdd( builder.CreateMul( flat, extent ),
			                                 indices[n] )
			            : indices[n];
		}
		return element_at( t, array_data( t, array ), flat );
	}
} // namespace daw::basically::compile
