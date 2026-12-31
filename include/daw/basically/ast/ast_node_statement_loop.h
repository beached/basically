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

namespace daw::basically::ast {
	struct ASTNodeStatementLoop : ASTNode {
		explicit constexpr ASTNodeStatementLoop( NodeKind k ) noexcept
		  : ASTNode( k ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind >= NodeKind::StatementLoopForEach and
			       n->kind <= NodeKind::StatementLoopLoopEndLoop;
		}
	};

	using ASTNodeStatementLoopPtr = daw::unique_ptr<ASTNodeStatementLoop>;
} // namespace daw::basically::ast
