// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_operator_builtin_assignment.h"
#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinAssignment::generate_code(
	  compile::generate_code_state &state ) const {
		auto const *target = dynamic_cast<ASTNodeIdentifier const *>( left.get( ) );
		daw_fail_if( not target, "Only variables can be assigned to" );
		auto *value = state.generate_as( *right, target->checked_type );
		state.builder.CreateStore( value, state.storage.at( target->declaration ) );
		return value;
	}
} // namespace daw::basically::ast
