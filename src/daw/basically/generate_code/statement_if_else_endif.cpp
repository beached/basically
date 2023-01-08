// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_value_bool.h"
#include "daw/basically/ast/ast_node_statement_if_else_endif.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementIfElseEndIf::generate_code(
	  compile::generate_code_state &state ) const {
		auto *cond = condition->generate_code( state );
		auto true_value_ast =
		  ast::ASTNodeExpressionValueBoolean( true, ast::IsConstant::Yes );
		auto *true_value = true_value_ast.generate_code( state );
		daw_fail_if( not cond, "Unexpected nullptr" );
		cond = state.builder.CreateICmpEQ( cond, true_value );
		not_implemented( );
	}
} // namespace daw::basically::ast
