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

		constexpr explicit ASTNodeExpressionOperatorCall( daw::string_view op_identifier,
		                                        unsigned preced,
		  ASTNodeExpressionPtr rhs )
		  : identifier( op_identifier )
		  , op_precedence( preced )
		  , right( std::move( rhs ) ) {
			daw_fail_if( identifier.size( ) == 1 and identifier[0] <= ' ', "WTF" );
		}

		constexpr explicit ASTNodeExpressionOperatorCall( daw::string_view op_identifier,
		                                        unsigned preced, ASTNodeExpressionPtr lhs,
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
				return fmt::format(
				  R"({{"type":"binary expression","identifier":"{}","precedence":{},"left":{},"right":{}}})",
				  static_cast<std::string_view>( identifier ), op_precedence,
				  left->to_json( ), right->to_json( ) );
			}
			return fmt::format(
			  R"({{"type":"unary expression","identifier":"{}","precedence":{},"right":{}}})",
			  static_cast<std::string_view>( identifier ), op_precedence,
			  right->to_json( ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeExpressionOperatorCallPtr = daw::unique_ptr<ASTNodeExpressionOperatorCall>;
} // namespace daw::basically::ast
