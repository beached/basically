// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/generate_code_state.h"

#include <daw/daw_string_view.h>

using namespace daw::string_view_literals;

constexpr daw::string_view test_basic = R"basic(
' This is a comment
REM comment again

FUNCTION foo( i AS Int32, x AS Int32 ) AS Int64
	VAR e = i**-x
	RETURN e+i+x*-42
ENDFUNCTION

FUNCTION main( )
	VAR x = 2
	WHILE x > 0
		x = x - 1
	WEND
	VAR result = x
	FOR n = 0 to 9
		result = foo( ) * result
	NEXT
  VAR n = 0
  WHILE n < 9
		result = foo( ) * result
		n = n + 1
	WEND
	RETURN result + x * foo( ) * 2
ENDFUNCTION
)basic";

int main( ) {
	auto lex_parts = daw::vector( daw::basically::lexer::lex_iter( test_basic ),
	                              daw::basically::lexer::lex_iter{ } );
	auto ast = daw::basically::parser::parse( lex_parts );
	auto ast_json = daw::basically::ast::to_json( ast );
	std::cout << ast_json << '\n';

	daw::basically::compile::compile( ast );
	std::cout << "Done\n";
}
