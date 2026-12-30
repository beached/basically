// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression.h"
#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/compile/generate_code_state.h"
#include "daw/basically/errors.h"

namespace daw::basically::ast {
	llvm::Value *ASTNodeExpressionBracketed::generate_code(
	  compile::generate_code_state &state ) const {
		return expression->generate_code( state );
	}

	llvm::Value *ASTNodeExpressionReflection::generate_code(
	  compile::generate_code_state &state ) const {
		// The answer the checking pass worked out
		if( not value ) {
			impl::do_error( "Unexpected reflection query without an answer" );
		}
		return value->generate_code( state );
	}
} // namespace daw::basically::ast
