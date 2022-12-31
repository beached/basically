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
#include "ast_node_loop.h"

#include <exception>

namespace daw::basically::ast {
	struct ASTNodeLoopForEach : ASTNodeLoop {
		ASTNodeBlockPtr loop_body{ };
		ASTNodeExpressionPtr variable_init{ };
		ASTNodeExpressionPtr variable_source{ };

		explicit ASTNodeLoopForEach( ) = default;

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};

	using ASTNodeLoopForEachPtr = daw::unique_ptr<ASTNodeLoopForEach>;
} // namespace daw::basically::ast
