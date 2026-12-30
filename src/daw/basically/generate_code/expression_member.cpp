// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_postfix.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <vector>

namespace daw::basically::ast {
	/// object.member: the member's address for a class, otherwise its value
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionMemberAccess::generate_code(
	  compile::generate_code_state &state ) const {
		auto *address = state.address_of( *this );
		if( check::passed_by_pointer( checked_type ) ) {
			return address;
		}
		return state.mark_number( state.builder.CreateLoad(
		  state.llvm_type( checked_type ), address, member ) );
	}

	/// object.method( args ): the method runs on the object
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionMethodCall::generate_code(
	  compile::generate_code_state &state ) const {
		if( object_call ) {
			return object_call->generate_code( state );
		}
		if( checked_type and check::is_object( checked_type ) ) {
			return state.object_temporary( *this );
		}
		if( not dispatch_targets.empty( ) ) {
			return state.emit_dispatch_call( *this, nullptr );
		}
		if( array_method != ArrayMethod::None ) {
			return state.array_method( *this, nullptr );
		}
		if( state.contract_known_slot and
		    object->checked_type == state.prog->string_type and method == "size" and
		    params.empty( ) ) {
			auto const [known, size] =
			  state.known_string_size( state.object_address( *object, false ) );
			auto *prev = state.builder.CreateLoad( state.builder.getInt1Ty( ),
			                                       state.contract_known_slot );
			state.builder.CreateStore( state.builder.CreateAnd( prev, known ),
			                           state.contract_known_slot );
			return size;
		}
		auto args = std::vector<ASTNodeExpression const *>( );
		for( auto const &p : params ) {
			args.push_back( p.get( ) );
		}
		if( state.in_contract and target and target->is_contract_getter ) {
			return state.inline_contract_getter(
			  *target, args, state.object_address( *object, false ) );
		}
		return state.call( *target,
		                   args,
		                   state.object_address( *object, target->mutates_me ),
		                   nullptr,
		                   state.root_of( *object ),
		                   is_noinline_call,
		                   is_always_inline_call,
		                   is_musttail_call );
	}
} // namespace daw::basically::ast
