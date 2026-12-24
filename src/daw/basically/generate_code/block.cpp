// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/ast/ast_node_statement_class.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeBlock::generate_code( compile::generate_code_state &state ) const {
		state.push_scope( );
		// Code after the block, such as its cleanups and a loop's next step, is
		// the enclosing statement's
		auto const enclosing = state.builder.getCurrentDebugLocation( );
		for( auto const &line : body ) {
			daw_fail_if( not line, "Unexpected null" );
			if( state.block_terminated( ) ) {
				// The rest of the block cannot run.  The checking pass rejects code
				// directly after BREAK, CONTINUE and RETURN; this is code after a LOOP
				// that is never left, or in an instance after a branch that depends
				// only on types
				break;
			}
			// An error in the statement is there
			auto const here = impl::location_scope( line->line, line->file );
			// Temporaries live until the end of their statement
			auto const mark = state.temporaries.size( );
			state.debug_location( *line );
			(void)line->generate_code( state );
			state.debug_location( *line );
			state.flush_temporaries( mark );
		}
		if( state.debug_function ) {
			state.builder.SetCurrentDebugLocation( enclosing );
		}
		if( not state.block_terminated( ) ) {
			if( auto const *f = state.current_function; f and f->body.get( ) == this and not f->checked_result_type ) {
				state.emit_contracts( *f, true );
				if( f->owner and f->owner->invariant_fn and
				    ( f->is_constructor or
				      ( not f->is_destructor and f->access != ast::Access::Private and f->mutates_me ) ) ) {
					state.emit_invariants( *f->owner, state.current_me, false );
				}
			}
			// The block's objects, in reverse order of declaration
			state.emit_cleanups( state.scopes.size( ) - 1 );
		}
		state.pop_scope( );
		return nullptr;
	}
} // namespace daw::basically::ast
