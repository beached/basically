// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeExpressionFunctionCall : ASTNodeExpression {
		std::string identifier;
		daw::vector<ASTNodeExpressionPtr> params{ };

		explicit constexpr ASTNodeExpressionFunctionCall(
		  daw::string_view func_name )
		  : identifier( func_name ) {}

		explicit constexpr ASTNodeExpressionFunctionCall(
		  daw::string_view func_name,
		  daw::vector<ASTNodeExpressionPtr> func_params )
		  : identifier( func_name )
		  , params( std::move( func_params ) ) {}

		constexpr void add_param( ASTNodeExpressionPtr param ) {
			params.emplace_back( std::move( param ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"function call","identifier":"{}","params":{}}})",
			  identifier, ast::to_json( params ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			auto result = IsConstant::Yes;
			for( auto const &p : params ) {
				result = result and p->is_constant( );
			}
			return result;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeExpressionFunctionCallPtr =
	  daw::unique_ptr<ASTNodeExpressionFunctionCall>;
} // namespace daw::basically::ast
