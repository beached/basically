// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically.h"
#include "daw/basically/check.h"
#include "daw/basically/compile.h"

#include <daw/daw_string_view.h>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {
	int usage( ) {
		std::cerr << "Usage: basically [--ast] [--allow-reserved] source.bas\n"
		             "  Prints the LLVM IR for the program, or with --ast its "
		             "syntax tree as JSON\n"
		             "  --allow-reserved lets the program use the names starting "
		             "with __ that the prelude uses, to test them\n";
		return 2;
	}
} // namespace

int main( int argc, char **argv ) {
	bool show_ast = false;
	bool allow_reserved = false;
	char const *path = nullptr;
	for( int n = 1; n < argc; ++n ) {
		auto const arg = std::string_view( argv[n] );
		if( arg == "--ast" ) {
			show_ast = true;
		} else if( arg == "--allow-reserved" ) {
			allow_reserved = true;
		} else if( path == nullptr and not arg.starts_with( "-" ) ) {
			path = argv[n];
		} else {
			return usage( );
		}
	}
	if( path == nullptr ) {
		return usage( );
	}
	auto file = std::ifstream( path );
	if( not file ) {
		std::cerr << "Error: cannot open " << path << '\n';
		return 1;
	}
	auto buffer = std::stringstream( );
	buffer << file.rdbuf( );
	auto const source = buffer.str( );

	auto lex_parts = daw::vector(
	  daw::basically::lexer::lex_iter( daw::string_view( source ) ),
	  daw::basically::lexer::lex_iter{ } );
	auto ast = daw::basically::parser::parse( lex_parts, allow_reserved );
	if( show_ast ) {
		std::cout << daw::basically::ast::to_json( ast ) << '\n';
		return 0;
	}
	auto program = daw::basically::check::check_program( *ast );
	for( auto const &warning : program->warnings ) {
		std::cerr << "Warning: " << warning << '\n';
	}
	if( not program->main ) {
		std::cerr << "Note: there is no Main, so this is a library.  Library output "
		             "is not implemented yet; the IR of its functions is printed\n";
	}
	std::cout << daw::basically::compile::compile( *program );
}
