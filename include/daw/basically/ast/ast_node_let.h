// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "../ast.h"

namespace daw::basically::ast {
	struct ASTNodeLet : ASTNode {
		daw::string_view identifier;
		ASTNodeExpressionPtr rhs;

		explicit constexpr ASTNodeLet( daw::string_view ident,
		                               ASTNodeExpressionPtr rhs_expression )
		  : identifier( ident )
		  , rhs( std::move( rhs_expression ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"let statement","identifier":"{}","rhs":{}}})",
			  static_cast<std::string_view>( identifier ), ast::to_json( rhs ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};

	using ASTNodeLetPtr = daw::unique_ptr<ASTNodeLet>;
} // namespace daw::basically::ast
