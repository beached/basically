// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_loop_for_each.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	/// The element acts like group[N], where N counts up from 0 while it is less
	/// than group.size(), which is read before every iteration.  A group that is
	/// not a variable is kept until the loop ends
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementLoopForEach::generate_code(
	  compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *i64 = llvm::Type::getInt64Ty( state.ctx );
		auto *f = b.GetInsertBlock( )->getParent( );
		auto const t = group->checked_type;
		// The scope of a kept group, which BREAK and CONTINUE do not leave
		state.push_scope( );
		llvm::Value *kept = nullptr;
		if( not group_is_variable ) {
			kept = state.create_local( state.llvm_type( t ), "group" );
			auto const mark = state.temporaries.size( );
			state.generate_into( *group, kept );
			state.flush_temporaries( mark );
			state.add_cleanup( kept, t, nullptr );
		}
		auto *index = state.create_local( i64, "index" );
		b.CreateStore( llvm::ConstantInt::get( i64, 0 ), index );
		auto *cond = llvm::BasicBlock::Create( state.ctx, "foreach", f );
		auto *body = llvm::BasicBlock::Create( state.ctx, "foreach.body", f );
		auto *step = llvm::BasicBlock::Create( state.ctx, "foreach.step", f );
		auto *end = llvm::BasicBlock::Create( state.ctx, "foreach.end", f );
		b.CreateBr( cond );

		b.SetInsertPoint( cond );
		auto *object = kept ? kept : state.address_of( *group );
		auto *n = b.CreateLoad( i64, index, "n" );
		// A class's size( )
		auto *size = size_function ? state.call( *size_function, { }, object )
		                           : state.array_size( group->checked_type, object );
		b.CreateCondBr( b.CreateICmpSLT( n, size ), body, end );

		b.SetInsertPoint( body );
		state.loops.push_back( compile::loop_targets{ end, step, state.scopes.size( ) } );
		state.foreach_loops[this] = compile::foreach_state{ this, kept, index };
		(void)loop_body->generate_code( state );
		if( not state.block_terminated( ) ) {
			b.CreateBr( step );
		}
		state.foreach_loops.erase( this );
		state.loops.pop_back( );

		b.SetInsertPoint( step );
		b.CreateStore( b.CreateAdd( b.CreateLoad( i64, index ), llvm::ConstantInt::get( i64, 1 ) ),
		               index );
		b.CreateBr( cond );

		b.SetInsertPoint( end );
		state.emit_cleanups( state.scopes.size( ) - 1 );
		state.pop_scope( );
		return nullptr;
	}
} // namespace daw::basically::ast
