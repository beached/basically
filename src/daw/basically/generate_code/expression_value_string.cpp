// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_value_string.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueString::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_ascii ) {
			return state.string_literal( *this );
		}
		return state.object_temporary( *this );
	}
} // namespace daw::basically::ast
