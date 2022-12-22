// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"
#include "ast_node_operator.h"

#include <daw/daw_unique_ptr.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeExpressionBinary : ASTNodeExpression {

		ASTNodeOperatorPtr op;
		ASTNodeExpressionChild left;
		ASTNodeExpressionChild right;

		constexpr ASTNodeExpressionBinary( ASTNodeOperatorPtr o,
		                                ASTNodeExpressionChild l,
		                                ASTNodeExpressionChild r ) noexcept
		  : op( std::move( o ) )
		  , left( std::move( l ) )
		  , right( std::move( r ) ) {}
	};

	using ASTNodeExpressionBinaryPtr = daw::unique_ptr<ASTNodeExpressionBinary>;
} // namespace daw::basically::ast
