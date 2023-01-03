// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	enum class IsConstant : bool { No = false, Yes = true };
	struct ASTNodeExpressionValue : ASTNodeExpression {
		explicit ASTNodeExpressionValue( ) = default;
	};

	using ASTNodeExpressionValuePtr = daw::unique_ptr<ASTNodeExpressionValue>;
} // namespace daw::basically::ast
