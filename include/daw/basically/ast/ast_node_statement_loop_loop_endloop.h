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
	struct ASTNodeStatementLoopLoopEndLoop : ASTNodeStatementLoop {
		ASTNodeBlockPtr loop_body{ };

		explicit constexpr ASTNodeStatementLoopLoopEndLoop(
		  ASTNodeBlockPtr body ) noexcept
		  : loop_body( std::move( body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Loop LoopEndLoop","body":{}}})",
			                    ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementLoopLoopEndLoopPtr =
	  daw::unique_ptr<ASTNodeStatementLoopLoopEndLoop>;
} // namespace daw::basically::ast
