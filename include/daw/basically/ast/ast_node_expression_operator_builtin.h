// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"
#include "daw/basically/parser/operator_type.h"

#include <daw/daw_formatters.h>
#include <daw/daw_is_constant_evaluated.h>

#include <format>

namespace daw::basically::ast {
	struct ASTNodeExpressionOperatorBuiltin : ASTNodeExpression {
		daw::string_view identifier;
		parser::operator_type operator_type;
		unsigned operator_precedence;
		ASTNodeExpressionPtr left;
		ASTNodeExpressionPtr right;

		explicit constexpr ASTNodeExpressionOperatorBuiltin(
		  daw::string_view op_identifier, parser::operator_type op_type,
		  unsigned op_precedence, ASTNodeExpressionPtr lhs,
		  ASTNodeExpressionPtr rhs ) noexcept
		  : identifier( op_identifier )
		  , operator_type( op_type )
		  , operator_precedence( op_precedence )
		  , left( std::move( lhs ) )
		  , right( std::move( rhs ) ) {}

		[[nodiscard]] constexpr unsigned precedence( ) const noexcept override {
			return operator_precedence;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( left ) {
				return std::format(
				  R"({{"type":"binary expression","identifier":"{}","precedence":{},"left":{},"right":{}}})",
				  identifier,
				  precedence( ),
				  ast::to_json( left ),
				  ast::to_json( right ) );
			}
			return std::format(
			  R"({{"type":"unary expression","identifier":"{}","precedence":{},"right":{}}})",
			  identifier,
			  precedence( ),
			  ast::to_json( right ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			if( left ) {
				return left->is_constant( ) and right->is_constant( );
			}
			return right->is_constant( );
		}
	};
	using ASTNodeExpressionOperatorBuiltinPtr =
	  daw::unique_ptr<ASTNodeExpressionOperatorBuiltin>;
} // namespace daw::basically::ast
