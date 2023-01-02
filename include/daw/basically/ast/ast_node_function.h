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
#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>

namespace daw::basically::ast {

	struct ASTNodeFunctionParam {
		std::string name{ };
		ASTNodeExpressionPtr type_value{ };

		[[nodiscard]] inline std::string to_json( ) const {
			return fmt::format( R"({{"identifier":"{}","value":{}}})", name,
			                    ast::to_json( type_value ) );
		}
	};

	struct ASTNodeFunction : ASTNode {
		std::string name;
		daw::vector<ASTNodeFunctionParam> params{ };
		std::string result_type{ };

		explicit constexpr ASTNodeFunction( daw::string_view func_name )
		  : name( func_name ) {}

		constexpr void append_param( daw::string_view param_name,
		                             ASTNodeExpressionPtr type_value ) {
			params.push_back( ASTNodeFunctionParam{
			  static_cast<std::string>( param_name ), std::move( type_value ) } );
		}

		constexpr void set_result_type( daw::string_view rtype ) {
			result_type = static_cast<std::string>( rtype );
		}
	};
	using ASTNodeFunctionPtr = daw::unique_ptr<ASTNodeFunction>;

	struct ASTNodeFunctionBuiltin : ASTNodeFunction {
		explicit constexpr ASTNodeFunctionBuiltin( daw::string_view func_name )
		  : ASTNodeFunction( func_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"builtin function","identifier":"{}","params":{},"result type":"{}"}})",
			  static_cast<std::string_view>( name ), ast::to_json( params ),
			  result_type );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeFunctionBuiltinPtr = daw::unique_ptr<ASTNodeFunctionBuiltin>;

	struct ASTNodeFunctionUser : ASTNodeFunction {
		ASTNodeBlockPtr body{ };

		explicit constexpr ASTNodeFunctionUser( daw::string_view func_name )
		  : ASTNodeFunction( func_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"user function","identifier":"{}","params":{},"result type":"{}","body":{}}})",
			  static_cast<std::string_view>( name ), ast::to_json( params ),
			  result_type, ast::to_json( body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeFunctionUserPtr = daw::unique_ptr<ASTNodeFunctionUser>;

} // namespace daw::basically::ast
