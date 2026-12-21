// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	llvm::Value *ASTNodeExpressionBracketed::generate_code(
	  compile::generate_code_state &state ) const {
		return expression->generate_code( state );
	}
} // namespace daw::basically::ast
