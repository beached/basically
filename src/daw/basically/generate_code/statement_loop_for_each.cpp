// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_function_call.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_loop_for_each.h"
#include "daw/basically/check.h"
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
		auto const *view = check::view_call( group.get( ) );
		if( view and
		    check::is_array(
		      view->params[view->params.size( ) - 2]->checked_type ) and
		    not state.root_of( *view->params[view->params.size( ) - 2] ) ) {
			// Of an array that ends before the loop does
			view = nullptr;
		}
		if( view ) {
			kept = state.view_elements( *view );
		} else if( state.slice_view( group.get( ) ) ) {
			auto const mark = state.temporaries.size( );
			kept = state.object_temporary( *group );
			state.flush_temporaries( mark );
		} else if( not group_is_variable ) {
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
		auto *size = size_function
		               ? state.call( *size_function, { }, object )
		               : state.array_size( group->checked_type, object );
		b.CreateCondBr( b.CreateICmpSLT( n, size ), body, end );

		b.SetInsertPoint( body );
		state.loops.push_back(
		  compile::loop_targets{ end, step, state.scopes.size( ) } );
		state.foreach_loops[this] = compile::foreach_state{ this, kept, index };
		// What BREAK and CONTINUE leave
		state.push_scope( );
		if( has_function ) {
			auto *has = llvm::BasicBlock::Create( state.ctx, "foreach.has", f, step );
			b.CreateCondBr(
			  state.call_with( *has_function, { n }, object, nullptr ), has, step );
			b.SetInsertPoint( has );
			// Finding the element again each time it is used would copy it again
			auto *made =
			  state.create_local( state.llvm_type( element_type ), "element" );
			if( check::is_object( element_type ) ) {
				(void)state.call_with( *getter, { n }, object, made );
				state.add_cleanup( made, element_type, nullptr );
			} else {
				b.CreateStore( state.call_with( *getter, { n }, object, nullptr ),
				               made );
			}
			state.foreach_loops[this].element = made;
		}
		(void)loop_body->generate_code( state );
		if( not state.block_terminated( ) ) {
			state.emit_cleanups( state.scopes.size( ) - 1 );
			b.CreateBr( step );
		}
		state.pop_scope( );
		state.foreach_loops.erase( this );
		state.loops.pop_back( );

		b.SetInsertPoint( step );
		// Below the size before this, so it cannot overflow
		b.CreateStore( b.CreateAdd( b.CreateLoad( i64, index ),
		                            llvm::ConstantInt::get( i64, 1 ),
		                            "",
		                            true,
		                            true ),
		               index );
		auto *back = b.CreateBr( cond );
		// The library's loops end.  The program's could add to the group
		if( state.current_function and
		    ast::is_system( state.current_function->file ) ) {
			state.mark_finite_loop( back );
		}

		b.SetInsertPoint( end );
		state.emit_cleanups( state.scopes.size( ) - 1 );
		state.pop_scope( );
		return nullptr;
	}
} // namespace daw::basically::ast
