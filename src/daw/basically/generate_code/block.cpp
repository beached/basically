// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/compile/compiler_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeBlock::generate_code( compile::compiler_state &state ) const {
		for( auto const &line : body ) {
			daw_fail_if( not line, "Unexpected null" );
			line->generate_code( state );
		}
		not_implemented( );
	}
} // namespace daw::basically::ast
