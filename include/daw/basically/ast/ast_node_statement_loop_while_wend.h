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
	struct ASTNodeStatementLoopWhileWend : ASTNodeStatementLoop {
		ASTNodeExpressionPtr continue_condition{ };
		ASTNodeBlockPtr loop_body{ };

		explicit constexpr ASTNodeStatementLoopWhileWend(
		  ASTNodeExpressionPtr loop_condition, ASTNodeBlockPtr body ) noexcept
		  : continue_condition( std::move( loop_condition ) )
		  , loop_body( std::move( body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Loop WhileWend","continue condition":{},"body":{}}})",
			  ast::to_json( continue_condition ), ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopWhileWendPtr =
	  daw::unique_ptr<ASTNodeStatementLoopWhileWend>;
} // namespace daw::basically::ast
