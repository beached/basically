// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_block.h"
#include "ast_node_expression.h"

#include <daw/daw_unique_ptr.h>

#include <utility>

namespace daw::basically::ast {
	/// WHEN condition THEN ... {ELSEWHEN condition THEN ...} {ELSE ...} ENDWHEN
	/// in a function.  The checking pass puts the statements of the branch taken
	/// in its place, in the block around it, so it makes no scope and nothing
	/// after checking sees it.  ELSEWHEN is a WHEN alone in false_block
	struct ASTNodeStatementWhen : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementWhen;
		}

		ASTNodeExpressionPtr condition;
		ASTNodeBlockPtr true_block;
		ASTNodeBlockPtr false_block{ };

		explicit constexpr ASTNodeStatementWhen(
		  ASTNodeExpressionPtr when_cond, ASTNodeBlockPtr when_true,
		  ASTNodeBlockPtr when_false ) noexcept
		  : ASTNode( NodeKind::StatementWhen )
		  , condition( std::move( when_cond ) )
		  , true_block( std::move( when_true ) )
		  , false_block( std::move( when_false ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( false_block ) {
				return std::format(
				  R"({{"type":"when statement","condition":{},"if_true":{},"else":{}}})",
				  ast::to_json( condition ),
				  ast::to_json( true_block ),
				  ast::to_json( false_block ) );
			}
			return std::format(
			  R"({{"type":"when statement","condition":{},"if_true":{}}})",
			  ast::to_json( condition ),
			  ast::to_json( true_block ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// Defined with the other copies that a FOREACH makes, in
		/// pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;
	};
} // namespace daw::basically::ast
