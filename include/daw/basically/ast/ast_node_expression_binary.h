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
	struct ASTNodeExpressionBinary : ASTNodeExpression {
		daw::string_view name;
		ASTNodeExpressionPtr left;
		ASTNodeExpressionPtr right;

		constexpr ASTNodeExpressionBinary( daw::string_view op_name,
		                                   ASTNodeExpressionPtr l,
		                                   ASTNodeExpressionPtr r ) noexcept
		  : name( op_name )
		  , left( std::move( l ) )
		  , right( std::move( r ) ) {}

		[[nodiscard]] constexpr std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"binary expression","name":"{}","left":{},"right":{}}})",
			  static_cast<std::string_view>( name ), left->to_json( ),
			  right->to_json( ) );
		}
	};

	using ASTNodeExpressionBinaryPtr = daw::unique_ptr<ASTNodeExpressionBinary>;
} // namespace daw::basically::ast
