// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_function_call.h"
#include "daw/basically/ast/ast_node_expression_operator_call.h"
#include "daw/basically/ast/ast_node_expression_postfix.h"
#include "daw/basically/ast/ast_node_statement_break.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_if_else_endif.h"
#include "daw/basically/ast/ast_node_statement_loop_loop_endloop.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>

namespace daw::basically::ast {
	namespace {
		[[nodiscard]] ASTNodeExpressionMethodCall const *
		find_dispatch_call( ASTNode const *n ) {
			while( n ) {
				if( auto const *b =
				      dynamic_cast<ASTNodeExpressionBracketed const *>( n );
				    b ) {
					n = b->expression.get( );
				} else if( auto const *fc =
				             dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
				           fc and fc->object_call ) {
					n = fc->object_call.get( );
				} else if( auto const *c =
				             dynamic_cast<ASTNodeExpressionCall const *>( n );
				           c and c->object_call ) {
					n = c->object_call.get( );
				} else if( auto const *mc =
				             dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
				           mc ) {
					if( mc->object_call ) {
						n = mc->object_call.get( );
						continue;
					}
					return mc->dispatch_targets.empty( ) ? nullptr : mc;
				} else {
					return nullptr;
				}
			}
			return nullptr;
		}

		[[nodiscard]] ASTNodeExpression const *
		break_if_condition( ASTNode const *n ) {
			auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
			if( not i or i->static_condition or not i->true_block or
			    i->true_block->body.size( ) != 1U or
			    ( i->false_block and not i->false_block->body.empty( ) ) ) {
				return nullptr;
			}
			if( not dynamic_cast<ASTNodeStatementBreak const *>(
			      i->true_block->body[0].get( ) ) ) {
				return nullptr;
			}
			return i->condition.get( );
		}
	} // namespace

	/// The body runs, then the step block, then the body again.  BREAK goes to
	/// the end of the loop and CONTINUE to the step block
	[[nodiscard]] llvm::Value *
	ast::ASTNodeStatementLoopLoopEndLoop::generate_code(
	  compile::generate_code_state &state ) const {
		// Detect computed-goto dispatch loops so each handler gets its own
		// indirectbr:
		//   1) WHILE cond ... d( idx, args... ) ... WEND
		//   2) LOOP ... d( idx, args... ) ... ENDLOOP
		//   3) WHILE d( idx, args... ) WEND
		if( step_body->body.empty( ) ) {
			if( loop_body->body.size( ) == 1U ) {
				if( auto const *dc = find_dispatch_call( loop_body->body[0].get( ) );
				    dc ) {
					state.emit_dispatch_loop( *dc, nullptr, false );
					return nullptr;
				}
				if( auto const *bc = break_if_condition( loop_body->body[0].get( ) );
				    bc ) {
					if( auto const *op =
					      dynamic_cast<ASTNodeExpressionOperatorCall const *>( bc );
					    op and not op->left and op->identifier == "NOT" ) {
						if( auto const *dc = find_dispatch_call( op->right.get( ) ); dc ) {
							state.emit_dispatch_loop( *dc, nullptr, true );
							return nullptr;
						}
					}
				}
			} else if( loop_body->body.size( ) == 2U ) {
				auto const *bc = break_if_condition( loop_body->body[0].get( ) );
				auto const *dc = find_dispatch_call( loop_body->body[1].get( ) );
				if( bc and dc ) {
					state.emit_dispatch_loop( *dc, bc, false );
					return nullptr;
				}
			}
		}
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		auto *body = llvm::BasicBlock::Create( state.ctx, "loop", f );
		auto *step = llvm::BasicBlock::Create( state.ctx, "loop.step", f );
		auto *end = llvm::BasicBlock::Create( state.ctx, "loop.end", f );
		b.CreateBr( body );

		state.loops.push_back(
		  compile::loop_targets{ end, step, state.scopes.size( ) } );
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
			if( state.current_function and
			    ast::is_system( state.current_function->file ) ) {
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
