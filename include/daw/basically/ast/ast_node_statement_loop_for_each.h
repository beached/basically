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

#include <exception>

namespace daw::basically::ast {
	struct ASTNodeStatementLoopForEach : ASTNodeStatementLoop {
		ASTNodeBlockPtr loop_body{ };
		ASTNodeExpressionPtr variable_init{ };
		ASTNodeExpressionPtr variable_source{ };

		explicit ASTNodeStatementLoopForEach( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Loop ForEach","variable init":{},"variable source":{},"body":{}}})",
			  ast::to_json( variable_init ), ast::to_json( variable_source ),
			  ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopForEachPtr = daw::unique_ptr<ASTNodeStatementLoopForEach>;
} // namespace daw::basically::ast
