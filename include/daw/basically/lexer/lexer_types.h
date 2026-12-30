// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_contiguous_view.h>
#include <daw/daw_iter_view.h>
#include <daw/daw_string_view.h>

#include <cstdint>
#include <string>
#include <utility>

namespace daw::basically {
	enum class LexTypes {
		Unknown,
		Alias,
		As,
		At,
		Block,
		Break,
		Cache,
		Case,
		Catch,
		Class,
		Comma,
		Const,
		Continue,
		Declare,
		Default,
		Dot,
		Else,
		ElseIf,
		EndBlock,
		EndClass,
		EndEnum,
		EndFunction,
		EndIf,
		EndLoop,
		EndOfFile,
		EndOfLine,
		EndOperator,
		EndScope,
		EndSwitch,
		EndTry,
		EndVariant,
		Enum,
		Equal,
		False,
		Finally,
		For,
		ForEach,
		Function,
		Identifier,
		If,
		In,
		Inf,
		Integer,
		/// $"..." is this, with the text as written, then a String that is its
		/// format, then an InterpolationHole and the tokens of each {...}, then
		/// an InterpolationEnd
		InterpolatedString,
		InterpolationEnd,
		InterpolationHole,
		Intrinsic,
		Is,
		LeftBracket,
		LeftCurlyBracket,
		LeftSquareBracket,
		Let,
		Lib,
		Loop,
		Mutable,
		Namespace,
		EndNamespace,
		NaN,
		Next,
		Number,
		Operator,
		OperatorPrecedence,
		Private,
		Public,
		ReadOnly,
		Repeat,
		Return,
		RightBracket,
		RightCurlyBracket,
		RightSquareBracket,
		StartOfFile,
		Step,
		String,
		Switch,
		TailReturn,
		Then,
		Throw,
		To,
		True,
		Try,
		Unsafe,
		Until,
		Var,
		Variant,
		WEnd,
		While,
	};

	struct LexValue {
		LexTypes type = LexTypes::Unknown;
		std::string part = { };
		/// The line it starts on, counting from 1.  Not part of its value
		std::uint32_t line = 0;
		/// The column it starts at, counting bytes from 1
		std::uint32_t column = 0;

		explicit LexValue( ) = default;

		explicit constexpr LexValue( LexTypes t, daw::string_view p ) noexcept
		  : type( t )
		  , part( p.data( ), p.size( ) ) {}

		explicit constexpr LexValue( LexTypes t, std::string p ) noexcept
		  : type( t )
		  , part( std::move( p ) ) {}

		constexpr bool operator==( LexValue const &rhs ) const {
			return type == rhs.type and part == rhs.part;
		}
		constexpr bool operator!=( LexValue const &rhs ) const {
			return not( *this == rhs );
		}
	};

	using lexer_range = daw::contiguous_view<LexValue>;

	namespace lexer {
		/// Characters that can start an identifier or keyword.  Bytes of 0x80 and
		/// above are the parts of UTF-8 encoded characters
		constexpr bool is_identifier_start( char c ) noexcept {
			return ( c >= 'A' and c <= 'Z' ) or ( c >= 'a' and c <= 'z' ) or
			       c == '_' or static_cast<unsigned char>( c ) >= 0x80U;
		}

		constexpr bool is_identifier_char( char c ) noexcept {
			return is_identifier_start( c ) or ( c >= '0' and c <= '9' );
		}

		/// Characters that make up operators, such as + or <=
		constexpr bool is_symbol_char( char c ) noexcept {
			if( c > ' ' and c < '0' ) {
				return true;
			}
			if( c > '9' and c < 'A' ) {
				return true;
			}
			if( c > 'Z' and c < 'a' ) {
				return c != '_';
			}
			if( c > 'z' and static_cast<unsigned char>( c ) < 127U ) {
				return true;
			}
			return false;
		}

		constexpr bool is_bracket( char c ) noexcept {
			return any_of<'(', ')', '[', ']', '{', '}'>( c );
		}

		/// Symbol characters that can be part of an operator.  Brackets,
		/// separators, quotes and line continuations are always tokens of their
		/// own
		constexpr bool is_operator_char( char c ) noexcept {
			return is_symbol_char( c ) and not is_bracket( c ) and
			       not any_of<',', '.', '"', '\'', '\\', '~'>( c );
		}
	} // namespace lexer
} // namespace daw::basically
