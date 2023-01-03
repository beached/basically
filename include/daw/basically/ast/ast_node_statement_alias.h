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

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeStatementAlias : ASTNode {
		std::string identifier;
		std::string aliased_to;

		explicit ASTNodeStatementAlias( daw::string_view lhs, daw::string_view rhs )
		  : identifier( lhs )
		  , aliased_to( rhs ) {
			daw_fail_if( identifier.empty( ), "Invalid identifier" );
			daw_fail_if( aliased_to.empty( ), "Invalid identifier" );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"alias","identifier":"{}","aliased_to":"{}"}})", identifier,
			  aliased_to );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementAliasPtr = daw::unique_ptr<ASTNodeStatementAlias>;
} // namespace daw::basically::ast
