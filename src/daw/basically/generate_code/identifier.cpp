// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeIdentifier::generate_code(
	  compile::generate_code_state &state ) const {
		if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( declaration );
		    c ) {
			return state.generate_as( *c->value, checked_type );
		}
		auto *slot = state.storage.at( declaration );
		if( check::is_aggregate( checked_type ) ) {
			return slot;
		}
		return state.builder.CreateLoad( state.llvm_type( checked_type ), slot,
		                                 identifier_name );
	}
} // namespace daw::basically::ast
