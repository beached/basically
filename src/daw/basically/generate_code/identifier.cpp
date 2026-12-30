// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeIdentifier::generate_code(
	  compile::generate_code_state &state ) const {
		if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( declaration );
		    c ) {
			if( check::is_fixed_array( checked_type ) ) {
				return state.constant_array( *c );
			}
			if( check::is_object( checked_type ) ) {
				if( auto *g = state.constant_object( *c ); g ) {
					return g;
				}
			}
			auto *handler = state.begin_constant_value( );
			auto *result = state.generate_as( *c->value, checked_type );
			state.end_constant_value( *c, handler );
			return result;
		}
		auto *slot = state.address_of( *this );
		if( check::passed_by_pointer( checked_type ) ) {
			return slot;
		}
		return state.mark_number( state.builder.CreateLoad( state.llvm_type( checked_type ), slot,
		                                                    identifier_name ) );
	}
} // namespace daw::basically::ast
