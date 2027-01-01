// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_value.h"
#include "daw/basically/numeric_suffix.h"

#include <daw/daw_formatters.h>
#include <daw/daw_unique_ptr.h>

#include <format>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueFloat : ASTNodeExpressionValue {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueFloat;
		}

		double value;
		/// None, F32 or F64
		NumericSuffix suffix = NumericSuffix::None;

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::FloatingPoint;
		}

		explicit constexpr ASTNodeExpressionValueFloat( double v ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueFloat )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueFloat(
		  double v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueFloat, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"float value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result =
			  daw::make_unique<ASTNodeExpressionValueFloat>( value, m_is_constant );
			result->suffix = suffix;
			return result;
		}
	};

	using ASTNodeExpressionValueRealPtr =
	  daw::unique_ptr<ASTNodeExpressionValueFloat>;
} // namespace daw::basically::ast