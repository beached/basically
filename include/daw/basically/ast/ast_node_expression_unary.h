// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"
#include "ast_node_function_call.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeExpressionUnary : ASTNodeExpression {
		daw::string_view name;
		ASTNodeExpressionPtr right;

		explicit constexpr ASTNodeExpressionUnary( daw::string_view op_name,
		                                           ASTNodeExpressionPtr r ) noexcept
		  : name( op_name )
		  , right( std::move( r ) ) {}

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};

	using ASTNodeExpressionUnaryPtr = daw::unique_ptr<ASTNodeExpressionUnary>;
} // namespace daw::basically::ast
