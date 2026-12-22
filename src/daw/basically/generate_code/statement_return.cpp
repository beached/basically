// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_return.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementReturn::generate_code(
	  compile::generate_code_state &state ) const {
		if( gives_nothing ) {
			(void)expression->generate_code( state );
			state.flush_temporaries( 0 );
		}
		if( not expression or gives_nothing ) {
			state.emit_cleanups( 0 );
			state.builder.CreateRetVoid( );
			return nullptr;
		}
		auto const t = state.current_function->checked_result_type;
		if( check::is_object( t ) ) {
			auto const *e = expression.get( );
			while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ) ) {
				e = b->expression.get( );
			}
			auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e );
			auto const result_var = state.prog->result_vars.find( state.current_function );
			if( id and result_var != state.prog->result_vars.end( ) and
			    result_var->second == id->declaration ) {
				// It was built where the caller wants the result
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0, id->declaration );
			} else if( auto *moved = state.take_moved( *e ); moved ) {
				// A variable is not used after it is returned, so it is moved, and
				// not destroyed
				state.move_object( t, state.current_sret, moved );
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0, id->declaration );
			} else if( state.holds_captures( t ) and not id ) {
				// A lambda refers to the function's variables, which end now, so the
				// caller gets a copy, which has copies of them
				auto *made = state.object_temporary( *expression );
				state.copy_object( t, state.current_sret, made );
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0 );
			} else {
				state.generate_into( *expression, state.current_sret );
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0 );
			}
			state.builder.CreateRetVoid( );
			return nullptr;
		}
		auto *value = state.generate_as( *expression, t );
		state.flush_temporaries( 0 );
		state.emit_cleanups( 0 );
		state.builder.CreateRet( value );
		return nullptr;
	}
} // namespace daw::basically::ast
