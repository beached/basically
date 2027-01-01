// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_expression.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeStatementReturn : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementReturn;
		}

		ASTNodeExpressionPtr expression;
		/// Set by the checking pass for RETURN Call( ) when the call gives no
		/// value, in a function that gives none: the call runs, then the
		/// function returns
		bool gives_nothing = false;
		/// Set by the parser for TAIL_RETURN Call( ), which emits an LLVM
		/// musttail call
		bool is_tail_return = false;

		explicit constexpr ASTNodeStatementReturn(
		  ASTNodeExpressionPtr return_result, bool tail_return = false )
		  : ASTNode( NodeKind::StatementReturn )
		  , expression( std::move( return_result ) )
		  , is_tail_return( tail_return ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"{}","expression":{}}})",
			                    is_tail_return ? "tail_return" : "return",
			                    ast::to_json( expression ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementReturn>(
			  clone_node( expression ), is_tail_return );
			result->line = line;
			result->file = file;
			return result;
		}
	};
	using ASTNodeStatementReturnPtr = daw::unique_ptr<ASTNodeStatementReturn>;
} // namespace daw::basically::ast
