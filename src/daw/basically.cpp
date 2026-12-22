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
#include "daw/basically/compile/emit.h"
#include "daw/basically/compile/evaluate.h"
#include "daw/basically/builtins.ipp"
#include "daw/basically/errors.h"
#include "basically_library_dirs.h"

#include <daw/daw_string_view.h>

#include <algorithm>
#include <charconv>
#include <chrono>

#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <string_view>

namespace {
	int usage( ) {
		std::cerr
		  << "Usage: basically [options] source.bas\n"
		     "  Compiles the program into an executable named after the source\n"
		     "Output:\n"
		     "  -o file             the file to write; - is standard output\n"
		     "  -c                  writes an object file, source.o\n"
		     "  -S                  writes assembly, source.s\n"
		     "  --emit-llvm         writes LLVM IR, source.ll\n"
		     "  --ast               prints the syntax tree as JSON\n"
		     "Code generation:\n"
		     "  -g                  debug information, to run the program in a\n"
		     "                      debugger such as gdb or lldb.  For a program\n"
		     "                      it is put in program.debug on Linux, and in\n"
		     "                      program.dSYM on macOS\n"
		     "  -gnosplit           with -g, keeps the debug information in the\n"
		     "                      program\n"
		     "  -O0 -O1 -O2 -O3 -Os -Oz\n"
		     "                      how much to optimize; the default is -O0\n"
		     "  --target=triple     the target, such as aarch64-linux-gnu; the default\n"
		     "                      is the machine the compiler runs on\n"
		     "  -march=cpu, -mcpu=cpu\n"
		     "                      the CPU, such as znver4; native is this machine's,\n"
		     "                      which is the default without --target when LLVM\n"
		     "                      knows it.  generic makes code for any CPU of the\n"
		     "                      target\n"
		     "  -mattr=features     target features, such as +avx2,-sse4.1\n"
		     "  --stack-limit=bytes the most bytes one variable can have on the stack;\n"
		     "                      more is a compile error.  The default is 65536,\n"
		     "                      and 0 is no limit\n"
		     "  --const-eval-limit=seconds\n"
		     "                      the longest working out one CONST while compiling\n"
		     "                      can take; more is a compile error.  The default\n"
		     "                      is 10\n"
		     "Linking:\n"
		     "  --linker=program    links with program; the default is cc\n"
		     "  -L dir              also searches dir for LIB libraries\n"
		     "Testing:\n"
		     "  --allow-reserved    lets the program use the names starting with __\n"
		     "                      that the prelude uses, to test them\n";
		return 2;
	}

	/// The default output file: the source's name without its directory or
	/// extension, then the extension of the kind of output
	[[nodiscard]] std::string default_output( std::string_view source,
	                                          daw::basically::compile::OutputKind kind ) {
		using daw::basically::compile::OutputKind;
		if( auto slash = source.find_last_of( '/' ); slash != std::string_view::npos ) {
			source.remove_prefix( slash + 1 );
		}
		if( auto dot = source.find_last_of( '.' ); dot != std::string_view::npos and dot > 0 ) {
			source = source.substr( 0, dot );
		}
		auto name = std::string( source );
		switch( kind ) {
		case OutputKind::Executable:
			return name;
		case OutputKind::Object:
			return name + ".o";
		case OutputKind::Assembly:
			return name + ".s";
		case OutputKind::IR:
			return name + ".ll";
		}
		return name;
	}
} // namespace

namespace {
	/// Writes an error or warning as compilers do: where it is, what it is, and
	/// the line of source with a mark under the column when it is known
	void report( std::string_view kind, std::string const &message,
	             daw::basically::impl::source_location const &where, char const *path,
	             std::string_view source ) {
		auto const file = where.prelude ? std::string_view( BASICALLY_PRELUDE_PATH ) : std::string_view( path );
		auto const text = where.prelude ? std::string_view( daw::basically::builtins::prelude_sv.data( ),
		                                                    daw::basically::builtins::prelude_sv.size( ) )
		                                : source;
		if( where.line == 0 ) {
			std::cerr << file << ": " << kind << ": " << message << '\n';
			return;
		}
		std::cerr << file << ':' << where.line;
		if( where.column != 0 ) {
			std::cerr << ':' << where.column;
		}
		std::cerr << ": " << kind << ": " << message << '\n';
		// The line itself
		auto start = std::size_t{ 0 };
		for( auto n = std::uint32_t{ 1 }; n < where.line and start != std::string_view::npos; ++n ) {
			start = text.find( '\n', start );
			start = start == std::string_view::npos ? start : start + 1;
		}
		if( start == std::string_view::npos or start >= text.size( ) ) {
			return;
		}
		auto line = text.substr( start, text.find( '\n', start ) - start );
		if( line.ends_with( '\r' ) ) {
			line.remove_suffix( 1 );
		}
		auto const number = std::to_string( where.line );
		std::cerr << ' ' << number << " | " << line << '\n';
		if( where.column != 0 and where.column <= line.size( ) + 1 ) {
			// Tabs are kept, so that the mark lines up however they are shown
			auto mark = std::string( );
			for( auto c : line.substr( 0, where.column - 1 ) ) {
				mark += c == '\t' ? '\t' : ' ';
			}
			std::cerr << ' ' << std::string( number.size( ), ' ' ) << " | " << mark << "^\n";
		}
	}
} // namespace

int main( int argc, char **argv ) {
	using daw::basically::compile::OptimizeLevel;
	using daw::basically::compile::OutputKind;
	bool show_ast = false;
	bool allow_reserved = false;
	bool object = false;
	bool assembly = false;
	bool ir = false;
	auto options = daw::basically::compile::emit_options( );
	auto compile_options = daw::basically::compile::compile_options( );
	auto const_eval_limit = std::chrono::seconds( 10 );
	char const *path = nullptr;
	auto value = []( std::string_view arg, std::string_view prefix ) {
		return std::string( arg.substr( prefix.size( ) ) );
	};
	for( int n = 1; n < argc; ++n ) {
		auto const arg = std::string_view( argv[n] );
		if( arg == "--ast" ) {
			show_ast = true;
		} else if( arg == "--allow-reserved" ) {
			allow_reserved = true;
		} else if( arg == "-g" ) {
			compile_options.debug = true;
			options.debug = true;
		} else if( arg == "-gnosplit" ) {
			options.split_debug = false;
		} else if( arg == "-c" ) {
			object = true;
		} else if( arg == "-S" ) {
			assembly = true;
		} else if( arg == "--emit-llvm" or arg == "-emit-llvm" ) {
			ir = true;
		} else if( arg == "-o" and n + 1 < argc ) {
			options.output = argv[++n];
		} else if( arg == "-O0" ) {
			options.optimize = OptimizeLevel::O0;
		} else if( arg == "-O1" ) {
			options.optimize = OptimizeLevel::O1;
		} else if( arg == "-O2" or arg == "-O" ) {
			options.optimize = OptimizeLevel::O2;
		} else if( arg == "-O3" ) {
			options.optimize = OptimizeLevel::O3;
		} else if( arg == "-Os" ) {
			options.optimize = OptimizeLevel::Os;
		} else if( arg == "-Oz" ) {
			options.optimize = OptimizeLevel::Oz;
		} else if( arg.starts_with( "--target=" ) ) {
			options.target = value( arg, "--target=" );
		} else if( arg.starts_with( "-march=" ) ) {
			options.cpu = value( arg, "-march=" );
		} else if( arg.starts_with( "-mcpu=" ) ) {
			options.cpu = value( arg, "-mcpu=" );
		} else if( arg.starts_with( "-mattr=" ) ) {
			options.features = value( arg, "-mattr=" );
		} else if( arg.starts_with( "--stack-limit=" ) ) {
			auto const text = value( arg, "--stack-limit=" );
			auto limit = std::uint64_t{ 0 };
			auto const [end, ec] = std::from_chars( text.data( ), text.data( ) + text.size( ), limit );
			if( ec != std::errc( ) or end != text.data( ) + text.size( ) ) {
				std::cerr << "basically: error: --stack-limit needs a number of bytes, not " << text << '\n';
				return 2;
			}
			compile_options.stack_limit = limit;
		} else if( arg.starts_with( "--const-eval-limit=" ) ) {
			auto const text = value( arg, "--const-eval-limit=" );
			auto limit = std::int64_t{ 0 };
			auto const [end, ec] = std::from_chars( text.data( ), text.data( ) + text.size( ), limit );
			if( ec != std::errc( ) or end != text.data( ) + text.size( ) or limit <= 0 ) {
				std::cerr << "basically: error: --const-eval-limit needs a number of seconds, not " << text << '\n';
				return 2;
			}
			const_eval_limit = std::chrono::seconds( limit );
		} else if( arg.starts_with( "--linker=" ) ) {
			options.linker = value( arg, "--linker=" );
		} else if( arg == "-L" and n + 1 < argc ) {
			options.library_dirs.emplace_back( argv[++n] );
		} else if( arg.starts_with( "-L" ) and arg.size( ) > 2 ) {
			options.library_dirs.push_back( value( arg, "-L" ) );
		} else if( path == nullptr and not arg.starts_with( "-" ) ) {
			path = argv[n];
		} else {
			std::cerr << "basically: error: unknown option " << arg << '\n';
			return usage( );
		}
	}
	if( path == nullptr ) {
		return usage( );
	}
	// As with clang, --emit-llvm writes IR whether or not -S or -c is given
	options.kind = ir ? OutputKind::IR : assembly ? OutputKind::Assembly
	             : object ? OutputKind::Object : OutputKind::Executable;
	if( options.output.empty( ) ) {
		options.output = default_output( path, options.kind );
	}
	auto file = std::ifstream( path );
	if( not file ) {
		std::cerr << "basically: error: cannot open " << path << '\n';
		return 1;
	}
	auto buffer = std::stringstream( );
	buffer << file.rdbuf( );
	auto const source = buffer.str( );

	try {
		auto lex_parts = daw::vector(
		  daw::basically::lexer::lex_iter( daw::string_view( source ) ),
		  daw::basically::lexer::lex_iter{ } );
		auto ast = daw::basically::parser::parse( lex_parts, allow_reserved );
		if( show_ast ) {
			std::cout << daw::basically::ast::to_json( ast ) << '\n';
			return 0;
		}
		if( not daw::basically::compile::target_layout( options, compile_options.triple,
		                                                compile_options.data_layout ) ) {
			return 1;
		}
		auto check_options = daw::basically::check::check_options( );
		daw::basically::compile::target_names( compile_options.triple, check_options.target_arch,
		                                       check_options.target_os );
		check_options.has_feature = daw::basically::compile::feature_test( options );
		check_options.evaluate = [&]( daw::basically::check::program const &prog,
		                              std::vector<daw::basically::ast::ASTNode const *> const &expressions ) {
			auto dirs = std::vector<std::string>( );
			auto const all = std::string_view( BASICALLY_LIBRARY_DIRS );
			for( std::size_t start = 0; start <= all.size( ); ) {
				auto const end = std::min( all.find( ';', start ), all.size( ) );
				if( end > start ) {
					dirs.emplace_back( all.substr( start, end - start ) );
				}
				start = end + 1;
			}
			return daw::basically::compile::evaluate( prog, expressions, dirs, const_eval_limit );
		};
		auto program = daw::basically::check::check_program( *ast, check_options );
		for( auto const &warning : program->warnings ) {
			report( "warning", warning.message, warning.where, path, source );
		}
		if( not program->main and options.kind == OutputKind::Executable ) {
			std::cerr << path << ": error: there is no Main, so this is a library.  Use -c, -S or "
			             "--emit-llvm\n";
			return 1;
		}
		compile_options.source_path = path;
		if( not daw::basically::compile::emit(
		      daw::basically::compile::compile( *program, compile_options ), options ) ) {
			return 1;
		}
	} catch( daw::basically::impl::compile_error const &e ) {
		report( "error", e.message, e.where, path, source );
		return 1;
	}
}
