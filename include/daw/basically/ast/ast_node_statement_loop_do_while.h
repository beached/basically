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
	struct ASTNodeStatementLoopDoWhile : ASTNodeStatementLoop {
		ASTNodeBlockPtr loop_body{ };
		ASTNodeExpressionPtr exit_condition{ };

		explicit ASTNodeStatementLoopDoWhile( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Loop DoWhile","exit condition":{},"body":{}}})",
			  ast::to_json( exit_condition ), ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopDoWhilePtr = daw::unique_ptr<ASTNodeStatementLoopDoWhile>;
} // namespace daw::basically::ast
