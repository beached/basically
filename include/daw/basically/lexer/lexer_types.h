// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>

namespace daw::basically {
	enum class LexTypes {
		Unknown,
		Alias,
		As,
		Catch,
		CharRange,
		Class,
		Comma,
		Do,
		Dot,
		EndClass,
		EndFunction,
		EndIf,
		EndOfFile,
		EndOfLine,
		EndOperator,
		EndTry,
		Equal,
		Finally,
		For,
		ForEach,
		Function,
		If,
		LeftBracket,
		LeftCurlyBracket,
		LeftSquareBracket,
		Let,
		Next,
		Number,
		Operator,
		Return,
		RightBracket,
		RightCurlyBracket,
		RightSquareBracket,
		String,
		Then,
		Try,
		While,
	};

	struct LexValue {
		LexTypes type{ };
		daw::string_view part{ };

		LexValue( ) = default;

		constexpr LexValue( LexTypes t, daw::string_view p ) noexcept
		  : type( t )
		  , part( p ) {}

		bool operator==( LexValue const & ) const = default;
		bool operator!=( LexValue const & ) const = default;
	};

	using lexer_range = daw::contiguous_view<LexValue const>;

} // namespace daw::basically
