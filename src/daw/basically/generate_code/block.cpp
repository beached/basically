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
		for( auto const &line : body ) {
			daw_fail_if( not line, "Unexpected null" );
			if( state.block_terminated( ) ) {
				// After a BREAK, CONTINUE or RETURN the rest of the block cannot run
				break;
			}
			(void)line->generate_code( state );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
