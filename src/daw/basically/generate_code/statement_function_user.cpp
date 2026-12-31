// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_class.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/InlineAsm.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/IntrinsicsAArch64.h>
#include <llvm/IR/IntrinsicsX86.h>
#include <llvm/TargetParser/Triple.h>

#include <algorithm>
#include <format>
#include <optional>
#include <utility>
#include <vector>

#include <string_view>

namespace daw::basically::ast {
	void generate_intrinsic( compile::generate_code_state &state,
	                         ASTNodeStatementFunction const &f,
	                         llvm::Function &func );
	void generate_foreign( compile::generate_code_state &state,
	                       ASTNodeStatementFunctionUser const &f );

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		// Generic functions have no code of their own; their typed instances do
		daw_fail_if( is_generic( ), "Unexpected generic function" );
		auto const here = impl::location_scope( line, file );
		bool const has_boundary = state.has_invariant_boundary( *this );
		auto *func = has_boundary ? state.get_method_body( *this )
		                          : state.get_function( *this );
		auto &b = state.builder;
		auto *entry = llvm::BasicBlock::Create( state.ctx, "entry", func );
		b.SetInsertPoint( entry );
		state.current_function = this;
		state.debug_begin_function( *this, func );

		unsigned next_arg = 0;
		state.current_sret = nullptr;
		state.current_me = nullptr;
		// An empty object is not passed: the function has a stand-in for it,
		// see is_empty_object
		auto stand_in = [&]( check::TypePtr t,
		                     std::string const &name ) -> llvm::Value * {
			return state.create_local( state.llvm_type( t ), name );
		};
		if( checked_result_type and check::is_object( checked_result_type ) ) {
			if( state.passes_result( *this ) ) {
				state.current_sret = func->getArg( next_arg++ );
				state.current_sret->setName( "result" );
			} else {
				state.current_sret = stand_in( checked_result_type, "result" );
			}
		}
		if( owner ) {
			auto const owner_t = state.prog->types.find( owner->name, 0 );
			// self's declaration is the function itself
			if( state.passes_me( *this ) ) {
				auto *arg = func->getArg( next_arg++ );
				arg->setName( "self" );
				if( state.passes_me_by_value( *this ) ) {
					auto *slot = state.create_local( state.llvm_type( owner_t ), "self" );
					state.store_register_object( owner_t, arg, slot );
					state.current_me = slot;
				} else {
					state.current_me = arg;
				}
			} else {
				state.current_me = stand_in( owner_t, "self" );
			}
			state.storage[this] = state.current_me;
			// Shown as the object, which self points to
			state.debug_variable( *this,
			                      "self",
			                      state.prog->classes.at( owner_t ).type,
			                      state.current_me,
			                      state.passes_me( *this ) ? next_arg : 0 );
		}
		state.scopes.clear( );
		state.temporaries.clear( );
		state.push_scope( );

		// Parameters are stored in locals, so that a function can change its
		// copy.  String, array and class parameters are passed as read-only
		// pointers, except those the function owns, which the caller gives it its
		// own copy of
		for( std::size_t n = 0; n < params.size( ); ++n ) {
			auto const &param = *params[n];
			if( not state.passes_param( param ) ) {
				auto *place = stand_in( param.checked_type, param.name );
				state.storage[&param] = place;
				// Not an argument of the machine function, so a local to a debugger
				state.debug_variable( param, param.name, param.checked_type, place, 0 );
				continue;
			}
			auto *arg = func->getArg( next_arg++ );
			arg->setName( param.name );
			if( state.passes_param_by_value( *this, param ) ) {
				auto *slot = state.create_local( state.llvm_type( param.checked_type ),
				                                 param.name );
				state.store_register_object( param.checked_type, arg, slot );
				state.storage[&param] = slot;
				state.debug_variable(
				  param, param.name, param.checked_type, slot, next_arg );
				continue;
			}
			if( check::is_object( param.checked_type ) and param.is_owned ) {
				// The caller gave it its own object, which it destroys
				state.storage[&param] = arg;
				state.debug_variable(
				  param, param.name, param.checked_type, arg, next_arg );
				state.make_drop_flag( &param, param.checked_type );
				state.add_cleanup( arg, param.checked_type, &param );
				continue;
			}
			if( param.is_mutable or check::passed_by_pointer( param.checked_type ) ) {
				// The argument's storage is used directly
				state.storage[&param] = arg;
				state.debug_variable(
				  param, param.name, param.checked_type, arg, next_arg );
				continue;
			}
			auto *slot =
			  state.create_local( state.llvm_type( param.checked_type ), param.name );
			b.CreateStore( arg, slot );
			state.storage[&param] = slot;
			state.debug_variable(
			  param, param.name, param.checked_type, slot, next_arg );
		}
		state.load_captures( *this );
		state.try_targets.clear( );
		state.error_slot = nullptr;
		if( state.can_throw( *this ) ) {
			// Where it puts an error
			state.error_slot = func->getArg( next_arg++ );
			state.error_slot->setName( "error" );
		}
		state.caller_place = nullptr;
		if( state.passes_place( *this ) ) {
			state.caller_place = func->getArg( next_arg++ );
			state.caller_place->setName( "place" );
		}

		state.debug_line( line );
		if( not intrinsic.empty( ) ) {
			generate_intrinsic( state, *this, *func );
			state.current_function = nullptr;
			state.debug_end_function( );
			return nullptr;
		}

		if( not foreign_name.empty( ) ) {
			generate_foreign( state, *this );
			state.current_function = nullptr;
			state.debug_end_function( );
			return nullptr;
		}

		// The objects the function's block destroys when it ends are destroyed
		// at its ENDFUNCTION
		state.debug_line( end_line );
		state.emit_contracts( *this, false );
		auto const saved_old = state.capture_contract_old( *this );
		(void)body->generate_code( state );

		if( not state.block_terminated( ) ) {
			auto *last = b.GetInsertBlock( );
			if( not checked_result_type ) {
				state.emit_cleanups( 0 );
				state.emit_constructor_invariants( );
				state.give_result( nullptr );
			} else if( end_unreachable or
			           ( last != entry and llvm::pred_empty( last ) ) ) {
				b.CreateUnreachable( );
			} else {
				impl::do_error( "FUNCTION " + name +
				                " can reach its end without a RETURN" );
			}
		}
		state.restore_contract_old( saved_old );
		state.scopes.clear( );
		state.current_function = nullptr;
		state.current_me = nullptr;
		state.current_sret = nullptr;
		state.debug_end_function( );
		if( has_boundary ) {
			state.generate_invariant_boundary( *this );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
