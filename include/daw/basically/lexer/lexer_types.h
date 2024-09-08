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

namespace daw::basically {
	enum class LexTypes {
		Unknown,
		Alias,
		As,
		Block,
		Break,
		Catch,
		Class,
		Comma,
		Do,
		Dot,
		Else,
		ElseIf,
		EndBlock,
		EndClass,
		EndFunction,
		EndIf,
		EndLoop,
		EndOfFile,
		EndOfLine,
		EndOperator,
		EndTry,
		Equal,
		False,
		Finally,
		For,
		ForEach,
		Function,
		Identifier,
		If,
		Inf,
		Integer,
		LeftBracket,
		LeftCurlyBracket,
		LeftSquareBracket,
		Let,
		Loop,
		NaN,
		Next,
		Number,
		Operator,
		OperatorPrecedence,
		Return,
		RightBracket,
		RightCurlyBracket,
		RightSquareBracket,
		StartOfFile,
		Step,
		String,
		Then,
		To,
		True,
		Try,
		TypeOf,
		WEnd,
		While,
	};

	struct LexValue {
		LexTypes type = LexTypes::Unknown;
		std::string part = { };

		explicit LexValue( ) = default;

		explicit constexpr LexValue( LexTypes t, daw::string_view p ) noexcept
		  : type( t )
		  , part( p.data( ), p.size( ) ) {}

		bool operator==( LexValue const & ) const = default;
		bool operator!=( LexValue const & ) const = default;
	};

	using lexer_range = daw::contiguous_view<LexValue>;

	namespace lexer {
		constexpr bool is_symbol_char( char c ) noexcept {
			if( c > ' ' and c < '0' ) {
				return true;
			}
			if( c > '9' and c < 'A' ) {
				return true;
			}
			if( c > 'Z' and c < 'a' ) {
				return true;
			}
			if( c > 'z' and static_cast<unsigned char>( c ) < 127U ) {
				return true;
			}
			return false;
		}

		constexpr bool is_bracket( char c ) noexcept {
			return any_of<'(', ')', '[', ']', '{', '}'>( c );
		}

		constexpr bool is_symbol_not_bracket( char c ) noexcept {
			return is_symbol_char( c ) and not is_bracket( c );
		}
	} // namespace lexer
} // namespace daw::basically
