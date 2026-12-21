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
		explicit ASTNodeStatementContinue( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return R"json({"type":"continue"})json";
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementContinue>( );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementContinuePtr = daw::unique_ptr<ASTNodeStatementContinue>;
} // namespace daw::basically::ast
