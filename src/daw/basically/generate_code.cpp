// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/generate_code_state.h"

#include <iostream>
#include <string_view>

namespace daw::basically::compile {
	llvm::Value *LogErrorV( daw::string_view sv ) {
		std::cerr << static_cast<std::string_view>( sv ) << '\n';
		return nullptr;
	}

	void compile( ast::ASTNodeBlockPtr const &ast ) {
		daw_fail_if( not ast, "Precondition failure, null AST" );
		auto state = generate_code_state( );
		auto code = ast->generate_code( state );
		(void)code;
	}
} // namespace daw::basically::compile
