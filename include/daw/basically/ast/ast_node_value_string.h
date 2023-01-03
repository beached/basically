// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_value.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeValueString : ASTNodeValue {
		daw::string_view value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueString( daw::string_view v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueString( daw::string_view v,
		                                       IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"String value","is_constant":{},"value":"{}"}})",
			  static_cast<bool>( is_constant ),
			  static_cast<std::string_view>( value ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};

	using ASTNodeValueStringPtr = daw::unique_ptr<ASTNodeValueString>;
} // namespace daw::basically::ast