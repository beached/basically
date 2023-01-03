// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_value.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeValueBoolean : ASTNodeValue {
		bool value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueBoolean( bool v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueBoolean( bool v, IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Bool value","is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};

	using ASTNodeValueBooleanPtr = daw::unique_ptr<ASTNodeValueBoolean>;
} // namespace daw::basically::ast