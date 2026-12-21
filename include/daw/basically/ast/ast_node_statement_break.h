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
	struct ASTNodeStatementBreak : ASTNode {
		explicit ASTNodeStatementBreak( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return R"json({"type":"break"})json";
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementBreak>( );
		}
	};
	using ASTNodeStatementBreakPtr = daw::unique_ptr<ASTNodeStatementBreak>;
} // namespace daw::basically::ast
