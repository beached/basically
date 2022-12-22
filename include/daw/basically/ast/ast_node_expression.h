// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_error.h"
#include "ast_node_literal.h"

#include <daw/daw_unique_ptr.h>

#include <variant>

namespace daw::basically::ast {
	struct ASTNodeExpression : ASTNode {
		explicit ASTNodeExpression( ) = default;
	};
	using ASTNodeExpressionPtr = daw::unique_ptr<ASTNodeExpression>;

	using ASTNodeExpressionChild =
	  std::variant<ASTNodeErrorPtr, ASTNodeExpressionPtr, ASTNodeLiteralPtr>;
} // namespace daw::basically::ast
