// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/Constants.h>

#include <algorithm>
#include <cstdint>
#include <string>

// Values as their bits, for the types that check_state::not_plain allows
namespace daw::basically::compile {
	void generate_code_state::require_scalar_value( llvm::Value *v ) {
		auto *type = v->getType( );
		auto *too_big =
		  builder.CreateICmpUGT( v, llvm::ConstantInt::get( type, 0x10FFFFU ) );
		auto *surrogate = builder.CreateICmpULT(
		  builder.CreateSub( v, llvm::ConstantInt::get( type, 0xD800U ) ),
		  llvm::ConstantInt::get( type, 0x800U ) );
		trap_if( builder.CreateOr( too_big, surrogate ), "as.codepoint" );
	}

	std::uint64_t generate_code_state::alloc_size( check::TypePtr t ) {
		return module->getDataLayout( )
		  .getTypeAllocSize( llvm_type( t ) )
		  .getFixedValue( );
	}

	std::uint64_t generate_code_state::plain_size( check::TypePtr t ) {
		if( check::is_fixed_array( t ) ) {
			return plain_size( element_of( t ) ) *
			       static_cast<std::uint64_t>( check::fixed_count( t ) );
		}
		if( not check::is_class( t ) ) {
			return alloc_size( t );
		}
		std::uint64_t result = 0;
		for( auto const *m : class_info( t ).members ) {
			result += plain_size( m->checked_type );
		}
		return result;
	}

	void generate_code_state::plain_to_bytes( check::TypePtr t,
	                                          llvm::Value *value,
	                                          llvm::Value *bytes ) {
		auto const size = alloc_size( t );
		if( plain_size( t ) == size ) {
			builder.CreateMemCpy(
			  bytes, llvm::Align( 1 ), value, llvm::Align( 1 ), size );
			return;
		}
		// The padding of a value is whatever was there, which could be anything
		builder.CreateMemSet( bytes, builder.getInt8( 0 ), size, llvm::Align( 1 ) );
		if( check::is_fixed_array( t ) ) {
			auto const element = element_of( t );
			for_range( builder.getInt64( 0 ),
			           builder.getInt64(
			             static_cast<std::uint64_t>( check::fixed_count( t ) ) ),
			           false,
			           [&]( llvm::Value *i ) {
				           plain_to_bytes( element,
				                           element_at( t, value, i ),
				                           element_at( t, bytes, i ) );
			           } );
			return;
		}
		for( auto const *m : class_info( t ).members ) {
			plain_to_bytes( m->checked_type,
			                member_address( value, m ),
			                member_address( bytes, m ) );
		}
	}

	bool generate_code_state::has_invalid_bits( check::TypePtr t ) const {
		if( check::is_fixed_array( t ) ) {
			return has_invalid_bits( element_of( t ) );
		}
		if( check::is_class( t ) ) {
			auto const &members = class_info( t ).members;
			return std::any_of(
			  members.begin( ), members.end( ), [&]( auto const *m ) {
				  return has_invalid_bits( m->checked_type );
			  } );
		}
		auto const kind = check::get_type_info( t ).kind;
		return kind == check::TypeKind::Boolean or kind == check::TypeKind::Enum or
		       kind == check::TypeKind::CodePoint;
	}

	void generate_code_state::require_valid_bits( check::TypePtr t,
	                                              llvm::Value *bytes ) {
		if( not has_invalid_bits( t ) ) {
			return;
		}
		if( check::is_fixed_array( t ) ) {
			auto const element = element_of( t );
			for_range( builder.getInt64( 0 ),
			           builder.getInt64(
			             static_cast<std::uint64_t>( check::fixed_count( t ) ) ),
			           false,
			           [&]( llvm::Value *i ) {
				           require_valid_bits( element, element_at( t, bytes, i ) );
			           } );
			return;
		}
		if( check::is_class( t ) ) {
			for( auto const *m : class_info( t ).members ) {
				require_valid_bits( m->checked_type, member_address( bytes, m ) );
			}
			return;
		}
		auto const kind = check::get_type_info( t ).kind;
		if( kind == check::TypeKind::Boolean ) {
			auto *byte = builder.CreateAlignedLoad(
			  builder.getInt8Ty( ), bytes, llvm::Align( 1 ) );
			trap_if( builder.CreateICmpUGT( byte, builder.getInt8( 1 ) ),
			         "bits.boolean",
			         "bits are not a Boolean, which is 0 or 1" );
			return;
		}
		auto *number =
		  builder.CreateAlignedLoad( llvm_type( t ), bytes, llvm::Align( 1 ) );
		if( kind == check::TypeKind::Enum ) {
			require_enum_value( t, number );
		} else {
			require_scalar_value( number );
		}
	}

	void generate_code_state::generate_plain(
	  ast::ASTNodeStatementFunctionUser const &f, llvm::Function &func ) {
		auto const result = f.checked_result_type;
		auto *value = storage.at( f.params[0].get( ) );
		auto range = [&]( check::TypePtr array_type,
		                  llvm::Value *array,
		                  llvm::Value *start,
		                  std::uint64_t bytes ) {
			auto *count = builder.getInt64( bytes );
			auto *size = array_size( array_type, array );
			// Caller checked the range; assume it holds here.
			auto *outside = builder.CreateOr(
			  builder.CreateICmpUGT( start, size ),
			  builder.CreateICmpULT( builder.CreateSub( size, start ), count ) );
			auto *fn = builder.GetInsertBlock( )->getParent( );
			auto *ok = llvm::BasicBlock::Create( ctx, "bytes.range.ok", fn );
			auto *impossible =
			  llvm::BasicBlock::Create( ctx, "bytes.range.unreachable", fn );
			builder.CreateCondBr( outside, impossible, ok );
			builder.SetInsertPoint( impossible );
			builder.CreateUnreachable( );
			builder.SetInsertPoint( ok );
		};
		if( not result ) {
			// write_as
			auto const t = f.params[0]->checked_type;
			auto const &into = *f.params[1];
			auto *array = storage.at( &into );
			auto *start = builder.CreateLoad( builder.getInt64Ty( ),
			                                  storage.at( f.params[2].get( ) ) );
			range( into.checked_type, array, start, alloc_size( t ) );
			own_elements( into.checked_type, array );
			plain_to_bytes( t,
			                value,
			                element_at( into.checked_type,
			                            array_data( into.checked_type, array ),
			                            start ) );
			builder.CreateRetVoid( );
			return;
		}
		auto const size = alloc_size( result );
		llvm::Value *bytes = nullptr;
		if( f.intrinsic == "read_as" ) {
			auto const t = f.params[0]->checked_type;
			auto *start = builder.CreateLoad( builder.getInt64Ty( ),
			                                  storage.at( f.params[1].get( ) ) );
			range( t, value, start, size );
			bytes = element_at( t, array_data( t, value ), start );
		} else {
			bytes = create_local( llvm::ArrayType::get( builder.getInt8Ty( ), size ),
			                      "bits" );
			plain_to_bytes( f.params[0]->checked_type, value, bytes );
		}
		require_valid_bits( result, bytes );
		if( check::is_object( result ) ) {
			builder.CreateMemCpy(
			  func.getArg( 0 ), llvm::Align( 1 ), bytes, llvm::Align( 1 ), size );
			builder.CreateRetVoid( );
			return;
		}
		builder.CreateRet( builder.CreateAlignedLoad(
		  llvm_type( result ), bytes, llvm::Align( 1 ) ) );
	}
} // namespace daw::basically::compile
