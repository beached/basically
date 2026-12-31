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

#include <format>
#include <string>
#include <utility>

namespace daw::basically::ast {
	/// ...expression as an argument: an argument for each of a pack's, which the
	/// pack's name stands for in that copy of the expression.  Copying the
	/// function for a call replaces it with them, see pack_expansion.h, so the
	/// checking pass only sees one that is not in a function with a pack
	struct ASTNodeExpressionPackExpand : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::PackExpand;
		}

		ASTNodeExpressionPtr expression;

		explicit constexpr ASTNodeExpressionPackExpand( ASTNodeExpressionPtr expr )
		  : ASTNodeExpression( NodeKind::PackExpand )
		  , expression( std::move( expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"pack expand","expression":{}}})",
			                    expression->to_json( ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionPackExpand>(
			  clone_node( expression ) );
		}
	};
} // namespace daw::basically::ast
