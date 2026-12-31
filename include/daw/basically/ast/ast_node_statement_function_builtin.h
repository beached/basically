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
	struct ASTNodeStatementFunctionBuiltin : ASTNodeStatementFunction {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementFunctionBuiltin;
		}

		explicit constexpr ASTNodeStatementFunctionBuiltin(
		  daw::string_view func_name )
		  : ASTNodeStatementFunction( NodeKind::StatementFunctionBuiltin,
			                            func_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"builtin function","identifier":"{}","params":{},"result type":"{}"}})",
			  name,
			  ast::to_json( params ),
			  result_type->to_json( ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementFunctionBuiltinPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionBuiltin>;
} // namespace daw::basically::ast
