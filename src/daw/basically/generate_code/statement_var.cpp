// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_var.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeStatementVar::generate_code( compile::generate_code_state &state ) const {
		if( check::is_object( checked_type ) ) {
			auto const &prog = *state.prog;
			llvm::Value *object = nullptr;
			if( prog.shared_moves.contains( this ) ) {
				// Moved from a variable that is never given a new value: this takes
				// over its storage, and nothing is moved
				object = state.take_moved( *rhs );
			} else {
				// Built in place: no temporary is copied.  The VAR every RETURN of
				// the function returns is built where the caller wants the result
				auto const result_var = prog.result_vars.find( state.current_function );
				object = result_var != prog.result_vars.end( ) and result_var->second == this
				           ? state.current_sret
				           : state.create_local( state.llvm_type( checked_type ),
				                                 identifier->identifier_name, requested_alignment );
				if( rhs ) {
					state.generate_into( *rhs, object );
				} else {
					state.construct_default( checked_type, object );
				}
			}
			state.storage[this] = object;
			state.debug_variable( *this, identifier->identifier_name, checked_type, object, 0 );
			state.make_drop_flag( this, checked_type );
			state.add_cleanup( object, checked_type, this );
			return nullptr;
		}
		auto *value = rhs ? state.generate_as( *rhs, checked_type )
		                  : state.default_value( checked_type );
		auto *slot = state.create_local( state.llvm_type( checked_type ),
		                                 identifier->identifier_name, requested_alignment );
		state.builder.CreateStore( value, slot );
		state.storage[this] = slot;
		state.debug_variable( *this, identifier->identifier_name, checked_type, slot, 0 );
		return nullptr;
	}
} // namespace daw::basically::ast
