// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_if_else_endif.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementWhen::generate_code(
	  compile::generate_code_state & ) const {
		// Checking puts the branch taken in its place
		impl::do_error( "Unexpected WHEN" );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementIfElseEndIf::generate_code(
	  compile::generate_code_state &state ) const {
		if( static_condition ) {
			// The condition is known from types: only the branch taken has code.  The
			// parts of the condition that are not known still run
			auto const mark = state.temporaries.size( );
			(void)condition->generate_code( state );
			state.flush_temporaries( mark );
			if( *static_condition ) {
				(void)true_block->generate_code( state );
			} else if( false_block ) {
				(void)false_block->generate_code( state );
			}
			return nullptr;
		}
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		auto const mark = state.temporaries.size( );
		llvm::Value *cond = nullptr;
		// IF v IS V.Alt( x ): the value is kept while x is another name for part of
		// it.  A variable is used where it is
		llvm::Value *bound = nullptr;
		bool kept_value = false;
		if( variant_binding_expr ) {
			auto const t = variant_binding_expr->checked_type;
			auto const &ci = state.class_info( t );
			kept_value = keeps_copy or not state.root_of( *variant_binding_expr );
			if( kept_value ) {
				state.push_scope( );
				bound = state.create_local(
				  state.llvm_type( t ), "if.value", state.type_align( t ) );
				state.generate_into( *variant_binding_expr, bound );
				state.add_cleanup( bound, t, nullptr );
			} else {
				bound = state.address_of( *variant_binding_expr );
			}
			state.flush_temporaries( mark );
			cond =
			  b.CreateICmpEQ( state.variant_tag( ci, bound ),
			                  llvm::ConstantInt::get( state.variant_tag_type( ci ),
			                                          variant_binding_index ) );
		} else {
			cond = condition->generate_code( state );
			state.flush_temporaries( mark );
		}
		auto *then_block = llvm::BasicBlock::Create( state.ctx, "if.then", f );
		auto *else_block = false_block
		                     ? llvm::BasicBlock::Create( state.ctx, "if.else", f )
		                     : nullptr;
		auto *merge = llvm::BasicBlock::Create( state.ctx, "if.end", f );
		b.CreateCondBr( cond, then_block, else_block ? else_block : merge );

		b.SetInsertPoint( then_block );
		if( bound ) {
			auto const &ci = state.class_info( variant_binding_expr->checked_type );
			state.storage[this] = state.member_address(
			  bound, ci.alternatives.at( variant_binding_index ) );
		} else if( narrowed ) {
			// The error itself, which the CATCH still holds
			auto const *test =
			  dynamic_cast<ASTNodeExpressionIsType const *>( condition.get( ) );
			daw_fail_if( not test, "Expected a type test to narrow with" );
			state.storage[this] =
			  state.error_value( state.storage.at( any_variable ), test->tested );
		}
		(void)true_block->generate_code( state );
		if( not state.block_terminated( ) ) {
			b.CreateBr( merge );
		}
		if( else_block ) {
			b.SetInsertPoint( else_block );
			(void)false_block->generate_code( state );
			if( not state.block_terminated( ) ) {
				b.CreateBr( merge );
			}
		}
		b.SetInsertPoint( merge );
		if( llvm::pred_empty( merge ) ) {
			// Every branch left with BREAK, CONTINUE or RETURN
			b.CreateUnreachable( );
		} else if( kept_value ) {
			state.emit_cleanups( state.scopes.size( ) - 1 );
		}
		if( kept_value ) {
			state.pop_scope( );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
