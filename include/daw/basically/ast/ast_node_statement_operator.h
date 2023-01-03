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

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementOperator : ASTNode {
		ASTNodeStatementFunctionPtr m_func;
		unsigned const m_precedence;

		explicit constexpr ASTNodeStatementOperator( ASTNodeStatementFunctionPtr func,
		                                    unsigned precedence )
		  : m_func( std::move( func ) )
		  , m_precedence( precedence ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Operator","precedence":{},"function":{}}})", m_precedence,
			  ast::to_json( m_func ) );
		}

		[[nodiscard]] constexpr unsigned precedence( ) const noexcept override {
			return m_precedence;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementOperatorPtr = daw::unique_ptr<ASTNodeStatementOperator>;
} // namespace daw::basically::ast
