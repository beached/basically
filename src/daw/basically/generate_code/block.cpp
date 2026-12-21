// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeBlock::generate_code( compile::generate_code_state &state ) const {
		state.push_scope( );
		for( auto const &line : body ) {
			daw_fail_if( not line, "Unexpected null" );
			if( state.block_terminated( ) ) {
				// The rest of the block cannot run.  The checking pass rejects code
				// directly after BREAK, CONTINUE and RETURN; this is code after a LOOP
				// that is never left, or in an instance after a branch that depends
				// only on types
				break;
			}
			// Temporaries live until the end of their statement
			auto const mark = state.temporaries.size( );
			(void)line->generate_code( state );
			state.flush_temporaries( mark );
		}
		if( not state.block_terminated( ) ) {
			// The block's objects, in reverse order of declaration
			state.emit_cleanups( state.scopes.size( ) - 1 );
		}
		state.pop_scope( );
		return nullptr;
	}
} // namespace daw::basically::ast
