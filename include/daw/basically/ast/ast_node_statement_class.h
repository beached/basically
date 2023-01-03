// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_statement_function.h"
#include "ast_node_statement_let.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeStatementClass : ASTNode {
		daw::string_view name;
		daw::vector<ASTNodeStatementLetPtr> variables{ };
		daw::vector<ASTNodeStatementFunctionPtr> functions{ };

		explicit constexpr ASTNodeStatementClass( daw::string_view class_name ) noexcept
		  : name( class_name ) {}

		constexpr void append_variable( ASTNodeStatementLetPtr node ) {
			variables.push_back( std::move( node ) );
		}

		constexpr void append_function( ASTNodeStatementFunctionPtr node ) {
			functions.push_back( std::move( node ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"class","identifier":"{}","variables":{},"functions":{}}})",
			  static_cast<std::string_view>( name ), ast::to_json( variables ),
			  ast::to_json( functions ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementClassPtr = daw::unique_ptr<ASTNodeStatementClass>;
} // namespace daw::basically::ast
