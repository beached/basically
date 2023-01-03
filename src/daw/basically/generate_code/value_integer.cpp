// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_value_integer.h"
#include "daw/basically/compile/compiler_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt1::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 1, value, false ) );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeValueInt1::generate_code( compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 1, static_cast<std::uint8_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt8::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 8, value, false ) );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeValueInt8::generate_code( compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 8, static_cast<std::uint8_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt16::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 16, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueInt16::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 16, static_cast<std::uint16_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt32::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 32, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueInt32::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 32, static_cast<std::uint32_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt64::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 64, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueInt64::generate_code(
	  compile::compiler_state &state ) const {
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 64, static_cast<std::uint64_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueUInt128::generate_code(
	  compile::compiler_state &state ) const {
		auto val = llvm::ArrayRef( reinterpret_cast<std::uint64_t *>( value ), 2 );
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 128, val ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeValueInt128::generate_code(
	  compile::compiler_state &state ) const {
		auto val = llvm::ArrayRef( reinterpret_cast<std::uint64_t *>( value ), 2 );
		if( is_constant == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 128, val ) );
	}
} // namespace daw::basically::ast
