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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementOperator;
		}

		ASTNodeStatementFunctionPtr m_func;
		unsigned const m_precedence;

		explicit constexpr ASTNodeStatementOperator(
		  ASTNodeStatementFunctionPtr func, unsigned precedence )
		  : ASTNode( NodeKind::StatementOperator )
		  , m_func( std::move( func ) )
		  , m_precedence( precedence ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Operator","precedence":{},"function":{}}})",
			  m_precedence,
			  ast::to_json( m_func ) );
		}

		[[nodiscard]] constexpr unsigned precedence( ) const noexcept {
			return m_precedence;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementOperatorPtr = daw::unique_ptr<ASTNodeStatementOperator>;
} // namespace daw::basically::ast
