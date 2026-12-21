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
#include <llvm/IR/Intrinsics.h>

#include <string_view>

namespace daw::basically::ast {
	namespace {
		/// The body of a DECLAREd INTRINSIC.  The checking pass has checked its
		/// signature
		void generate_intrinsic( compile::generate_code_state &state,
		                         ASTNodeStatementFunction const &f,
		                         llvm::Function &func ) {
			auto &b = state.builder;
			std::string_view const name = f.intrinsic;
			if( name == "trap" ) {
				// A precondition violation terminates the program
				func.addFnAttr( llvm::Attribute::NoReturn );
				b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				b.CreateUnreachable( );
				return;
			}
			bool const is_signed = check::is_signed_integer( f.params[0]->checked_type );
			auto const id =
			  name == "add_overflows"
			    ? ( is_signed ? llvm::Intrinsic::sadd_with_overflow
			                  : llvm::Intrinsic::uadd_with_overflow )
			  : name == "sub_overflows"
			    ? ( is_signed ? llvm::Intrinsic::ssub_with_overflow
			                  : llvm::Intrinsic::usub_with_overflow )
			    : ( is_signed ? llvm::Intrinsic::smul_with_overflow
			                  : llvm::Intrinsic::umul_with_overflow );
			auto *result = b.CreateIntrinsic(
			  id, { func.getArg( 0 )->getType( ) }, { func.getArg( 0 ), func.getArg( 1 ) } );
			b.CreateRet( b.CreateExtractValue( result, 1 ) );
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		// Generic functions have no code of their own; their typed instances do
		daw_fail_if( is_generic( ), "Unexpected generic function" );
		auto *func = state.functions.at( this );
		auto &b = state.builder;
		auto *entry = llvm::BasicBlock::Create( state.ctx, "entry", func );
		b.SetInsertPoint( entry );
		state.current_function = this;

		unsigned next_arg = 0;
		state.current_sret = nullptr;
		state.current_me = nullptr;
		if( checked_result_type and check::is_object( checked_result_type ) ) {
			state.current_sret = func->getArg( next_arg++ );
			state.current_sret->setName( "result" );
		}
		if( owner ) {
			// ME's declaration is the function itself
			state.current_me = func->getArg( next_arg++ );
			state.current_me->setName( "ME" );
			state.storage[this] = state.current_me;
		}
		state.scopes.clear( );
		state.temporaries.clear( );
		state.push_scope( );

		// Parameters are stored in locals, so that a function can change its
		// copy.  String, array and class parameters are passed as read-only
		// pointers; a class parameter the function changes gets its own copy
		for( std::size_t n = 0; n < params.size( ); ++n ) {
			auto const &param = *params[n];
			auto *arg = func->getArg( next_arg++ );
			arg->setName( param.name );
			if( check::is_object( param.checked_type ) and not param.is_mutable and
			    param.needs_copy ) {
				auto *copy =
				  state.create_local( state.llvm_type( param.checked_type ), param.name );
				state.copy_object( param.checked_type, copy, arg );
				state.add_cleanup( copy, param.checked_type, &param );
				state.storage[&param] = copy;
				continue;
			}
			if( param.is_mutable or check::passed_by_pointer( param.checked_type ) ) {
				// The argument's storage is used directly
				state.storage[&param] = arg;
				continue;
			}
			auto *slot =
			  state.create_local( state.llvm_type( param.checked_type ), param.name );
			b.CreateStore( arg, slot );
			state.storage[&param] = slot;
		}

		if( not intrinsic.empty( ) ) {
			generate_intrinsic( state, *this, *func );
			state.current_function = nullptr;
			return nullptr;
		}

		(void)body->generate_code( state );

		if( not state.block_terminated( ) ) {
			auto *last = b.GetInsertBlock( );
			if( not checked_result_type ) {
				state.emit_cleanups( 0 );
				b.CreateRetVoid( );
			} else if( last != entry and llvm::pred_empty( last ) ) {
				b.CreateUnreachable( );
			} else {
				impl::do_error( "FUNCTION " + name +
				                " can reach its end without a RETURN" );
			}
		}
		state.scopes.clear( );
		state.current_function = nullptr;
		state.current_me = nullptr;
		state.current_sret = nullptr;
		return nullptr;
	}
} // namespace daw::basically::ast
