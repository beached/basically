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
			  R"({{"type":"user function","identifier":"{}","access":"{}","unsafe":{},"params":{},"result type":{},"where":{},"body":{}}})",
			  name, to_string( access ), is_unsafe, ast::to_json( params ),
			  ast::to_json( result_type ), ast::to_json( where ), ast::to_json( body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementFunctionUser>( name );
			result->end_line = end_line;
			for( auto const &param : params ) {
				result->params.push_back( clone_node( param ) );
			}
			result->result_type = clone_node( result_type );
			result->access = access;
			result->is_unsafe = is_unsafe;
			result->is_cold = is_cold;
			result->is_noinline = is_noinline;
			result->is_macro = is_macro;
			result->intrinsic = intrinsic;
			result->asm_template = asm_template;
			result->asm_constraints = asm_constraints;
			result->foreign_name = foreign_name;
			result->foreign_library = foreign_library;
			result->foreign_result_length = foreign_result_length;
			result->foreign_free = foreign_free;
			result->foreign_c_string_result = foreign_c_string_result;
			result->foreign_lengths = foreign_lengths;
			result->owner = owner;
			result->is_constructor = is_constructor;
			result->is_destructor = is_destructor;
			result->type_params = type_params;
			result->number_params = number_params;
			result->type_bindings = type_bindings;
			result->where = clone_node( where );
			result->body = clone_node( body );
			return result;
		}
	};
	using ASTNodeStatementFunctionUserPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionUser>;

} // namespace daw::basically::ast
