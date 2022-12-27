// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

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

template<std::size_t...Is>
constexpr std::array<daw::basically::LexValue, sizeof...(Is)> lexer( daw::string_view source, std::index_sequence<Is...> ) {
	using iter_t = daw::basically::lexer::lex_iter;
	auto first = iter_t( source );
	auto const f = [&]( auto const & ) {
		return *first++;
	};
	return { f( Is )... };
}

int main( ) {
	static constexpr auto sz = std::distance( daw::basically::lexer::lex_iter( test_basic ), daw::basically::lexer::lex_iter( ) );
	static constexpr auto lex_parts_data = lexer( test_basic, std::make_index_sequence<sz>{} );
	static constexpr auto lex_parts = daw::contiguous_view( lex_parts_data );
	auto n = daw::basically::parser::parse( lex_parts );
	(void)n;
}
