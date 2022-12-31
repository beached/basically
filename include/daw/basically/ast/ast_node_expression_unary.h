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

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeExpressionUnary : ASTNodeExpression {

		ASTNodeExpressionPtr right;

		explicit constexpr ASTNodeExpressionUnary( ASTNodeExpressionPtr r ) noexcept
		  : right( std::move( r ) ) {}
	};

	using ASTNodeExpressionUnaryPtr = daw::unique_ptr<ASTNodeExpressionUnary>;
} // namespace daw::basically::ast
