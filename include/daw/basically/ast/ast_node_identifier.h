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

namespace daw::basically::ast {
	struct ASTNodeIdentifier : ASTNodeExpression {
		daw::string_view identifier_name;

		explicit constexpr ASTNodeIdentifier( daw::string_view name ) noexcept
		  : identifier_name( name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Named Value","identifier":"{}"}})",
			                    static_cast<std::string_view>( identifier_name ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
} // namespace daw::basically::ast
