// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_return.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementReturn::generate_code(
	  compile::generate_code_state &state ) const {
		if( not expression ) {
			state.builder.CreateRetVoid( );
			return nullptr;
		}
		state.builder.CreateRet( state.generate_as(
		  *expression, state.current_function->checked_result_type ) );
		return nullptr;
	}
} // namespace daw::basically::ast
