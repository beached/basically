// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically.h"

#include <daw/daw_string_view.h>

using namespace daw::string_view_literals;

namespace daw::basically {
	constexpr std::array keyword_strings = {
	  "as"_sv,       //
	  "boolean"_sv,  //
	  "complex"_sv,  //
	  "currency"_sv, //
	  "data"_sv,     //
	  "dim"_sv,      //
	  "do"_sv,       //
	  "else"_sv,     //
	  "elseif"_sv,   //
	  "fn"_sv,       //
	  "for"_sv,      //
	  "gosub"_sv,    //
	  "goto"_sv,     //
	  "if"_sv,       //
	  "integer"_sv,  //
	  "let"_sv,      //
	  "loop"_sv,     //
	  "next"_sv,     //
	  "on"_sv,       //
	  "real"_sv,     //
	  "rem"_sv,      //
	  "repeat"_sv,   //
	  "restore"_sv,  //
	  "return"_sv,   //
	  "step"_sv,     //
	  "string"_sv,   //
	  "then"_sv,     //
	  "to"_sv,       //
	  "until"_sv,    //
	  "wend"_sv,     //
	  "while"_sv,    //
	};

	enum class keywords {
		As,
		Boolean,
		Complex,
		Currency,
		Data,
		Dim,
		Do,
		Else,
		ElseIf,
		Fn,
		For,
		GoSub,
		Goto,
		If,
		Integer,
		Let,
		Loop,
		Next,
		On,
		Real,
		Rem,
		Repeat,
		Restore,
		Return,
		Step,
		String,
		Then,
		To,
		Until,
		Wend,
		While,
	};
} // namespace daw::basically

int main( int, char** argv ) {
	auto n = daw::basically::parser::parse( argv[0] ) ;
	auto *v = n->generate_code();
	(void)v;
}
