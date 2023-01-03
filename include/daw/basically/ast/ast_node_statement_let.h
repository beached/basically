// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <fmt/format.h>

namespace daw::basically::ast {
	struct ASTNodeStatementLet : ASTNode {
		daw::string_view identifier;
		ASTNodeExpressionPtr rhs;

		explicit constexpr ASTNodeStatementLet(
		  daw::string_view ident, ASTNodeExpressionPtr rhs_expression )
		  : identifier( ident )
		  , rhs( std::move( rhs_expression ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"let statement","identifier":"{}","rhs":{}}})",
			  static_cast<std::string_view>( identifier ), ast::to_json( rhs ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementLetPtr = daw::unique_ptr<ASTNodeStatementLet>;
} // namespace daw::basically::ast
