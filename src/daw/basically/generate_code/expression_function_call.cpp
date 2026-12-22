// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_function_call.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionFunctionCall::generate_code(
	  compile::generate_code_state &state ) const {
		if( constructs or ( checked_type and check::is_object( checked_type ) ) ) {
			return state.object_temporary( *this );
		}
		if( target ) {
			auto args = std::vector<ASTNodeExpression const *>( );
			for( auto const &p : params ) {
				args.push_back( p.get( ) );
			}
			// A member function called by name runs on self
			return state.call( *target, args, target->owner ? state.current_me : nullptr, nullptr,
			                   state.current_function );
		}
		// The name is a type: Type() is its default value, and Type( value )
		// converts value implicitly
		if( params.empty( ) ) {
			return state.default_value( checked_type );
		}
		return state.generate_as( *params[0], checked_type );
	}
} // namespace daw::basically::ast
