// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_access.h"
#include "ast_node_expression.h"
#include "ast_node_expression_typeid.h"
#include "ast_node_identifier.h"

#include <daw/daw_formatters.h>
#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <format>

namespace daw::basically::ast {
	/// VAR ident = expression, or VAR ident AS Type
	struct ASTNodeStatementLet : ASTNode {
		ASTNodeIdentifierPtr identifier;
		ASTNodeExpressionPtr rhs{ };
		ASTNodeExpressionTypeNamePtr type{ };
		Access access = Access::Default;

		explicit constexpr ASTNodeStatementLet(
		  ASTNodeIdentifierPtr ident, ASTNodeExpressionPtr rhs_expression )
		  : identifier( std::move( ident ) )
		  , rhs( std::move( rhs_expression ) ) {}

		explicit constexpr ASTNodeStatementLet( ASTNodeIdentifierPtr ident,
		                                        ASTNodeExpressionTypeNamePtr t )
		  : identifier( std::move( ident ) )
		  , type( std::move( t ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"var statement","identifier":{},"access":"{}","as":{},"rhs":{}}})",
			  ast::to_json( identifier ), to_string( access ), ast::to_json( type ),
			  ast::to_json( rhs ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLetPtr = daw::unique_ptr<ASTNodeStatementLet>;
} // namespace daw::basically::ast
