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
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementIfElseEndIf::generate_code(
	  compile::generate_code_state &state ) const {
		if( static_condition ) {
			// The condition is known from types: only the branch taken has code.  The
			// parts of the condition that are not known still run
			(void)condition->generate_code( state );
			if( *static_condition ) {
				(void)true_block->generate_code( state );
			} else if( false_block ) {
				(void)false_block->generate_code( state );
			}
			return nullptr;
		}
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		auto *cond = condition->generate_code( state );
		auto *then_block = llvm::BasicBlock::Create( state.ctx, "if.then", f );
		auto *else_block =
		  false_block ? llvm::BasicBlock::Create( state.ctx, "if.else", f ) : nullptr;
		auto *merge = llvm::BasicBlock::Create( state.ctx, "if.end", f );
		b.CreateCondBr( cond, then_block, else_block ? else_block : merge );

		b.SetInsertPoint( then_block );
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
		}
		return nullptr;
	}
} // namespace daw::basically::ast
