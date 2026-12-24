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
#include <llvm/IR/MDBuilder.h>
#include <llvm/IR/Intrinsics.h>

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
// A Char8[] always has a 0 after its last element, so that it can be passed to C
// as a string.  Neither its size nor its capacity counts the 0, and one without
// elements may have no storage, and so no 0

namespace daw::basically::compile {
	namespace {
		enum ArrayField : unsigned { Data = 0, Size = 1, Capacity = 2, Alignment = 3, Extents = 4 };

		[[nodiscard]] llvm::FunctionCallee malloc_function( generate_code_state &state ) {
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto callee = state.module->getOrInsertFunction(
			  "malloc",
			  llvm::FunctionType::get( ptr, { llvm::Type::getInt64Ty( state.ctx ) }, false ) );
			// New storage, which nothing else points to
			if( auto *fn = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) ); fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  state.ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr( llvm::Attribute::getWithAllocSizeArgs( state.ctx, 0, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			return callee;
		}

		[[nodiscard]] llvm::FunctionCallee free_function( generate_code_state &state ) {
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto callee = state.module->getOrInsertFunction(
			  "free", llvm::FunctionType::get( llvm::Type::getVoidTy( state.ctx ), { ptr }, false ) );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) ); fn ) {
				fn->addFnAttr( llvm::Attribute::getWithAllocKind( state.ctx, llvm::AllocFnKind::Free ) );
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

	llvm::Value *generate_code_state::array_field( llvm::Value *array, unsigned field ) {
		return builder.CreateStructGEP( array_type( ), array, field );
	}

	check::TypePtr generate_code_state::text_type( ) const {
		return prog->text_type;
	}

	namespace {
		void mark( llvm::Instruction *access, char const *kind ) {
			auto &ctx = access->getContext( );
			auto metadata = llvm::MDBuilder( ctx );
			auto *type = metadata.createTBAAScalarTypeNode( kind, metadata.createTBAARoot( "basically" ) );
			access->setMetadata( llvm::LLVMContext::MD_tbaa, metadata.createTBAAStructTagNode( type, type, 0 ) );
		}

		llvm::Instruction *mark_non_negative( llvm::Instruction *load ) {
			auto metadata = llvm::MDBuilder( load->getContext( ) );
			load->setMetadata( llvm::LLVMContext::MD_range,
			                   metadata.createRange( llvm::APInt( 64, 0 ),
			                                         llvm::APInt( 64, std::uint64_t{ 1 } << 63U ) ) );
			return load;
		}
	} // namespace

	llvm::Instruction *generate_code_state::mark_array_field( llvm::Instruction *access ) {
		mark( access, "array field" );
		return access;
	}

	llvm::Instruction *generate_code_state::mark_number( llvm::Instruction *access ) {
		auto const *type = llvm::getLoadStoreType( access );
		if( type->isIntegerTy( ) or type->isFloatingPointTy( ) ) {
			mark( access, "number" );
		}
		return access;
	}

	llvm::Value *generate_code_state::array_size( check::TypePtr t, llvm::Value *array ) {
		if( check::is_fixed_array( t ) ) {
			return llvm::ConstantInt::get( llvm::Type::getInt64Ty( ctx ),
			                               static_cast<std::uint64_t>( check::fixed_count( t ) ) );
		}
		return mark_non_negative( mark_array_field(
		  builder.CreateLoad( llvm::Type::getInt64Ty( ctx ), array_field( array, Size ), "size" ) ) );
	}

	llvm::Value *generate_code_state::array_capacity( check::TypePtr, llvm::Value *array ) {
		return mark_array_field( builder.CreateLoad( llvm::Type::getInt64Ty( ctx ), array_field( array, Capacity ),
		                           "capacity" ) );
	}

	llvm::Value *generate_code_state::array_alignment( llvm::Value *array ) {
		return mark_array_field( builder.CreateLoad( builder.getInt8Ty( ),
		                                             array_field( array, Alignment ), "alignment.log2" ) );
	}

	llvm::Value *generate_code_state::default_array_alignment( check::TypePtr t ) {
		auto const natural =
		  module->getDataLayout( ).getABITypeAlign( llvm_type( element_of( t ) ) ).value( );
		return builder.getInt8( static_cast<std::uint8_t>( natural > 16U ? std::countr_zero( natural ) : 0 ) );
	}

	llvm::Value *generate_code_state::malloc_alignment( ) {
		auto callee = module->getOrInsertFunction(
		  "basically_malloc_alignment", llvm::FunctionType::get( builder.getInt64Ty( ), false ) );
		if( auto *fn = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) ); fn ) {
			fn->setMemoryEffects( llvm::MemoryEffects::none( ) );
			fn->addFnAttr( llvm::Attribute::WillReturn );
			fn->addFnAttr( llvm::Attribute::Speculatable );
			fn->addRetAttr( llvm::Attribute::NoUndef );
		}
		foreign_libraries["basically_malloc_alignment"] = "basically_runtime";
		return builder.CreateCall( callee );
	}

	llvm::Value *generate_code_state::buffer_alignment( check::TypePtr t, llvm::Value *array ) {
		auto *alignment = array_alignment( array );
		auto const natural = module->getDataLayout( ).getABITypeAlign( llvm_type( element_of( t ) ) ).value( );
		auto *element_alignment = builder.getInt64( natural );
		auto *ordinary = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, element_alignment,
		                                                malloc_alignment( ) );
		auto *borrowed = builder.CreateAnd( builder.CreateICmpSLE( array_capacity( t, array ), builder.getInt64( 0 ) ),
		                                    builder.CreateIsNotNull( array_storage( t, array ) ) );
		auto *aligned = builder.CreateShl( builder.getInt64( 1 ), builder.CreateZExt( alignment, builder.getInt64Ty( ) ) );
		auto *owned = builder.CreateSelect( builder.CreateIsNull( alignment ), ordinary, aligned );
		return builder.CreateSelect( borrowed, element_alignment, owned );
	}

	void generate_code_state::require_matching_array_alignment( check::TypePtr t, llvm::Value *target,
	                                                            llvm::Value *value ) {
		auto *fallback = default_array_alignment( t );
		auto *before = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, array_alignment( target ), fallback );
		auto *after = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, array_alignment( value ), fallback );
		trap_if( builder.CreateICmpNE( before, after ), "array.alignment",
		         "Cannot assign an array buffer with a different alignment" );
	}

	void generate_code_state::set_array_size( check::TypePtr t, llvm::Value *array,
	                                          llvm::Value *size ) {
		(void)mark_array_field( builder.CreateStore( size, array_field( array, Size ) ) );
		terminate( t, array );
	}

	llvm::Value *generate_code_state::array_storage( check::TypePtr, llvm::Value *array ) {
		return mark_array_field( builder.CreateLoad( llvm::PointerType::getUnqual( ctx ),
		                           array_field( array, Data ), "storage" ) );
	}

	llvm::Value *generate_code_state::array_data( check::TypePtr t, llvm::Value *array ) {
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
		                             builder.CreateGlobalString( "", "empty" ), data, "data" );
	}
	llvm::Value *generate_code_state::element_at( check::TypePtr t, llvm::Value *data,
	                                              llvm::Value *index ) {
		return builder.CreateGEP( llvm_type( element_of( t ) ), data, { index }, "element" );
	}

	llvm::Value *generate_code_state::lane_index( ast::ASTNodeExpression const &vector,
	                                              ast::ASTNodeExpression const &index ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *lane = generate_as( index, int64_type( ) );
		auto const lanes = check::get_type_info( vector.checked_type ).lanes;
		auto *count = llvm::ConstantInt::get( i64, lanes );
		trap_if( builder.CreateICmpUGE( lane, count ), "lane.range", "lane %lld out of range for %lld lanes", { lane, count } );
		return lane;
	}

	llvm::Value *generate_code_state::lanes_address( check::TypePtr t, llvm::Value *array,
	                                                 llvm::Value *index, unsigned lanes ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *count = llvm::ConstantInt::get( i64, lanes );
		auto *size = array_size( t, array );
		auto *last = builder.CreateSub( size, count );
		trap_if( builder.CreateOr( builder.CreateICmpSLT( index, llvm::ConstantInt::get( i64, 0 ) ),
		                           builder.CreateICmpSGT( index, last ) ),
		         "lanes.range", "%lld lanes from index %lld out of range for size %lld", { count, index, size } );
		return builder.CreateGEP( llvm_type( element_of( t ) ), array_data( t, array ), index );
	}

	llvm::Value *generate_code_state::load_lanes( check::TypePtr t, llvm::Value *array,
	                                              llvm::Value *index,
	                                              llvm::FixedVectorType *vector ) {
		auto *address = lanes_address( t, array, index, vector->getNumElements( ) );
		// Elements are only as aligned as one element
		return builder.CreateAlignedLoad( vector, address,
		                                  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) ) );
	}

	void generate_code_state::store_lanes( check::TypePtr t, llvm::Value *array,
	                                       llvm::Value *index, llvm::Value *value ) {
		auto *vector = llvm::cast<llvm::FixedVectorType>( value->getType( ) );
		own_elements( t, array );
		auto *address = lanes_address( t, array, index, vector->getNumElements( ) );
		(void)builder.CreateAlignedStore( value, address,
		                                  module->getDataLayout( ).getABITypeAlign( vector->getElementType( ) ) );
	}

	llvm::Value *generate_code_state::checked_element( check::TypePtr t,
	                                                   llvm::Value *array,
	                                                   llvm::Value *index ) {
		// Compared unsigned, so a negative index is out of range too
		auto *size = array_size( t, array );
		trap_if( builder.CreateICmpUGE( index, size ), "index.range", "index %lld out of range for size %lld", { index, size } );
		return element_at( t, array_data( t, array ), index );
	}

	llvm::Value *generate_code_state::allocate_elements( check::TypePtr t,
	                                                     llvm::Value *count,
	                                                     llvm::Value *alignment ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *element_size = llvm::ConstantExpr::getSizeOf( llvm_type( element_of( t ) ) );
		auto *product = builder.CreateIntrinsic( llvm::Intrinsic::umul_with_overflow, { i64 },
		                                         { count, element_size } );
		trap_if( builder.CreateExtractValue( product, 1 ), "alloc.size" );
		auto *bytes = builder.CreateExtractValue( product, 0, "bytes" );
		bool const has_terminator = is_terminated( t );
		// No storage for no elements, so that a capacity of 0 owns nothing
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *before = builder.GetInsertBlock( );
		auto *allocate = llvm::BasicBlock::Create( ctx, "alloc", f );
		auto *done = llvm::BasicBlock::Create( ctx, "alloc.done", f );
		builder.CreateCondBr( builder.CreateICmpEQ( bytes, llvm::ConstantInt::get( i64, 0 ) ),
		                      done, allocate );
		builder.SetInsertPoint( allocate );
		if( has_terminator ) {
			trap_if( builder.CreateICmpEQ( bytes, builder.getInt64( UINT64_MAX ) ), "alloc.size" );
			bytes = builder.CreateAdd( bytes, builder.getInt64( 1 ), "terminated.bytes" );
		}
		if( not alignment ) {
			alignment = default_array_alignment( t );
		}
		auto malloc_data = [&] {
			return builder.CreateCall( malloc_function( *this ), { bytes }, "data" );
		};
		auto aligned_data = [&] {
			// Round up for aligned_alloc, while retaining the logical capacity.
			auto *aligned_alloc = module->getOrInsertFunction(
			  "aligned_alloc", llvm::FunctionType::get( ptr, { i64, i64 }, false ) ).getCallee( );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( aligned_alloc ); fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addParamAttr( 0, llvm::Attribute::AllocAlign );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr( llvm::Attribute::getWithAllocSizeArgs( ctx, 1, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			auto *align = builder.CreateShl( builder.getInt64( 1 ), builder.CreateZExt( alignment, i64 ) );
			auto *rounding = builder.CreateSub( align, builder.getInt64( 1 ) );
			auto *rounded = builder.CreateAnd( builder.CreateAdd( bytes, rounding ), builder.CreateNot( rounding ) );
			trap_if( builder.CreateICmpULT( rounded, bytes ), "alloc.size" );
			return builder.CreateCall( llvm::FunctionType::get( ptr, { i64, i64 }, false ), aligned_alloc,
			                           { align, rounded }, "data" );
		};
		llvm::Value *data = nullptr;
		if( auto *known = llvm::dyn_cast<llvm::ConstantInt>( alignment ) ) {
			data = known->isZero( ) ? malloc_data( ) : aligned_data( );
		} else {
			auto *ordinary = llvm::BasicBlock::Create( ctx, "alloc.ordinary", f );
			auto *aligned = llvm::BasicBlock::Create( ctx, "alloc.aligned", f );
			auto *join = llvm::BasicBlock::Create( ctx, "alloc.join", f );
			builder.CreateCondBr( builder.CreateIsNull( alignment ), ordinary, aligned );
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
		trap_if( builder.CreateICmpEQ( data, llvm::ConstantPointerNull::get( ptr ) ),
		         "alloc.failed" );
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
		       check::get_type_info( element_of( t ) ).kind == check::TypeKind::Char8;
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
		builder.CreateCondBr( builder.CreateICmpNE( capacity, llvm::ConstantInt::get( i64, 0 ) ),
		                      owned, done );
		builder.SetInsertPoint( owned );
		builder.CreateStore( builder.getInt8( 0 ),
		                     element_at( t, array_data( t, array ), array_size( t, array ) ) );
		builder.CreateBr( done );
		builder.SetInsertPoint( done );
	}

	void generate_code_state::fill_from_c( check::TypePtr t, llvm::Value *dest,
	                                       llvm::Value *source, llvm::Value *count ) {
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
		auto *element_size = llvm::ConstantExpr::getSizeOf( llvm_type( element_of( t ) ) );
		builder.CreateMemCpy( data, llvm::MaybeAlign( ), source, llvm::MaybeAlign( ),
		                      builder.CreateMul( count, element_size ) );
		store_array( dest, data, count, count, default_array_alignment( t ) );
		terminate( t, dest );
		builder.CreateBr( done );
		builder.SetInsertPoint( done );
	}

	llvm::Value *generate_code_state::first_capacity( check::TypePtr t ) {
		constexpr std::uint64_t first_bytes = 64;
		auto const size = module->getDataLayout( ).getTypeAllocSize( llvm_type( element_of( t ) ) ).getFixedValue( );
		return builder.getInt64( size == 0 ? 0 : first_bytes / size );
	}

	void generate_code_state::own_elements( check::TypePtr t, llvm::Value *array ) {
		if( can_borrow( t ) ) {
			// The capacity of a borrowing array is less than its size, so Reserve
			// copies its elements.  Checked here, as it is on every change
			auto *size = array_size( t, array );
			auto *capacity = array_capacity( t, array );
			auto *f = builder.GetInsertBlock( )->getParent( );
			auto *borrowed = llvm::BasicBlock::Create( ctx, "borrowed", f );
			auto *owned = llvm::BasicBlock::Create( ctx, "owned", f );
			builder.CreateCondBr( builder.CreateICmpSLT( capacity, size ), borrowed, owned );
			builder.SetInsertPoint( borrowed );
			builder.CreateCall( reserve_functions.at( t ), { array, size, llvm::ConstantInt::get( size->getType( ), 0 ) } );
			builder.CreateBr( owned );
			builder.SetInsertPoint( owned );
		}
	}

	generate_code_state::text_units generate_code_state::units_of( llvm::Value *text ) {
		// The prelude's String has them in the object, or a pointer and a size
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *store = member_address( text, prog->string_store );
		auto *last = builder.CreateLoad( builder.getInt8Ty( ), builder.CreateConstGEP1_64( builder.getInt8Ty( ), store, 23 ) );
		auto *outside = builder.CreateTrunc( last, builder.getInt1Ty( ), "outside" );
		auto *data = builder.CreateSelect( outside, builder.CreateLoad( builder.getPtrTy( ), store ), store, "data" );
		auto *inside = builder.CreateZExt( builder.CreateAnd( builder.CreateLShr( last, 1U ), 31U ), i64 );
		auto *size = builder.CreateSelect(
		  outside, builder.CreateLoad( i64, builder.CreateConstGEP1_64( builder.getInt8Ty( ), store, 8 ) ), inside, "size" );
		return { data, size };
	}

	std::pair<llvm::Value *, llvm::Value *> generate_code_state::known_string_size( llvm::Value *text ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *store = member_address( text, prog->string_store );
		auto *last = builder.CreateLoad( builder.getInt8Ty( ),
		                                 builder.CreateConstGEP1_64( builder.getInt8Ty( ), store, 23 ) );
		// state == 0 means all ASCII without "\r\n", so Char count == unit count.
		auto *is_ascii = builder.CreateICmpULT( last, builder.getInt8( 64 ), "string.ascii" );
		auto *fn = builder.GetInsertBlock( )->getParent( );
		auto *ascii_bb = llvm::BasicBlock::Create( ctx, "string.size.ascii", fn );
		auto *inline_bb = llvm::BasicBlock::Create( ctx, "string.size.inline", fn );
		auto *heap_bb = llvm::BasicBlock::Create( ctx, "string.size.heap", fn );
		auto *check_places = llvm::BasicBlock::Create( ctx, "string.size.places", fn );
		auto *has_places_bb = llvm::BasicBlock::Create( ctx, "string.size.cached", fn );
		auto *done = llvm::BasicBlock::Create( ctx, "string.size.done", fn );
		builder.CreateCondBr( is_ascii, ascii_bb, check_places );

		builder.SetInsertPoint( ascii_bb );
		auto *is_inline = builder.CreateICmpEQ( builder.CreateAnd( last, builder.getInt8( 1 ) ), builder.getInt8( 0 ) );
		builder.CreateCondBr( is_inline, inline_bb, heap_bb );

		builder.SetInsertPoint( inline_bb );
		auto *inside = builder.CreateZExt( builder.CreateLShr( last, 1U ), i64, "inline.size" );
		builder.CreateBr( done );

		builder.SetInsertPoint( heap_bb );
		auto *heap_count = mark_non_negative(
		  builder.CreateLoad( i64, builder.CreateConstGEP1_64( builder.getInt8Ty( ), store, 8 ), "heap.size" ) );
		builder.CreateBr( done );

		builder.SetInsertPoint( check_places );
		if( prog->string_places and prog->char_places_count ) {
			auto *places_slot = member_address( text, prog->string_places );
			auto const &boxed = class_info( prog->string_places->checked_type );
			auto *places_ptr = member_address( places_slot, boxed.maybe );
			auto *has_places = builder.CreateIsNotNull( places_ptr, "has.places" );
			builder.CreateCondBr( has_places, has_places_bb, done );

			builder.SetInsertPoint( has_places_bb );
			auto *cached_count = mark_non_negative(
			  builder.CreateLoad( i64, member_address( places_ptr, prog->char_places_count ), "places.count" ) );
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
		auto &global = string_literals[literal.units];
		if( global ) {
			return global;
		}
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		// What the prelude's String keeps in its last byte: 1 for text that is not
		// in the object, 2 * length for text that is, and 64 * state, where 0 is
		// all ASCII and 3 is not known to be normal
		auto const size = literal.units.size( );
		auto const state = std::uint64_t{ literal.is_ascii ? 0U : 3U } * 64U;
		llvm::Constant *store = nullptr;
		if( size <= 22U ) {
			std::array<std::uint64_t, 3> words{ };
			auto const put = [&]( std::size_t at, std::uint64_t byte ) {
				auto const place = module->getDataLayout( ).isLittleEndian( ) ? at % 8U : 7U - at % 8U;
				words[at / 8U] |= byte << ( place * 8U );
			};
			for( std::size_t n = 0; n < size; ++n ) {
				put( n, static_cast<unsigned char>( literal.units[n] ) );
			}
			put( 23, size * 2U + state );
			store = llvm::ConstantStruct::getAnon(
			  { llvm::ConstantInt::get( i64, words[0] ), llvm::ConstantInt::get( i64, words[1] ),
			    llvm::ConstantInt::get( i64, words[2] ) } );
		} else {
			// A capacity of 0 borrows the units.  This adds the terminating 0
			auto *data = builder.CreateGlobalString( literal.units, "literal" );
			store = llvm::ConstantStruct::getAnon( { data, llvm::ConstantInt::get( i64, size ),
			                                         llvm::ConstantInt::get( i64, ( 1U + state ) << 56U ) } );
		}
		auto fields = std::vector<llvm::Constant *>( class_type( prog->string_type )->getNumElements( ) );
		for( auto const *m : class_info( prog->string_type ).members ) {
			auto const t = m->checked_type;
			auto *constant = m == prog->string_store
			                   ? store
			                   : llvm::dyn_cast<llvm::Constant>( m->rhs ? generate_as( *m->rhs, t ) : default_value( t ) );
			daw_fail_if( not constant,
			             "The members of the prelude's String need constant initializers" );
			fields[member_index.at( m )] = constant;
		}
		// Laid out as a String is, whose first member says its size as words
		auto *value = llvm::ConstantStruct::getAnon( fields );
		auto *st = value->getType( );
		daw_fail_if( module->getDataLayout( ).getTypeAllocSize( st ) !=
		               module->getDataLayout( ).getTypeAllocSize( class_type( prog->string_type ) ),
		             "Unexpected layout of the prelude's String" );
		global = new llvm::GlobalVariable( *module, st, true, llvm::GlobalValue::PrivateLinkage,
		                                   value, "string" );
		global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
		return global;
	}

	llvm::Value *generate_code_state::object_address( ast::ASTNodeExpression const &e,
	                                                  bool is_changed ) {
		auto const *inner = &e;
		while( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( inner ) ) {
			inner = b->expression.get( );
		}
		if( is_changed and dynamic_cast<ast::ASTNodeExpressionValueString const *>( inner ) ) {
			return object_temporary( *inner );
		}
		return address_of( e );
	}

	void generate_code_state::free_elements( llvm::Value *data, llvm::Value *capacity ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *owned = builder.CreateICmpNE( capacity, llvm::ConstantInt::get( capacity->getType( ), 0 ) );
		builder.CreateCall( free_function( *this ),
		                    { builder.CreateSelect( owned, data, llvm::ConstantPointerNull::get( ptr ) ) } );
	}

	void generate_code_state::store_array( llvm::Value *array, llvm::Value *data,
	                                       llvm::Value *size, llvm::Value *capacity,
	                                       llvm::Value *alignment ) {
		(void)mark_array_field( builder.CreateStore( data, array_field( array, Data ) ) );
		(void)mark_array_field( builder.CreateStore( size, array_field( array, Size ) ) );
		(void)mark_array_field( builder.CreateStore( capacity, array_field( array, Capacity ) ) );
		(void)mark_array_field( builder.CreateStore( alignment ? alignment : builder.getInt8( 0 ),
		                                             array_field( array, Alignment ) ) );
	}

	void generate_code_state::mark_finite_loop( llvm::BranchInst *back ) {
		auto *finite = llvm::MDNode::get( ctx, llvm::MDString::get( ctx, finite_loop_metadata ) );
		// A loop's metadata starts with itself
		auto *loop = llvm::MDNode::getDistinct( ctx, { nullptr, finite } );
		loop->replaceOperandWith( 0, loop );
		back->setMetadata( llvm::LLVMContext::MD_loop, loop );
	}

	void generate_code_state::for_range( llvm::Value *begin, llvm::Value *end, bool reverse,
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
		                      loop, done );
		builder.SetInsertPoint( loop );
		auto *one = llvm::ConstantInt::get( i64, 1 );
		if( reverse ) {
			auto *previous = builder.CreateSub( i, one );
			builder.CreateStore( previous, slot );
			body( previous );
		} else {
			body( i );
			builder.CreateStore( builder.CreateAdd( i, one ), slot );
		}
		mark_finite_loop( builder.CreateBr( cond ) );
		builder.SetInsertPoint( done );
	}

	llvm::Value *generate_code_state::prepare_element( check::TypePtr element,
	                                                   ast::ASTNodeExpression const &e ) {
		if( check::is_object( element ) ) {
			auto *slot = create_local( llvm_type( element ), "element" );
			generate_into( e, slot );
			return slot;
		}
		return generate_as( e, element );
	}

	void generate_code_state::place_element( check::TypePtr element, llvm::Value *value,
	                                         llvm::Value *dest ) {
		if( check::is_object( element ) ) {
			// Moving an object copies its bytes
			value = builder.CreateLoad( llvm_type( element ), value );
		}
		builder.CreateStore( value, dest );
	}

	llvm::Value *generate_code_state::object_size( check::TypePtr t ) {
		return llvm::ConstantInt::get(
		  llvm::Type::getInt64Ty( ctx ),
		  module->getDataLayout( ).getTypeAllocSize( llvm_type( t ) ).getFixedValue( ) );
	}

	llvm::Value *generate_code_state::extent_address( check::TypePtr t, llvm::Value *array,
	                                                  llvm::Value *dimension ) {
		return builder.CreateGEP( array_type( t->rank ), array,
		                          { builder.getInt64( 0 ), builder.getInt32( Extents ), dimension }, "extent" );
	}

	llvm::Value *generate_code_state::array_extent( check::TypePtr t, llvm::Value *array,
	                                                unsigned dimension ) {
		if( check::is_fixed_array( t ) ) {
			return builder.getInt64( static_cast<std::uint64_t>( t->extents[dimension] ) );
		}
		if( t->rank == 1 ) {
			return array_size( t, array );
		}
		return mark_non_negative( builder.CreateLoad(
		  builder.getInt64Ty( ), extent_address( t, array, builder.getInt64( dimension ) ), "extent" ) );
	}

	void generate_code_state::store_extents( check::TypePtr t, llvm::Value *array,
	                                         std::vector<llvm::Value *> const &extents ) {
		if( t->rank < 2 ) {
			return;
		}
		for( std::size_t n = 0; n < extents.size( ); ++n ) {
			builder.CreateStore( extents[n], extent_address( t, array, builder.getInt64( n ) ) );
		}
	}

	llvm::Value *generate_code_state::checked_count( std::vector<llvm::Value *> const &extents ) {
		auto *i64 = builder.getInt64Ty( );
		llvm::Value *result = nullptr;
		for( auto *extent : extents ) {
			trap_if( builder.CreateICmpSLT( extent, builder.getInt64( 0 ) ), "array.count" );
			if( not result ) {
				result = extent;
				continue;
			}
			auto *product =
			  builder.CreateIntrinsic( llvm::Intrinsic::smul_with_overflow, { i64 }, { result, extent } );
			trap_if( builder.CreateExtractValue( product, 1 ), "array.count" );
			result = builder.CreateExtractValue( product, 0, "count" );
		}
		return result;
	}

	llvm::Value *generate_code_state::shaped_element( check::TypePtr t, llvm::Value *array,
	                                                  std::vector<llvm::Value *> const &indices ) {
		// Compared unsigned, so a negative index is out of range too
		llvm::Value *flat = nullptr;
		for( std::size_t n = 0; n < indices.size( ); ++n ) {
			auto *extent = array_extent( t, array, static_cast<unsigned>( n ) );
			trap_if( builder.CreateICmpUGE( indices[n], extent ), "index.range",
			         std::format( "index %lld out of range for size %lld of dimension {}", n ), { indices[n], extent } );
			flat = flat ? builder.CreateAdd( builder.CreateMul( flat, extent ), indices[n] ) : indices[n];
		}
		return element_at( t, array_data( t, array ), flat );
	}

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
		auto rows_of = [&]( std::vector<llvm::Value *> const &extents, llvm::Value *total ) {
			auto *rows = extents[0];
			for( unsigned n = 1; n < leading; ++n ) {
				rows = builder.CreateMul( rows, extents[n] );
			}
			return builder.CreateSelect( builder.CreateICmpEQ( total, zero ), zero, rows, "rows" );
		};
		auto *smallest = builder.CreateSelect( builder.CreateICmpSLT( old_last, new_last ), old_last, new_last );
		/// For a row of an array of extents from: whether an array of extents to
		/// has it too, and which row of that it is
		auto find_row = [&]( llvm::Value *row, std::vector<llvm::Value *> const &from,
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
				has = builder.CreateAnd( has, builder.CreateICmpULT( indices[n], to[n] ) );
				other = builder.CreateAdd( builder.CreateMul( other, to[n] ), indices[n] );
			}
			return std::pair{ has, builder.CreateSelect( has, other, zero ) };
		};
		auto *old_size = array_size( t, array );
		auto *old_data = array_data( t, array );
		auto *old_rows = rows_of( old_extents, old_size );
		auto *alignment = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, array_alignment( array ),
		                                                 default_array_alignment( t ) );
		auto *data = allocate_elements( t, count, alignment );
		if( needs_destroy( element ) ) {
			for_range( zero, old_rows, true, [&]( llvm::Value *row ) {
				auto const has = find_row( row, old_extents, new_extents ).first;
				auto *start = builder.CreateMul( row, old_last );
				for_range( builder.CreateSelect( has, smallest, zero ), old_last, true, [&]( llvm::Value *i ) {
					destroy_object( element, element_at( t, old_data, builder.CreateAdd( start, i ) ) );
				} );
			} );
		}
		for_range( zero, rows_of( new_extents, count ), false, [&]( llvm::Value *row ) {
			auto const [has, old_row] = find_row( row, new_extents, old_extents );
			auto *start = builder.CreateMul( row, new_last );
			auto *kept = builder.CreateSelect( has, smallest, zero, "kept" );
			// Moving an element copies its bytes
			builder.CreateMemCpy( element_at( t, data, start ), llvm::MaybeAlign( ),
			                      element_at( t, old_data, builder.CreateMul( old_row, old_last ) ),
			                      llvm::MaybeAlign( ), builder.CreateMul( kept, element_size ) );
			for_range( kept, new_last, false, [&]( llvm::Value *i ) {
				construct_element( element, element_at( t, data, builder.CreateAdd( start, i ) ) );
			} );
		} );
		free_elements( array_storage( t, array ), array_capacity( t, array ) );
		store_array( array, data, count, count, alignment );
		store_extents( t, array, new_extents );
		builder.CreateRetVoid( );
	}

	void generate_code_state::construct_element( check::TypePtr element, llvm::Value *p ) {
		auto const *constructor =
		  check::is_class( element ) ? class_info( element ).default_constructor : nullptr;
		if( constructor and not functions.contains( constructor ) ) {
			// Of a generic class, and nothing makes a default one, so it was not
			// checked.  The size then never grows here
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
		} else if( check::is_object( element ) ) {
			construct_default( element, p );
		} else {
			builder.CreateStore( default_value( element ), p );
		}
	}

	llvm::Value *generate_code_state::fixed_as_array( check::TypePtr t, llvm::Value *array,
	                                                  check::TypePtr to, bool copy ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *slot = create_local( llvm_type( to ), "elements" );
		auto *count = array_size( t, array );
		auto extents = std::vector<llvm::Value *>( );
		for( auto const e : t->extents ) {
			extents.push_back( llvm::ConstantInt::get( i64, static_cast<std::uint64_t>( e ) ) );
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
			for_range( llvm::ConstantInt::get( i64, 0 ), count, false, [&]( llvm::Value *i ) {
				copy_object( element, element_at( t, data, i ), element_at( t, array, i ) );
			} );
		} else {
			builder.CreateMemCpy( data, llvm::MaybeAlign( ), array, llvm::MaybeAlign( ), object_size( t ) );
		}
		store_array( slot, data, count, count, default_array_alignment( to ) );
		terminate( to, slot );
		return slot;
	}

	llvm::GlobalVariable *generate_code_state::constant_array( ast::ASTNodeStatementConst const &c ) {
		auto &global = constant_arrays[&c];
		if( global ) {
			return global;
		}
		auto const *literal = c.value.get( );
		while( true ) {
			if( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( literal ); b ) {
				literal = b->expression.get( );
			} else if( auto const *cv = dynamic_cast<ast::ASTNodeExpressionConvert const *>( literal ); cv ) {
				literal = cv->expression.get( );
			} else {
				break;
			}
		}
		auto const &a = dynamic_cast<ast::ASTNodeExpressionArrayLiteral const &>( *literal );
		auto const t = a.checked_type;
		auto const element = element_of( t );
		auto values = std::vector<llvm::Constant *>( );
		for( auto const *e : a.leaves( ) ) {
			auto *v = llvm::dyn_cast<llvm::Constant>( generate_as( *e, element ) );
			daw_fail_if( not v, "Expected a constant element of an array CONST" );
			values.push_back( v );
		}
		auto *array_t = llvm::cast<llvm::ArrayType>( llvm_type( t ) );
		global = new llvm::GlobalVariable( *module, array_t, true, llvm::GlobalValue::PrivateLinkage,
		                                   llvm::ConstantArray::get( array_t, values ), c.name );
		global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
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
				auto const *constructor =
				  check::is_class( element ) ? class_info( element ).default_constructor : nullptr;
				if( constructor and not functions.contains( constructor ) ) {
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
						copy_object( element, element_at( t, dest, i ), element_at( t, src, i ) );
					} );
				} else {
					builder.CreateMemCpy( dest, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ), object_size( t ) );
				}
				builder.CreateRetVoid( );
			}
		}
		if( auto it = destroy_functions.find( t ); it != destroy_functions.end( ) ) {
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
			auto *alignment = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, array_alignment( src ),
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
				  builder.CreateICmpEQ( builder.CreateLoad( i64, array_field( src, Capacity ) ), zero ),
				  borrow, copy );
				builder.SetInsertPoint( borrow );
				store_array( dest, array_storage( t, src ), size, zero, alignment );
				builder.CreateRetVoid( );
				builder.SetInsertPoint( copy );
			}
			auto *data = allocate_elements( t, size, alignment );
			auto *from = array_data( t, src );
			if( check::is_object( element ) ) {
				for_range( zero, size, false, [&]( llvm::Value *i ) {
					copy_object( element, element_at( t, data, i ), element_at( t, from, i ) );
				} );
			} else {
				builder.CreateMemCpy( data, llvm::MaybeAlign( ), from, llvm::MaybeAlign( ),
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
			builder.CreateCondBr( builder.CreateICmpSLE( count, capacity ), done, grow );
			builder.SetInsertPoint( grow );
			// Moving to larger storage is rare, so it has a function that is not
			// put into its callers.  They are then small enough to be put into
			// theirs, such as String.append.  It takes the array's fields and not
			// its address, which would keep them in memory
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto *grow_storage = llvm::Function::Create(
			  llvm::FunctionType::get( ptr, { ptr, i64, i64, i64, builder.getInt8Ty( ) }, false ), llvm::Function::InternalLinkage,
			  t->display_name( ) + ".$grow", module.get( ) );
			grow_storage->addFnAttr( llvm::Attribute::NoInline );
			grow_storage->addFnAttr( llvm::Attribute::Cold );
			auto *size = array_size( t, array );
			auto *doubled = builder.CreateShl( capacity, 1 );
			auto *larger_count =
			  builder.CreateSelect( builder.CreateICmpSGT( doubled, count ), doubled, count );
			auto *least = f->getArg( 2 );
			auto *new_capacity = builder.CreateSelect( builder.CreateICmpSGT( larger_count, least ),
			                                           larger_count, least, "new.capacity" );
			auto *alignment = builder.CreateBinaryIntrinsic( llvm::Intrinsic::umax, array_alignment( array ),
			                                                 default_array_alignment( t ) );
			auto *data = builder.CreateCall(
			  grow_storage, { array_storage( t, array ), size, capacity, new_capacity, alignment }, "data" );
			store_array( array, data, size, new_capacity, alignment );
			terminate( t, array );
			builder.CreateBr( done );
			builder.SetInsertPoint( done );
			builder.CreateRetVoid( );

			begin( grow_storage );
			auto *old_storage = grow_storage->getArg( 0 );
			auto const align = module->getDataLayout( ).getABITypeAlign( llvm_type( element ) ).value( );
			if( align <= 16U ) {
				// Storage of its own can often grow where it is, and moving elements
				// only copies their bytes, which realloc does when it cannot
				auto *own = llvm::BasicBlock::Create( ctx, "own", grow_storage );
				auto *borrowed = llvm::BasicBlock::Create( ctx, "borrowed", grow_storage );
				// malloc and free are quicker than realloc for the small blocks that C
				// libraries keep lists of
				constexpr std::uint64_t least_bytes = 1024;
				auto const element_bytes = module->getDataLayout( ).getTypeAllocSize( llvm_type( element ) ).getFixedValue( );
				auto const least_elements = least_bytes / ( element_bytes == 0 ? 1U : element_bytes );
				auto *large = builder.CreateICmpSGT( grow_storage->getArg( 2 ), builder.getInt64( least_elements ) );
				auto *ordinary = builder.CreateIsNull( grow_storage->getArg( 4 ) );
				builder.CreateCondBr( builder.CreateAnd( large, ordinary ), own, borrowed );
				builder.SetInsertPoint( own );
				auto *product = builder.CreateIntrinsic( llvm::Intrinsic::umul_with_overflow, { i64 },
				                                         { grow_storage->getArg( 3 ), element_size } );
				trap_if( builder.CreateExtractValue( product, 1 ), "alloc.size" );
				auto *bytes = builder.CreateExtractValue( product, 0, "bytes" );
				if( is_terminated( t ) ) {
					trap_if( builder.CreateICmpEQ( bytes, builder.getInt64( UINT64_MAX ) ), "alloc.size" );
					bytes = builder.CreateAdd( bytes, builder.getInt64( 1 ) );
				}
				auto realloc_fn = module->getOrInsertFunction( "realloc", llvm::FunctionType::get( ptr, { ptr, i64 }, false ) );
				auto *moved = builder.CreateCall( realloc_fn, { old_storage, bytes }, "moved" );
				trap_if( builder.CreateIsNull( moved ), "alloc.failed" );
				builder.CreateRet( moved );
				builder.SetInsertPoint( borrowed );
			}
			auto *larger = allocate_elements( t, grow_storage->getArg( 3 ), grow_storage->getArg( 4 ) );
			builder.CreateMemCpy( larger, llvm::MaybeAlign( ), old_storage, llvm::MaybeAlign( ),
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
			builder.CreateCondBr( builder.CreateICmpSLT( count, size ), shrink, grow );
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

	void generate_code_state::build_array( ast::ASTNodeExpressionIndex const &create,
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
			auto const natural = module->getDataLayout( ).getABITypeAlign( llvm_type( element ) ).value( );
			if( create.requested_alignment < natural ) {
				impl::do_error( std::format( "Array alignment {} is less than the element alignment {}",
				                             create.requested_alignment, natural ) );
			}
			auto *overaligned = builder.CreateICmpUGT( builder.getInt64( create.requested_alignment ),
			                                           malloc_alignment( ) );
			alignment = builder.CreateSelect( overaligned,
			                                 builder.getInt8( static_cast<std::uint8_t>( std::countr_zero( create.requested_alignment ) ) ),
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
		for_range( llvm::ConstantInt::get( i64, 0 ), count, false, [&]( llvm::Value *i ) {
			auto *p = element_at( t, data, i );
			if( value ) {
				builder.CreateStore( value, p );
			} else if( copy_from ) {
				copy_object( element, p, copy_from );
			} else if( call and call->constructor ) {
				// Member initializers run first, then the constructor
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
					if( auto *c = llvm::dyn_cast<llvm::Constant>( generate_as( *e, element ) ); c ) {
						values.push_back( c );
					}
				}
				if( values.size( ) == elements.size( ) ) {
					auto *array_t = llvm::cast<llvm::ArrayType>( llvm_type( t ) );
					auto *global =
					  new llvm::GlobalVariable( *module, array_t, true, llvm::GlobalValue::PrivateLinkage,
					                            llvm::ConstantArray::get( array_t, values ), "elements" );
					global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
					builder.CreateMemCpy( dest, llvm::MaybeAlign( ), global, llvm::MaybeAlign( ), object_size( t ) );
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
				if( auto *c = llvm::dyn_cast<llvm::Constant>( generate_as( *e, element ) ); c ) {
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
				  new llvm::GlobalVariable( *module, array_t, true, llvm::GlobalValue::PrivateLinkage,
				                            llvm::ConstantArray::get( array_t, values ), "elements" );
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

	std::pair<llvm::Value *, llvm::Value *>
	generate_code_state::slice_elements( ast::ASTNodeExpressionMethodCall const &m ) {
		auto const t = m.object->checked_type;
		auto *array = address_of( *m.object );
		auto *start = generate_as( *m.params[0], int64_type( ) );
		auto *given = m.params.size( ) > 1 ? generate_as( *m.params[1], int64_type( ) ) : nullptr;
		auto *size = array_size( t, array );
		trap_if( builder.CreateICmpUGT( start, size ), "slice.range", "slice from %lld out of range for size %lld",
		         { start, size } );
		auto *rest = builder.CreateSub( size, start );
		if( given ) {
			trap_if( builder.CreateICmpUGT( given, rest ), "slice.range",
			         "slice of %lld from %lld out of range for size %lld", { given, start, size } );
		}
		return { element_at( t, array_data( t, array ), start ), given ? given : rest };
	}

	llvm::Value *generate_code_state::array_method( ast::ASTNodeExpressionMethodCall const &m,
	                                                llvm::Value *dest ) {
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *zero = llvm::ConstantInt::get( i64, 0 );
		auto *one = llvm::ConstantInt::get( i64, 1 );
		auto const t = m.object->checked_type;
		auto const element = element_of( t );
		auto *element_type = llvm_type( element );
		auto *element_size = llvm::ConstantExpr::getSizeOf( element_type );
		// A slice finds its own
		auto *array = m.array_method == ast::ArrayMethod::Slice ? nullptr : address_of( *m.object );
		auto int_arg = [&]( std::size_t n ) {
			return generate_as( *m.params[n], int64_type( ) );
		};
		auto set_size = [&]( llvm::Value *size ) {
			set_array_size( t, array, size );
		};
		auto reserve = [&]( llvm::Value *count ) {
			builder.CreateCall( reserve_functions.at( t ), { array, count, zero } );
		};
		/// Reserve for elements that are added, which others are likely to follow
		auto make_room = [&]( llvm::Value *count ) {
			builder.CreateCall( reserve_functions.at( t ), { array, count, first_capacity( t ) } );
		};
		/// Copies count elements from src to uninitialized storage at dst
		auto copy_elements = [&]( llvm::Value *dst, llvm::Value *src, llvm::Value *count ) {
			if( check::is_object( element ) ) {
				for_range( zero, count, false, [&]( llvm::Value *i ) {
					copy_object( element, element_at( t, dst, i ), element_at( t, src, i ) );
				} );
			} else {
				builder.CreateMemCpy( dst, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ),
				                      builder.CreateMul( count, element_size ) );
			}
		};
		switch( m.array_method ) {
		case ast::ArrayMethod::Size: {
			if( check::is_fixed_array( t ) and not m.params.empty( ) ) {
				// The size of one dimension, from a table of them
				auto sizes = std::vector<llvm::Constant *>( );
				for( auto const e : t->extents ) {
					sizes.push_back( llvm::ConstantInt::get( i64, static_cast<std::uint64_t>( e ) ) );
				}
				auto *table_t = llvm::ArrayType::get( i64, sizes.size( ) );
				auto *table = new llvm::GlobalVariable( *module, table_t, true, llvm::GlobalValue::PrivateLinkage,
				                                        llvm::ConstantArray::get( table_t, sizes ), "sizes" );
				table->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
				auto *dimension = int_arg( 0 );
				auto *dimensions = llvm::ConstantInt::get( i64, sizes.size( ) );
				trap_if( builder.CreateICmpUGE( dimension, dimensions ), "size.dimension",
				         "dimension %lld out of range for %lld dimensions", { dimension, dimensions } );
				return builder.CreateLoad( i64, builder.CreateGEP( table_t, table, { zero, dimension } ) );
			}
			if( not m.params.empty( ) and t->rank > 1 ) {
				auto *dimension = int_arg( 0 );
				auto *dimensions = llvm::ConstantInt::get( i64, t->rank );
				trap_if( builder.CreateICmpUGE( dimension, dimensions ), "size.dimension",
				         "dimension %lld out of range for %lld dimensions", { dimension, dimensions } );
				return mark_non_negative( builder.CreateLoad( i64, extent_address( t, array, dimension ) ) );
			}
			if( not m.params.empty( ) ) {
				// A one dimensional array has only dimension 0
				auto *dimension = int_arg( 0 );
				trap_if( builder.CreateICmpNE( dimension, zero ), "size.dimension",
				         "dimension %lld out of range for 1 dimension", { dimension } );
			}
			return array_size( t, array );
		}
		case ast::ArrayMethod::IsEmpty:
			return builder.CreateICmpEQ( array_size( t, array ), zero );
		case ast::ArrayMethod::Rank:
			return check::is_fixed_array( t )
			         ? llvm::ConstantInt::get( i64, static_cast<std::uint64_t>( t->extents.size( ) ) )
			         : llvm::ConstantInt::get( i64, t->rank );
		case ast::ArrayMethod::Append: {
			// The value is made before the storage can move, so a.append( a[0] )
			// works
			auto *value = prepare_element( element, *m.params[0] );
			auto *size = array_size( t, array );
			make_room( builder.CreateAdd( size, one ) );
			place_element( element, value, element_at( t, array_data( t, array ), size ) );
			set_size( builder.CreateAdd( size, one ) );
			return nullptr;
		}
		case ast::ArrayMethod::AppendAll: {
			auto const *view = check::view_call( m.params[0].get( ) );
			auto *values = static_cast<llvm::Value *>( nullptr );
			if( view and root_of( *view->params[view->params.size( ) - 2] ) and
			    root_of( *view->params[view->params.size( ) - 2] ) == root_of( *m.object ) ) {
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
			copy_elements( element_at( t, data, size ), array_data( t, values ), count );
			set_size( builder.CreateAdd( size, count ) );
			return nullptr;
		}
		case ast::ArrayMethod::Insert: {
			auto *index = int_arg( 0 );
			auto *value = prepare_element( element, *m.params[1] );
			auto *size = array_size( t, array );
			trap_if( builder.CreateICmpUGT( index, size ), "insert.range", "insert at %lld out of range for size %lld",
			         { index, size } );
			make_room( builder.CreateAdd( size, one ) );
			auto *data = array_data( t, array );
			auto *at = element_at( t, data, index );
			builder.CreateMemMove( element_at( t, data, builder.CreateAdd( index, one ) ),
			                       llvm::MaybeAlign( ), at, llvm::MaybeAlign( ),
			                       builder.CreateMul( builder.CreateSub( size, index ),
			                                          element_size ) );
			place_element( element, value, at );
			set_size( builder.CreateAdd( size, one ) );
			return nullptr;
		}
		case ast::ArrayMethod::Remove: {
			auto *index = int_arg( 0 );
			auto *count = m.params.size( ) == 2 ? int_arg( 1 ) : one;
			auto *size = array_size( t, array );
			// Unsigned, so negative values are out of range too
			trap_if( builder.CreateICmpUGT( index, size ), "remove.range", "remove from %lld out of range for size %lld",
			         { index, size } );
			trap_if( builder.CreateICmpUGT( count, builder.CreateSub( size, index ) ),
			         "remove.range", "remove of %lld from %lld out of range for size %lld", { count, index, size } );
			own_elements( t, array );
			auto *data = array_data( t, array );
			auto *end = builder.CreateAdd( index, count );
			if( needs_destroy( element ) ) {
				for_range( index, end, true, [&]( llvm::Value *i ) {
					destroy_object( element, element_at( t, data, i ) );
				} );
			}
			builder.CreateMemMove( element_at( t, data, index ), llvm::MaybeAlign( ),
			                       element_at( t, data, end ), llvm::MaybeAlign( ),
			                       builder.CreateMul( builder.CreateSub( size, end ),
			                                          element_size ) );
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
				args.push_back( m.array_method == ast::ArrayMethod::Clear ? zero : int_arg( n ) );
			}
			builder.CreateCall( resize_functions.at( t ), args );
			auto *fn = builder.GetInsertBlock( )->getParent( );
			auto assume_eq = [&]( llvm::Value *actual, llvm::Value *expected ) {
				auto *ok = llvm::BasicBlock::Create( ctx, "resize.post.ok", fn );
				auto *impossible = llvm::BasicBlock::Create( ctx, "resize.post.unreachable", fn );
				builder.CreateCondBr( builder.CreateICmpEQ( actual, expected ), ok, impossible );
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
			for_range( zero, builder.CreateLShr( size, one ), false, [&]( llvm::Value *i ) {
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
			auto const slice_t = check::is_fixed_array( t ) ? prog->types.find( t->identifier, 1 ) : t;
			auto *data = allocate_elements( slice_t, count );
			copy_elements( data, from, count );
			store_array( dest, data, count, count, default_array_alignment( slice_t ) );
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
	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionIndex::generate_code( compile::generate_code_state &state ) const {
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
		if( auto const *view = check::view_call( target.get( ) ); view and not check::passed_by_pointer( checked_type ) ) {
			// Read where it is, so its memory need not be aligned
			auto *array = state.view_elements( *view, true );
			auto *index = state.generate_as( *indices[0], state.int64_type( ) );
			return state.builder.CreateAlignedLoad( state.llvm_type( checked_type ),
			                                        state.checked_element( target->checked_type, array, index ),
			                                        llvm::Align( 1 ) );
		}
		auto *address = state.address_of( *this );
		if( check::passed_by_pointer( checked_type ) ) {
			return address;
		}
		return state.builder.CreateLoad( state.llvm_type( checked_type ), address );
	}

	/// Type[count]( args )
	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionCall::generate_code( compile::generate_code_state &state ) const {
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

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionConstantObject::generate_code(
	  compile::generate_code_state &state ) const {
		return state.object_temporary( *this );
	}
} // namespace daw::basically::ast
