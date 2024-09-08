// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_unique_ptr.h>

#include <variant>

namespace daw::basically::ast {
	struct ASTNodeExpressionOperatorCall : ASTNodeExpression {
		std::string identifier;
		unsigned op_precedence;
		ASTNodeExpressionPtr left{ };
		ASTNodeExpressionPtr right;

		constexpr explicit ASTNodeExpressionOperatorCall(
		  daw::string_view op_identifier, unsigned preced,
		  ASTNodeExpressionPtr rhs )
		  : identifier( op_identifier )
		  , op_precedence( preced )
		  , right( std::move( rhs ) ) {
			daw_fail_if( identifier.size( ) == 1 and identifier[0] <= ' ', "WTF" );
		}

		constexpr explicit ASTNodeExpressionOperatorCall(
		  daw::string_view op_identifier, unsigned preced, ASTNodeExpressionPtr lhs,
		  ASTNodeExpressionPtr rhs )
		  : identifier( op_identifier )
		  , op_precedence( preced )
		  , left( std::move( lhs ) )
		  , right( std::move( rhs ) ) {
			daw_fail_if( identifier.size( ) == 1 and identifier[0] <= ' ', "WTF" );
		}

		[[nodiscard]] constexpr unsigned precedence( ) const noexcept override {
			return op_precedence;
		}

		[[nodiscard]] constexpr ASTNodeExpressionType
		expression_type( ) const noexcept override {
			return ASTNodeExpressionType::Operator;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( left ) {
				return std::format(
				  R"({{"type":"binary expression","identifier":"{}","precedence":{},"left":{},"right":{}}})",
				  identifier, op_precedence, ast::to_json( left ),
				  ast::to_json( right ) );
			}
			return std::format(
			  R"({{"type":"unary expression","identifier":"{}","precedence":{},"right":{}}})",
			  identifier, op_precedence, ast::to_json( right ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			if( left ) {
				return left->is_constant( ) and right->is_constant( );
			}
			return right->is_constant( );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeExpressionOperatorCallPtr =
	  daw::unique_ptr<ASTNodeExpressionOperatorCall>;
} // namespace daw::basically::ast
