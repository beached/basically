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

#include <variant>

namespace daw::basically::ast {

	enum class ASTNodeExpressionType { Value, Operator };

	struct ASTNodeExpression : ASTNode {
		explicit ASTNodeExpression( ) = default;

		[[nodiscard]] virtual constexpr ASTNodeExpressionType
		expression_type( ) const noexcept {
			return ASTNodeExpressionType::Value;
		}
		[[nodiscard]] virtual constexpr unsigned precedence( ) const noexcept {
			return std::numeric_limits<unsigned>::max( );
		}
	};
	using ASTNodeExpressionPtr = daw::unique_ptr<ASTNodeExpression>;
} // namespace daw::basically::ast
