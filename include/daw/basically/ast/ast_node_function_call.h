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

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeFunctionCall : ASTNodeExpression {
		daw::string_view identifier;
		daw::vector<ASTNodeExpressionPtr> params{ };

		explicit constexpr ASTNodeFunctionCall( daw::string_view func_name )
		  : identifier( func_name ) {}

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}

		constexpr void add_param( ASTNodeExpressionPtr param ) {
			params.emplace_back( std::move( param ) );
		}
	};

	using ASTNodeFunctionCallPtr = daw::unique_ptr<ASTNodeFunctionCall>;
} // namespace daw::basically::ast
