// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_literal.h"

#include <daw/daw_unique_ptr.h>

#include <cstdint>

namespace daw::basically::ast {
	struct ASTNodeLiteralInteger : ASTNodeLiteral {
		std::int64_t value;

		explicit constexpr ASTNodeLiteralInteger( std::int64_t v ) noexcept
		  : value( v ) {}
	};

	using ASTNodeLiteralIntegerPtr = daw::unique_ptr<ASTNodeLiteralInteger>;
} // namespace daw::basically::ast
