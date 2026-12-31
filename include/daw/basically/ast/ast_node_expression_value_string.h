// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <string>

#include "ast_node_expression_value.h"

#include <daw/daw_format_string_view.h>
#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <format>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueString : ASTNodeExpressionValue {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueString;
		}

		/// The literal's text, without its quotes and with its escapes as written
		std::string value;
		/// Its UTF-8 units, with the escapes replaced, and whether they are all
		/// ASCII without "\r\n".  Set by the checking pass
		std::string units{ };
		bool is_ascii = false;
		/// False when value is already the units, for text the compiler made,
		/// such as a String CONST built from others
		bool escaped = true;

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::String;
		}

		explicit constexpr ASTNodeExpressionValueString(
		  daw::string_view v ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueString )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueString(
		  daw::string_view v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValue( NodeKind::ValueString, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"String value","is_constant":{},"value":"{}"}})",
			  static_cast<bool>( m_is_constant ),
			  escaped ? value : json_escaped( value ) );
		}

		/// Text without escapes, as JSON has it.  Generic instantiations are keyed
		/// by to_json, so a raw \n and an escaped one must differ
		[[nodiscard]] static std::string json_escaped( std::string const &text ) {
			auto result = std::string( );
			for( char const c : text ) {
				if( c == '"' or c == '\\' ) {
					result += '\\';
					result += c;
				} else if( static_cast<unsigned char>( c ) < 0x20U ) {
					result += std::format( "\\u{:04X}", static_cast<unsigned>( c ) );
				} else {
					result += c;
				}
			}
			return result;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeExpressionValueString>( value );
			result->m_is_constant = m_is_constant;
			result->escaped = escaped;
			return result;
		}
	};

	using ASTNodeExpressionValueStringPtr =
	  daw::unique_ptr<ASTNodeExpressionValueString>;
} // namespace daw::basically::ast