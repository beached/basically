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
		ASTNodeExpressionPtr result;

		explicit ASTNodeStatementReturn( ASTNodeExpressionPtr return_result )
		  : result( std::move( return_result ) ) {}

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};
	using ASTNodeStatementReturnPtr = daw::unique_ptr<ASTNodeStatementReturn>;
} // namespace daw::basically::ast
