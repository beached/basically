// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt1::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 1, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt1::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 1, static_cast<std::uint8_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt8::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 8, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt8::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 8, static_cast<std::uint8_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt16::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 16, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt16::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 16, static_cast<std::uint16_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt32::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 32, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt32::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 32, static_cast<std::uint32_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt64::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 64, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt64::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get(
		  state.ctx, llvm::APInt( 64, static_cast<std::uint64_t>( value ), true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt128::generate_code(
	  compile::generate_code_state &state ) const {
		auto val = llvm::ArrayRef<std::uint64_t>(
		  reinterpret_cast<std::uint64_t *>( value ), 2 );
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 128, val ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt128::generate_code(
	  compile::generate_code_state &state ) const {
		auto val = llvm::ArrayRef<std::uint64_t>(
		  reinterpret_cast<std::uint64_t *>( value ), 2 );
		if( is_constant( ) == IsConstant::No ) {
			not_implemented( );
		}
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 128, val ) );
	}
} // namespace daw::basically::ast
