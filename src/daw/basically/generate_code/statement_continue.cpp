// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_continue.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementContinue::generate_code(
	  compile::generate_code_state &state ) const {
		daw_fail_if( state.loops.empty( ), "CONTINUE outside of a loop" );
		// The loop's step block, so that a FOR loop still steps its counter
		state.emit_cleanups( state.loops.back( ).scope_depth );
		state.builder.CreateBr( state.loops.back( ).continue_to );
		return nullptr;
	}
} // namespace daw::basically::ast
