// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"

namespace daw::basically::ast {
	struct ASTNodeLoop : ASTNode {
		explicit ASTNodeLoop( ) = default;
	};

	using ASTNodeLoopPtr = daw::unique_ptr<ASTNodeLoop>;
} // namespace daw::basically::ast
