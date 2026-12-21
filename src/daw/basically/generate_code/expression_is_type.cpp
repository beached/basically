// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	/// x IS T is worked out at compile time
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionIsType::generate_code(
	  compile::generate_code_state &state ) const {
		return llvm::ConstantInt::get( llvm::Type::getInt1Ty( state.ctx ),
		                               result ? 1U : 0U );
	}
} // namespace daw::basically::ast
