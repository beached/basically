// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_string_view.h>

namespace daw::basically::ast {
	struct ASTNodeNamedValue : ASTNodeExpression {
		daw::string_view identifier_name;

		explicit constexpr ASTNodeNamedValue( daw::string_view name ) noexcept
		  : identifier_name( name ) {}

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};
} // namespace daw::basically::ast
