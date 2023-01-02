// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/compiler_state.h"

#include <iostream>
#include <string_view>

#include "generate_code/expression_named_value.ipp"
#include "generate_code/expression_op.ipp"
#include "generate_code/function_builtin.ipp"
#include "generate_code/function_call.ipp"
#include "generate_code/function_user.ipp"
#include "generate_code/literal_bool.ipp"
#include "generate_code/literal_float.ipp"
#include "generate_code/literal_integer.ipp"
#include "generate_code/literal_string.ipp"
#include "generate_code/operator.ipp"
#include "generate_code/statement_alias.ipp"
#include "generate_code/statement_let.ipp"
#include "generate_code/statement_loop_do_while.ipp"
#include "generate_code/statement_loop_for.ipp"
#include "generate_code/statement_loop_for_each.ipp"
#include "generate_code/statement_loop_while_wend.ipp"
#include "generate_code/statement_return.ipp"

namespace daw::basically::compile {
	llvm::Value *LogErrorV( daw::string_view sv ) {
		std::cerr << static_cast<std::string_view>( sv ) << '\n';
		return nullptr;
	}
	void compile( ast::ASTNode const &ast ) {
		auto state = compiler_state( );
		auto code = ast.generate_code( state );
		(void)code;
	}
} // namespace daw::basically::compile
