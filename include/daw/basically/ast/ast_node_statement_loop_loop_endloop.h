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
	/// LOOP ... ENDLOOP, which the other loops are translated into.
	/// step_body runs at the end of every iteration and is where CONTINUE goes,
	/// so CONTINUE cannot skip it.  BREAK skips it.  It is empty except for FOR
	struct ASTNodeStatementLoopLoopEndLoop : ASTNodeStatementLoop {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementLoopLoopEndLoop;
		}

		ASTNodeBlockPtr loop_body{ };
		ASTNodeBlockPtr step_body = daw::make_unique<ASTNodeBlock>( );

		explicit constexpr ASTNodeStatementLoopLoopEndLoop( ASTNodeBlockPtr body )
		  : ASTNodeStatementLoop( NodeKind::StatementLoopLoopEndLoop )
		  , loop_body( std::move( body ) ) {}

		explicit constexpr ASTNodeStatementLoopLoopEndLoop( ASTNodeBlockPtr body,
		                                                    ASTNodeBlockPtr step )
		  : ASTNodeStatementLoop( NodeKind::StatementLoopLoopEndLoop )
		  , loop_body( std::move( body ) )
		  , step_body( std::move( step ) ) {
			daw_fail_if( not step_body, "Loop step block cannot be null" );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Loop LoopEndLoop","body":{},"step":{}}})",
			  ast::to_json( loop_body->body ),
			  ast::to_json( step_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// In src/daw/basically/ast/pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;
	};
	using ASTNodeStatementLoopLoopEndLoopPtr =
	  daw::unique_ptr<ASTNodeStatementLoopLoopEndLoop>;
} // namespace daw::basically::ast
