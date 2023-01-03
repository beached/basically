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
	struct ASTNodeStatementLoopFor : ASTNodeStatementLoop {
		ASTNodeBlockPtr loop_body{ };
		ASTNodeExpressionPtr variable_init{ };
		ASTNodeExpressionPtr step_change{ };
		ASTNodeExpressionPtr variable_end{ };

		explicit ASTNodeStatementLoopFor( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Loop For","variable init":{},"step change":{},"variable end":{},"body":{}}})",
			  ast::to_json( variable_init ), ast::to_json( step_change ),
			  ast::to_json( variable_end ), ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopForPtr = daw::unique_ptr<ASTNodeStatementLoopFor>;
} // namespace daw::basically::ast
