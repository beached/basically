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
	enum class ValueType {
		/// The function/operator/expression definition is dependent on the
		/// parameters
		Dependent,
		Class,
		Integer,
		FloatingPoint,
		String,
		Bool
	};

	struct ASTNodeExpressionValue : ASTNodeExpression {
		IsConstant m_is_constant = IsConstant::No;

		explicit ASTNodeExpressionValue( ) = default;

		explicit constexpr ASTNodeExpressionValue( IsConstant constant ) noexcept
		  : m_is_constant( constant ) {}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		[[nodiscard]] constexpr virtual ValueType value_type( ) const noexcept = 0;
	};

	using ASTNodeExpressionValuePtr = daw::unique_ptr<ASTNodeExpressionValue>;
} // namespace daw::basically::ast
