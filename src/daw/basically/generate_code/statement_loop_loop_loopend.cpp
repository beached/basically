// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_loop_loop_endloop.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>

namespace daw::basically::ast {
	/// The body runs, then the step block, then the body again.  BREAK goes to
	/// the end of the loop and CONTINUE to the step block
	[[nodiscard]] llvm::Value *
	ast::ASTNodeStatementLoopLoopEndLoop::generate_code(
	  compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		auto *body = llvm::BasicBlock::Create( state.ctx, "loop", f );
		auto *step = llvm::BasicBlock::Create( state.ctx, "loop.step", f );
		auto *end = llvm::BasicBlock::Create( state.ctx, "loop.end", f );
		b.CreateBr( body );

		state.loops.push_back( compile::loop_targets{ end, step, state.scopes.size( ) } );
		b.SetInsertPoint( body );
		(void)loop_body->generate_code( state );
		if( not state.block_terminated( ) ) {
			b.CreateBr( step );
		}
		b.SetInsertPoint( step );
		(void)step_body->generate_code( state );
		if( not state.block_terminated( ) ) {
			auto *back = b.CreateBr( body );
			// The library's loops end
			if( state.current_function and ast::is_system( state.current_function->file ) ) {
				state.mark_finite_loop( back );
			}
		}
		state.loops.pop_back( );

		b.SetInsertPoint( end );
		if( llvm::pred_empty( end ) ) {
			// No BREAK leaves the loop
			b.CreateUnreachable( );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
