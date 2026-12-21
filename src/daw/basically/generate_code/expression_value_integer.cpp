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
	namespace {
		/// An integer literal has the type its context gave it, which the checking
		/// pass recorded
		[[nodiscard]] llvm::Value *
		integer_constant( compile::generate_code_state &state,
		                  ASTNodeExpressionValueInteger const &literal ) {
			auto const raw = literal.raw_value( );
			std::uint64_t const words[] = { static_cast<std::uint64_t>( raw ),
			                                static_cast<std::uint64_t>( raw >> 64U ) };
			auto *type = state.llvm_type( literal.checked_type );
			return llvm::ConstantInt::get(
			  type, llvm::APInt( 128, words ).trunc( type->getIntegerBitWidth( ) ) );
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt1::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt1::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt8::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt8::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt16::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt16::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt32::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt32::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt64::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt64::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueUInt128::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueInt128::generate_code(
	  compile::generate_code_state &state ) const {
		return integer_constant( state, *this );
	}
} // namespace daw::basically::ast
