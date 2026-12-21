// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_block.h"
#include "ast_node_statement_function.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementFunctionUser : ASTNodeStatementFunction {
		ASTNodeBlockPtr body{ };

		explicit constexpr ASTNodeStatementFunctionUser(
		  daw::string_view func_name )
		  : ASTNodeStatementFunction( func_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"user function","identifier":"{}","access":"{}","unsafe":{},"params":{},"result type":{},"body":{}}})",
			  name, to_string( access ), is_unsafe, ast::to_json( params ),
			  ast::to_json( result_type ), ast::to_json( body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementFunctionUserPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionUser>;

} // namespace daw::basically::ast
