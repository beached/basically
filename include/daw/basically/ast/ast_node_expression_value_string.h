// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_value.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueString : ASTNodeExpressionValue {
		daw::string_view value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::String;
		}

		explicit constexpr ASTNodeExpressionValueString(
		  daw::string_view v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueString(
		  daw::string_view v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"String value","is_constant":{},"value":"{}"}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeExpressionValueStringPtr =
	  daw::unique_ptr<ASTNodeExpressionValueString>;
} // namespace daw::basically::ast