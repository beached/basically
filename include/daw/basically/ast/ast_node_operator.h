// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_block.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeOperator : ASTNode {
		ASTNodeBlock m_block{};
		std::string const m_token;
		int const m_precedence;

		explicit constexpr ASTNodeOperator( daw::string_view token, int precedence )
		  : m_token( token )
		  , m_precedence( precedence ) {}
	};

	using ASTNodeOperatorPtr = daw::unique_ptr<ASTNodeOperator>;
} // namespace daw::basically::ast
