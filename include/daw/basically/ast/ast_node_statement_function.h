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
#include "ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementFunctionParam : ASTNode {
		std::string name{ };
		ASTNodeExpressionTypeNamePtr type{ };
		ASTNodeExpressionPtr type_value{ };

		explicit constexpr ASTNodeStatementFunctionParam(
		  daw::string_view param_name ) noexcept
		  : name( param_name ) {}

		explicit constexpr ASTNodeStatementFunctionParam(
		  daw::string_view param_name, ASTNodeExpressionPtr type_expr ) noexcept
		  : name( param_name )
		  , type_value( std::move( type_expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"identifier":"{}","type":{},"value":{}}})", name,
			                    ast::to_json( type ), ast::to_json( type_value ) );
		}
	};

	using ASTNodeStatementFunctionParamPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionParam>;

	struct ASTNodeStatementFunction : ASTNode {
		std::string name;
		daw::vector<ASTNodeStatementFunctionParamPtr> params{ };
		ASTNodeExpressionTypeNamePtr result_type{ };

		explicit constexpr ASTNodeStatementFunction( daw::string_view func_name )
		  : name( func_name ) {}

		constexpr void set_result_type( daw::string_view rtype ) {
			result_type = daw::make_unique<ASTNodeExpressionTypeName>( rtype );
		}
	};
	using ASTNodeStatementFunctionPtr = daw::unique_ptr<ASTNodeStatementFunction>;
} // namespace daw::basically::ast
