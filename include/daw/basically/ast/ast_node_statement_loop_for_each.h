// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_block.h"
#include "ast_node_expression.h"
#include "ast_node_statement_loop.h"

#include <daw/daw_string_view.h>

#include <exception>
#include <string>

namespace daw::basically::ast {
	/// FOREACH element IN group ... NEXT
	struct ASTNodeStatementLoopForEach : ASTNodeStatementLoop {
		std::string element;
		ASTNodeExpressionPtr group;
		ASTNodeBlockPtr loop_body;

		explicit constexpr ASTNodeStatementLoopForEach(
		  daw::string_view element_name, ASTNodeExpressionPtr group_expr,
		  ASTNodeBlockPtr body )
		  : element( element_name )
		  , group( std::move( group_expr ) )
		  , loop_body( std::move( body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Loop ForEach","element":"{}","group":{},"body":{}}})",
			  element, ast::to_json( group ), ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopForEachPtr = daw::unique_ptr<ASTNodeStatementLoopForEach>;
} // namespace daw::basically::ast
