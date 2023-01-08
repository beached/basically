// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_value_float.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueFloat::generate_code(
	  compile::generate_code_state &state ) const {
		if( is_constant( ) == IsConstant::Yes ) {
			return llvm::ConstantFP::get( state.ctx, llvm::APFloat( value ) );
		}
		not_implemented( );
	}
} // namespace daw::basically::ast
