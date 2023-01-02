// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_literal.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeLiteralString : ASTNodeLiteral {
		daw::string_view value;

		explicit constexpr ASTNodeLiteralString( daw::string_view v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"String literal","value":"{}"}})",
			                    static_cast<std::string_view>( value ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};

	using ASTNodeLiteralStringPtr = daw::unique_ptr<ASTNodeLiteralString>;
} // namespace daw::basically::ast