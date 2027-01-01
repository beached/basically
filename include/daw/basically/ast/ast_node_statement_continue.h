// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"

#include <daw/daw_unique_ptr.h>

#include <string>

namespace daw::basically::ast {
	/// CONTINUE starts the next iteration of the innermost loop
	struct ASTNodeStatementContinue : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementContinue;
		}

		explicit ASTNodeStatementContinue( )
		  : ASTNode( NodeKind::StatementContinue ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return R"json({"type":"continue"})json";
		}

		/// In src/daw/basically/ast/pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementContinuePtr = daw::unique_ptr<ASTNodeStatementContinue>;
} // namespace daw::basically::ast
