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
#include "ast_node_expression_operator_builtin_assignment.h"
#include "ast_node_statement_loop.h"

#include <exception>

namespace daw::basically::ast {
	struct ASTNodeStatementLoopFor : ASTNodeStatementLoop {
		ASTNodeExpressionOperatorBuiltinAssignmentPtr counter_var;
		ASTNodeExpressionPtr counter_end;
		ASTNodeExpressionPtr counter_step;
		ASTNodeBlockPtr loop_body;

		explicit constexpr ASTNodeStatementLoopFor(
		  ASTNodeExpressionOperatorBuiltinAssignmentPtr counter_var_init,
		  ASTNodeExpressionPtr counter_var_end,
		  ASTNodeExpressionPtr counter_step_expr, ASTNodeBlockPtr body )
		  : counter_var( std::move( counter_var_init ) )
		  , counter_end( std::move( counter_var_end ) )
		  , counter_step( std::move( counter_step_expr ) )
		  , loop_body( std::move( body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Loop For","variable init":{},"variable end":{},"step change":{},"body":{}}})",
			  ast::to_json( counter_var ), ast::to_json( counter_end ),
			  ast::to_json( counter_step ), ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLoopForPtr = daw::unique_ptr<ASTNodeStatementLoopFor>;
} // namespace daw::basically::ast
