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
	};

	struct ASTNodeFunction : ASTNode {
		std::string name;
		daw::vector<ASTNodeFunctionParam> params{ };
		std::string result_type{ };

		constexpr ASTNodeFunction( daw::string_view func_name )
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
		constexpr ASTNodeFunctionBuiltin( daw::string_view func_name )
		  : ASTNodeFunction( func_name ) {}

		inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};
	using ASTNodeFunctionBuiltinPtr = daw::unique_ptr<ASTNodeFunctionBuiltin>;

	struct ASTNodeFunctionUser : ASTNodeFunction {
		ASTNodeBlockPtr body{ };

		constexpr ASTNodeFunctionUser( daw::string_view func_name )
		  : ASTNodeFunction( func_name ) {}

		[[nodiscard]] inline llvm::Value *generate_code( ) const override {
			not_implemented( );
		}
	};
	using ASTNodeFunctionUserPtr = daw::unique_ptr<ASTNodeFunctionUser>;

} // namespace daw::basically::ast
