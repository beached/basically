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
#include "ast_node_statement_operator.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeStatementClass : ASTNode {
		std::string name;
		daw::vector<ASTNodeStatementLetPtr> variables{ };
		daw::vector<ASTNodeStatementFunctionPtr> functions{ };
		/// The [] and []= index operators
		daw::vector<ASTNodeStatementOperatorPtr> operators{ };

		explicit constexpr ASTNodeStatementClass(
		  daw::string_view class_name ) noexcept
		  : name( class_name ) {}

		constexpr void append_variable( ASTNodeStatementLetPtr node ) {
			variables.push_back( std::move( node ) );
		}

		constexpr void append_function( ASTNodeStatementFunctionPtr node ) {
			functions.push_back( std::move( node ) );
		}

		constexpr void append_operator( ASTNodeStatementOperatorPtr node ) {
			operators.push_back( std::move( node ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"class","identifier":"{}","variables":{},"functions":{},"operators":{}}})",
			  name, ast::to_json( variables ), ast::to_json( functions ),
			  ast::to_json( operators ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementClassPtr = daw::unique_ptr<ASTNodeStatementClass>;
} // namespace daw::basically::ast
