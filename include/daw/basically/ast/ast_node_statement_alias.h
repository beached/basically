// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_access.h"
#include "ast_node.h"
#include "ast_node_expression.h"
#include "ast_node_expression_typeid.h"
#include "ast_node_statement_typeof.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeStatementAlias : ASTNode {
		ASTNodeExpressionTypeNamePtr identifier;
		ASTNodeExpressionTypeIdPtr aliased_to;
		/// For one in a class
		Access access = Access::Default;

		explicit constexpr ASTNodeStatementAlias( ASTNodeExpressionTypeNamePtr lhs,
		                                          ASTNodeExpressionTypeIdPtr rhs )
		  : identifier( std::move( lhs ) )
		  , aliased_to( std::move( rhs ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"alias","identifier":{},"aliased_to":{}}})",
			  ast::to_json( identifier ), ast::to_json( aliased_to ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementAlias>( clone_node( identifier ),
			                                                clone_node( aliased_to ) );
		}
	};
	using ASTNodeStatementAliasPtr = daw::unique_ptr<ASTNodeStatementAlias>;
} // namespace daw::basically::ast
