// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_var.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeStatementVar::generate_code( compile::generate_code_state &state ) const {
		if( check::is_class( checked_type ) ) {
			// Built in place: no temporary is copied
			auto *object = state.create_local( state.class_type( checked_type ),
			                                   identifier->identifier_name );
			if( rhs ) {
				state.generate_into( *rhs, object );
			} else {
				state.construct_default( checked_type, object );
			}
			state.storage[this] = object;
			state.add_cleanup( object, checked_type, this );
			return nullptr;
		}
		auto *value = rhs ? state.generate_as( *rhs, checked_type )
		                  : state.default_value( checked_type );
		auto *slot = state.create_local( state.llvm_type( checked_type ),
		                                 identifier->identifier_name );
		state.builder.CreateStore( value, slot );
		state.storage[this] = slot;
		return nullptr;
	}
} // namespace daw::basically::ast
