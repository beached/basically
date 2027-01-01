// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_value.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueBoolean : ASTNodeExpressionValue {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueBoolean;
		}

		bool value;

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::Bool;
		}

		explicit constexpr ASTNodeExpressionValueBoolean( bool v ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueBoolean )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueBoolean(
		  bool v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueBoolean, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Bool value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionValueBoolean>( value,
			                                                        m_is_constant );
		}
	};

	using ASTNodeExpressionValueBooleanPtr =
	  daw::unique_ptr<ASTNodeExpressionValueBoolean>;
} // namespace daw::basically::ast