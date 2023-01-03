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
	struct ASTNodeStatementFunctionParam {
		std::string name{ };
		ASTNodeExpressionPtr type_value{ };

		[[nodiscard]] inline std::string to_json( ) const {
			return fmt::format( R"({{"identifier":"{}","value":{}}})", name,
			                    ast::to_json( type_value ) );
		}
	};

	struct ASTNodeStatementFunction : ASTNode {
		std::string name;
		daw::vector<ASTNodeStatementFunctionParam> params{ };
		std::string result_type{ };

		explicit constexpr ASTNodeStatementFunction( daw::string_view func_name )
		  : name( func_name ) {}

		constexpr void append_param( daw::string_view param_name,
		                             ASTNodeExpressionPtr type_value ) {
			params.push_back( ASTNodeStatementFunctionParam{
			  static_cast<std::string>( param_name ), std::move( type_value ) } );
		}

		constexpr void set_result_type( daw::string_view rtype ) {
			result_type = static_cast<std::string>( rtype );
		}
	};
	using ASTNodeStatementFunctionPtr = daw::unique_ptr<ASTNodeStatementFunction>;
} // namespace daw::basically::ast
