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

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	/// ...name as an argument: passes a pack's arguments on.  Copying the
	/// function for a call replaces it with them, see pack_expansion.h, so the
	/// checking pass only sees one that is not in a function with that pack
	struct ASTNodeExpressionPackForward : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::PackForward;
		}

		std::string pack;

		explicit constexpr ASTNodeExpressionPackForward( daw::string_view name )
		  : ASTNodeExpression( NodeKind::PackForward )
		  , pack( name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"pack forward","pack":"{}"}})", pack );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionPackForward>( pack );
		}
	};
} // namespace daw::basically::ast
