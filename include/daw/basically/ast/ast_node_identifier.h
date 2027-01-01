// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeIdentifier : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Identifier;
		}

		std::string identifier_name;
		/// What the name refers to, set by the checking pass: a VAR, a function
		/// parameter or a CONST
		ASTNode const *declaration = nullptr;

		explicit constexpr ASTNodeIdentifier( daw::string_view name ) noexcept
		  : ASTNodeExpression( NodeKind::Identifier )
		  , identifier_name( name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"Identifier","name":"{}"}})",
			                    identifier_name );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::Yes;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// In src/daw/basically/ast/pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;
	};
	using ASTNodeIdentifierPtr = daw::unique_ptr<ASTNodeIdentifier>;
} // namespace daw::basically::ast
