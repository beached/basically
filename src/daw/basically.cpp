// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#define DAW_BASICALLY_CX_IMPL true

#include "daw/basically.ipp"

#include <daw/daw_string_view.h>

using namespace daw::string_view_literals;

constexpr daw::string_view test_basic = R"basic(
' This is a commment
# This is also a comment
REM comment again
ALIAS x = y
FUNCTION foo() AS Int64
	RETURN 42
ENDFUNCTION

FUNCTION main( )
	RETURN foo( )
ENDFUNCTION
)basic";

int main( ) {
	constexpr auto const lex_parts_data = daw::basically::lexer::lexer( test_basic );
	auto lex_parts = daw::contiguous_view( lex_parts_data );
	auto n = daw::basically::parser::parse( lex_parts );
	(void)n;
}
