// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_literal_integer.h"
#include "daw/basically/compile/compiler_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt1::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 1, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt1::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 1, value, true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt8::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 8, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt8::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 8, value, true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt16::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 16, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt16::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 16, value, true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt32::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 32, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt32::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 32, value, true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt64::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 64, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt64::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 64, value, true ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralUInt128::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx,
		                               llvm::APInt( 128, value, false ) );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeLiteralInt128::generate_code(
	  compile::compiler_state &state ) const {
		return llvm::ConstantInt::get( state.ctx, llvm::APInt( 128, value, true ) );
	}
} // namespace daw::basically::ast
