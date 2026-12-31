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

#include <optional>
#include <variant>

namespace daw::basically::ast {
	struct ASTNodeStatementFunctionUser;

	struct ASTNodeExpressionOperatorCall : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::OperatorCall;
		}

		std::string identifier;
		unsigned op_precedence;
		ASTNodeExpressionPtr left{ };
		ASTNodeExpressionPtr right;
		/// The OPERATOR definition this calls, set by the checking pass.  Null for
		/// an operator built into the compiler
		ASTNodeStatementFunctionUser const *target = nullptr;
		/// For NOT, AND, OR and XOR, the value when the checking pass can work it
		/// out from types alone, as in x IS Int32 AND y > 0 where x is not an
		/// Int32.  An operand that is not reached is not checked
		std::optional<bool> static_value{ };

		constexpr explicit ASTNodeExpressionOperatorCall(
		  daw::string_view op_identifier, unsigned preced,
		  ASTNodeExpressionPtr rhs )
		  : ASTNodeExpression( NodeKind::OperatorCall )
		  , identifier( op_identifier )
		  , op_precedence( preced )
		  , right( std::move( rhs ) ) {
			daw_fail_if( identifier.size( ) == 1 and identifier[0] <= ' ', "WTF" );
		}

		constexpr explicit ASTNodeExpressionOperatorCall(
		  daw::string_view op_identifier, unsigned preced, ASTNodeExpressionPtr lhs,
		  ASTNodeExpressionPtr rhs )
		  : ASTNodeExpression( NodeKind::OperatorCall )
		  , identifier( op_identifier )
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
				  identifier,
				  op_precedence,
				  ast::to_json( left ),
				  ast::to_json( right ) );
			}
			return std::format(
			  R"({{"type":"unary expression","identifier":"{}","precedence":{},"right":{}}})",
			  identifier,
			  op_precedence,
			  ast::to_json( right ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			if( left ) {
				return left->is_constant( ) and right->is_constant( );
			}
			return right->is_constant( );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			if( left ) {
				return daw::make_unique<ASTNodeExpressionOperatorCall>(
				  identifier, op_precedence, clone_node( left ), clone_node( right ) );
			}
			return daw::make_unique<ASTNodeExpressionOperatorCall>(
			  identifier, op_precedence, clone_node( right ) );
		}
	};
	using ASTNodeExpressionOperatorCallPtr =
	  daw::unique_ptr<ASTNodeExpressionOperatorCall>;
} // namespace daw::basically::ast
