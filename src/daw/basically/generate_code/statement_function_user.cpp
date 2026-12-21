// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		// Generic functions have no code of their own; their typed instances do
		daw_fail_if( is_generic( ), "Unexpected generic function" );
		auto *func = state.functions.at( this );
		auto &b = state.builder;
		auto *entry = llvm::BasicBlock::Create( state.ctx, "entry", func );
		b.SetInsertPoint( entry );
		state.current_function = this;

		// Parameters are stored in locals, so that a function can change its
		// copy.  String and array parameters are passed as read-only pointers
		for( std::size_t n = 0; n < params.size( ); ++n ) {
			auto const &param = *params[n];
			auto *arg = func->getArg( static_cast<unsigned>( n ) );
			arg->setName( param.name );
			if( check::is_aggregate( param.checked_type ) ) {
				state.storage[&param] = arg;
				continue;
			}
			auto *slot =
			  state.create_local( state.llvm_type( param.checked_type ), param.name );
			b.CreateStore( arg, slot );
			state.storage[&param] = slot;
		}

		(void)body->generate_code( state );

		if( not state.block_terminated( ) ) {
			auto *last = b.GetInsertBlock( );
			if( not checked_result_type ) {
				b.CreateRetVoid( );
			} else if( last != entry and llvm::pred_empty( last ) ) {
				b.CreateUnreachable( );
			} else {
				impl::do_error( "FUNCTION " + name +
				                " can reach its end without a RETURN" );
			}
		}
		state.current_function = nullptr;
		return nullptr;
	}
} // namespace daw::basically::ast
