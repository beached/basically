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
	[[nodiscard]] llvm::Value *ASTNodeStatementThrow::generate_code(
	  compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *slot = state.current_error_slot( );
		// Puts a value that is already made into the slot, or its heap block
		auto const put = [&]( check::TypePtr t, llvm::Value *made ) {
			if( state.is_boxed_error( t ) ) {
				b.CreateStore( made, state.error_storage( slot ) );
			} else if( check::is_object( t ) ) {
				state.move_object( t, state.error_storage( slot ), made );
			} else {
				b.CreateStore( made, state.error_storage( slot ) );
			}
			b.CreateStore( b.getInt64( state.tag_of( t ) ), state.error_tag( slot ) );
		};
		// A large value goes into a new block
		auto const boxed = [&]( check::TypePtr t, llvm::Value *value_or_object ) {
			auto *block = state.new_error_block( t );
			if( check::is_object( t ) ) {
				state.move_object( t, block, value_or_object );
			} else {
				b.CreateStore( value_or_object, block );
			}
			put( t, block );
		};
		if( value and not rethrows ) {
			auto const t = value->checked_type;
			if( not check::is_object( t ) ) {
				auto *given = state.generate_as( *value, t );
				if( state.is_boxed_error( t ) ) {
					boxed( t, given );
				} else {
					put( t, given );
				}
			} else if( state.is_boxed_error( t ) ) {
				// Made in its block, which is freed if making it fails
				auto *block = state.new_error_block( t );
				if( auto *moved = state.take_moved( *value ); moved ) {
					state.move_object( t, block, moved );
				} else {
					auto pending = compile::cleanup{ block, nullptr, nullptr };
					pending.free_block = true;
					state.temporaries.push_back( std::move( pending ) );
					state.generate_into( *value, block );
					state.temporaries.pop_back( );
				}
				put( t, block );
			} else {
				// Made aside first, as making it can throw, then its bytes are
				// moved in
				auto *made = state.create_local( state.llvm_type( t ), "thrown" );
				if( auto *moved = state.take_moved( *value ); moved ) {
					state.move_object( t, made, moved );
				} else {
					state.generate_into( *value, made );
				}
				put( t, made );
			}
		} else {
			// The CATCH's error, which it no longer holds
			auto const *c = rethrows;
			auto *held = state.storage.at( c );
			auto const t = c->checked_type;
			if( not t ) {
				b.CreateMemCpy(
				  slot,
				  llvm::Align( 8 ),
				  held,
				  llvm::Align( 8 ),
				  llvm::ConstantExpr::getSizeOf( state.error_type(
				    state.error_payload( state.prog->caught.at( c ) ) ) ) );
			} else if( check::is_object( t ) ) {
				put( t, held );
				if( auto it = state.error_blocks.find( c );
				    it != state.error_blocks.end( ) ) {
					// The slot owns the block again
					b.CreateStore( b.getFalse( ), it->second );
				}
			} else {
				auto *given = b.CreateLoad( state.llvm_type( t ), held );
				if( state.is_boxed_error( t ) ) {
					boxed( t, given );
				} else {
					put( t, given );
				}
			}
			state.set_holds( c, false );
		}
		state.trace_error( slot );
		state.mark_throw( rethrows ? rethrows->checked_type : value->checked_type );
		state.propagate( );
		return nullptr;
	}

	[[nodiscard]] llvm::Value *ASTNodeStatementTry::generate_code(
	  compile::generate_code_state &state ) const {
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
		// Absent when the program throws nothing
		auto sets = check::try_slot{ };
		if( auto it = state.prog->tries.find( this );
		    it != state.prog->tries.end( ) ) {
			sets = it->second;
		}
		// An error that can leave is put where it ends up to begin with
		llvm::Value *slot = nullptr;
		std::uint64_t payload = 0;
		if( sets.shared ) {
			slot = state.current_error_slot( );
			payload = state.current_error_payload( );
		} else {
			payload = state.error_payload( sets.types );
			slot = state.create_local( state.error_type( payload ), "error" );
			llvm::cast<llvm::AllocaInst>( slot )->setAlignment( llvm::Align( 16 ) );
			b.CreateLifetimeStart( slot );
		}
		state.try_targets.push_back(
		  { state.scopes.size( ), handler, slot, payload } );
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
			auto *tag = b.CreateLoad( b.getInt64Ty( ), state.error_tag( slot ) );
			bool caught_all = false;
			for( auto const &c : catches ) {
				auto const t = c->checked_type;
				if( t and not sets.body.contains( t ) ) {
					// Nothing in the TRY throws it
					continue;
				}
				auto *next = llvm::BasicBlock::Create( state.ctx, "catch.next", f );
				if( t ) {
					auto *body_block =
					  llvm::BasicBlock::Create( state.ctx, "catch.body", f );
					b.CreateCondBr(
					  b.CreateICmpEQ( tag, b.getInt64( state.tag_of( t ) ) ),
					  body_block,
					  next );
					b.SetInsertPoint( body_block );
				}
				state.push_scope( );
				// The CATCH holds the error now, not the slot
				llvm::Value *held = nullptr;
				auto *flag = state.create_local( b.getInt1Ty( ), "holds" );
				b.CreateStore( b.getTrue( ), flag );
				state.drop_flags[c.get( )] = flag;
				if( not t ) {
					auto *type = state.error_type(
					  state.error_payload( state.prog->caught.at( c.get( ) ) ) );
					held = state.create_local( type, "caught" );
					llvm::cast<llvm::AllocaInst>( held )->setAlignment(
					  llvm::Align( 16 ) );
					b.CreateMemCpy( held,
					                llvm::Align( 16 ),
					                slot,
					                llvm::Align( 16 ),
					                llvm::ConstantExpr::getSizeOf( type ) );
					auto cl = compile::cleanup{ held, nullptr, c.get( ) };
					cl.error_value = true;
					cl.flag = flag;
					state.scopes.back( ).push_back( std::move( cl ) );
				} else if( check::is_object( t ) and state.is_boxed_error( t ) ) {
					// The CATCH takes the block.  It is freed even when the object is
					// moved out of it
					held = state.error_value( slot, t );
					auto *owns = state.create_local( b.getInt1Ty( ), "owns.block" );
					b.CreateStore( b.getTrue( ), owns );
					state.error_blocks[c.get( )] = owns;
					auto cl = compile::cleanup{ held, nullptr, nullptr };
					cl.free_block = true;
					cl.flag = owns;
					state.scopes.back( ).push_back( std::move( cl ) );
					state.add_cleanup( held, t, c.get( ) );
				} else {
					held = state.create_local( state.llvm_type( t ), "caught" );
					auto *thrown = state.error_value( slot, t );
					if( check::is_object( t ) ) {
						state.move_object( t, held, thrown );
					} else {
						b.CreateStore( b.CreateLoad( state.llvm_type( t ), thrown ), held );
						if( state.is_boxed_error( t ) ) {
							state.free_boxed( thrown );
						}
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
				if( not sets.uncaught ) {
					// The checking pass found that the CATCH blocks are for everything
					// that can reach them
					b.CreateUnreachable( );
				} else {
					// No CATCH is for it, so it goes on, through the FINALLY.  It is
					// already in the slot outside
					state.propagate( );
				}
			}
		}

		b.SetInsertPoint( done );
		if( not sets.shared ) {
			b.CreateLifetimeEnd( slot );
		}
		if( finally_body ) {
			state.emit_cleanups( outer_depth );
			state.pop_scope( );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
