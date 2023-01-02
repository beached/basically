// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically.ipp"
#include "daw/basically/compile.h"

#include <daw/daw_string_view.h>

using namespace daw::string_view_literals;

constexpr daw::string_view test_basic = R"basic(
' This is a comment
REM comment again

FUNCTION foo( i, x ) AS Int64
	RETURN i+x*-42
ENDFUNCTION

FUNCTION main( )
	RETURN foo( )
ENDFUNCTION
)basic";

#define AS_ARRAY( f, l )                                 \
	[&]<std::size_t... Is>( std::index_sequence<Is...> ) { \
		auto first = f;                                      \
		return std::array{ ( [&]( auto ) {                   \
			return *first++;                                   \
		}( Is ) )... };                                      \
	}( std::make_index_sequence<static_cast<std::size_t>(  \
	     std::distance( f, l ) )>{ } )

#define AS_ARRAY2( ... )                                    \
	[&]<std::size_t... Is>( std::index_sequence<Is...> ) {    \
		auto DAW_AS_ARRAY_C = ( __VA_ARGS__ );                  \
		auto DAW_AS_ARRAY_FIRST = std::begin( DAW_AS_ARRAY_C ); \
		return std::array{ [&]( auto ) {                        \
			return *DAW_AS_ARRAY_FIRST++;                         \
		}( Is )... };                                           \
	}( std::make_index_sequence<static_cast<std::size_t>(     \
	     std::size( __VA_ARGS__ ) )>{ } )

int main( ) {
	/*
	static constexpr auto lex_parts =
	  AS_ARRAY( daw::basically::lexer::lex_iter( test_basic ),
	            daw::basically::lexer::lex_iter{ } );
	*/
	auto lex_parts = daw::vector( daw::basically::lexer::lex_iter( test_basic ),
	                              daw::basically::lexer::lex_iter{ } );

	auto ast = daw::basically::parser::parse( lex_parts );
	auto ast_json = ast->to_json( );
	std::cout << ast_json << '\n';
	std::cout << "Done\n";
}
