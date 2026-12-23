// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_try.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ASTNodeStatementThrow::generate_code( compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *slot = state.current_error_slot( );
		auto *thrown = state.error_value( slot );
		if( value and not rethrows ) {
			auto const t = value->checked_type;
			if( check::is_object( t ) ) {
				// Made aside first, as making it can throw into the slot too, then
				// its bytes are moved in
				auto *made = state.create_local( state.llvm_type( t ), "thrown" );
				if( auto *moved = state.take_moved( *value ); moved ) {
					state.move_object( t, made, moved );
				} else {
					state.generate_into( *value, made );
				}
				state.move_object( t, thrown, made );
			} else {
				b.CreateStore( state.generate_as( *value, t ), thrown );
			}
			b.CreateStore( b.getInt64( state.tag_of( t ) ), state.error_tag( slot ) );
		} else {
			// The CATCH's error, which it no longer holds
			auto const *c = rethrows;
			auto *held = state.storage.at( c );
			if( not c->checked_type ) {
				b.CreateMemCpy( slot, llvm::Align( 16 ), held, llvm::Align( 16 ),
				                llvm::ConstantExpr::getSizeOf( state.error_type( ) ) );
			} else if( check::is_object( c->checked_type ) ) {
				state.move_object( c->checked_type, thrown, held );
				b.CreateStore( b.getInt64( state.tag_of( c->checked_type ) ), state.error_tag( slot ) );
			} else {
				b.CreateStore( b.CreateLoad( state.llvm_type( c->checked_type ), held ), thrown );
				b.CreateStore( b.getInt64( state.tag_of( c->checked_type ) ), state.error_tag( slot ) );
			}
			state.set_holds( c, false );
		}
		state.trace_error( slot );
		state.mark_throw( rethrows ? rethrows->checked_type : value->checked_type );
		state.propagate( );
		return nullptr;
	}

	[[nodiscard]] llvm::Value *
	ASTNodeStatementTry::generate_code( compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		auto const outer_depth = state.scopes.size( );
		if( finally_body ) {
			// It runs however the TRY is left
			state.push_scope( );
			auto c = compile::cleanup{ nullptr, nullptr, nullptr };
			c.finally = this;
			state.scopes.back( ).push_back( std::move( c ) );
		}
		auto *handler = llvm::BasicBlock::Create( state.ctx, "catch", f );
		auto *done = llvm::BasicBlock::Create( state.ctx, "try.done", f );
		state.try_targets.push_back( { state.scopes.size( ), handler } );
		(void)body->generate_code( state );
		state.try_targets.pop_back( );
		if( not state.block_terminated( ) ) {
			b.CreateBr( done );
		}

		b.SetInsertPoint( handler );
		if( llvm::pred_empty( handler ) ) {
			// Nothing in it can throw
			b.CreateUnreachable( );
		} else {
			auto *slot = state.current_error_slot( );
			auto *thrown = state.error_value( slot );
			auto *tag = b.CreateLoad( b.getInt64Ty( ), state.error_tag( slot ) );
			bool caught_all = false;
			for( auto const &c : catches ) {
				auto const t = c->checked_type;
				auto const &types = state.prog->thrown_types;
				if( t and std::find( types.begin( ), types.end( ), t ) == types.end( ) ) {
					// Nothing throws it
					continue;
				}
				auto *next = llvm::BasicBlock::Create( state.ctx, "catch.next", f );
				if( t ) {
					auto *body_block = llvm::BasicBlock::Create( state.ctx, "catch.body", f );
					b.CreateCondBr( b.CreateICmpEQ( tag, b.getInt64( state.tag_of( t ) ) ), body_block, next );
					b.SetInsertPoint( body_block );
				}
				state.push_scope( );
				// The CATCH holds the error now, not the slot
				llvm::Value *held = nullptr;
				auto *flag = state.create_local( b.getInt1Ty( ), "holds" );
				b.CreateStore( b.getTrue( ), flag );
				state.drop_flags[c.get( )] = flag;
				if( not t ) {
					held = state.create_local( state.error_type( ), "caught" );
					llvm::cast<llvm::AllocaInst>( held )->setAlignment( llvm::Align( 16 ) );
					b.CreateMemCpy( held, llvm::Align( 16 ), slot, llvm::Align( 16 ),
					                llvm::ConstantExpr::getSizeOf( state.error_type( ) ) );
					auto cl = compile::cleanup{ held, nullptr, c.get( ) };
					cl.error_value = true;
					cl.flag = flag;
					state.scopes.back( ).push_back( std::move( cl ) );
				} else {
					held = state.create_local( state.llvm_type( t ), "caught" );
					if( check::is_object( t ) ) {
						state.move_object( t, held, thrown );
					} else {
						b.CreateStore( b.CreateLoad( state.llvm_type( t ), thrown ), held );
					}
					state.add_cleanup( held, t, c.get( ) );
				}
				state.storage[c.get( )] = held;
				if( not c->variable.empty( ) ) {
					state.debug_variable( *c, c->variable, c->variable_type, held, 0 );
				}
				(void)c->body->generate_code( state );
				if( not state.block_terminated( ) ) {
					state.emit_cleanups( state.scopes.size( ) - 1 );
					b.CreateBr( done );
				}
				state.pop_scope( );
				b.SetInsertPoint( next );
				if( not t ) {
					caught_all = true;
					b.CreateUnreachable( );
					break;
				}
			}
			if( not caught_all ) {
				if( state.try_targets.empty( ) and not state.can_throw( *state.current_function ) ) {
					// The checking pass found that the CATCH blocks are for everything
					// that can reach them
					b.CreateUnreachable( );
				} else {
					// No CATCH is for it, so it goes on, through the FINALLY
					state.propagate( );
				}
			}
		}

		b.SetInsertPoint( done );
		if( finally_body ) {
			state.emit_cleanups( outer_depth );
			state.pop_scope( );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
