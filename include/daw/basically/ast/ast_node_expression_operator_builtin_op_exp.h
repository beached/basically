// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_operator_builtin.h"
#include "ast_node_expression_value_integer.h"

#include <daw/daw_not_null.h>

namespace daw::basically::ast {
	struct ASTNodeExpressionOperatorBuiltinExp
	  : ASTNodeExpressionOperatorBuiltin {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::OperatorBuiltinExp;
		}

		constexpr ASTNodeExpressionOperatorBuiltinExp(
		  ASTNodeExpressionValueIntegerPtr lhs,
		  ASTNodeExpressionValueIntegerPtr rhs )
		  : ASTNodeExpressionOperatorBuiltin( NodeKind::OperatorBuiltinExp, "**",
			                                    parser::operator_type::Infix, 3,
			                                    std::move( lhs ), std::move( rhs ) ) {
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
} // namespace daw::basically::ast
