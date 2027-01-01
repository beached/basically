// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_typeid.h"

namespace daw::basically::ast {
	struct ASTNodeStatementTypeOf : ASTNodeExpressionTypeId {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::TypeOf;
		}

		ASTNodeExpressionPtr expression;

		explicit constexpr ASTNodeStatementTypeOf(
		  ASTNodeExpressionPtr expr ) noexcept
		  : ASTNodeExpressionTypeId( NodeKind::TypeOf )
		  , expression( std::move( expr ) ) {}

		[[nodiscard]] /*constexpr*/ daw::string_view
		type_identifier( ) const noexcept override {
			not_implemented( );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"typeof","expression":{}}})",
			                    ast::to_json( expression ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementTypeOf>(
			  clone_node( expression ) );
		}
	};
	using ASTNodeStatementTypeOfPtr = daw::unique_ptr<ASTNodeStatementTypeOf>;
} // namespace daw::basically::ast
