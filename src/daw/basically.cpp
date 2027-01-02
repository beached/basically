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
#include "daw/basically/compile/install.h"
#include "daw/basically/errors.h"
#include "daw/basically/sources.h"
#include "daw/basically/unicode_text.h"

#include <daw/daw_string_view.h>
#include <llvm/ADT/SmallString.h>
#include <llvm/Support/ConvertUTF.h>
#include <llvm/Support/FileSystem.h>
#include <llvm/TargetParser/Host.h>
#include <llvm/TargetParser/Triple.h>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <filesystem>
#include <format>
#include <fstream>
#include <system_error>

#include <iostream>
#include <optional>
#include <set>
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
		     "  --shared            links a shared library (libsource.so / .dylib "
		     "/ .dll)\n"
		     "  --static            archives a static library (libsource.a)\n"
		     "  --emit-header[=file]\n"
		     "                      writes a C header for EXPORTed types and "
		     "functions\n"
		     "  -c                  writes an object file, source.o\n"
		     "  -S                  writes assembly, source.s\n"
		     "  -fasm=att, -fasm=intel\n"
		     "                      the syntax of the assembly -S writes for x86; "
		     "the\n"
		     "                      default is att\n"
		     "  -fverbose-asm, -fno-verbose-asm\n"
		     "                      adds comments to the assembly -S writes; the "
		     "default\n"
		     "                      is -fno-verbose-asm\n"
		     "  --emit-llvm         writes LLVM IR, source.ll\n"
		     "  --ast               prints the syntax tree as JSON\n"
		     "  --check             writes nothing, and only reports what is "
		     "wrong,\n"
		     "                      carrying on after an error to find those of "
		     "the\n"
		     "                      other functions\n"
		     "  --check=json        --check, writing what is wrong to standard "
		     "output\n"
		     "                      as JSON\n"
		     "  --complete=line:column\n"
		     "                      writes, as JSON, the names that can be typed "
		     "at\n"
		     "                      the line and column of the source, or of\n"
		     "                      --stdin-file\n"
		     "  --stdin-file=path   with --check, reads the text of path, one of "
		     "the\n"
		     "                      program's files, from standard input, such as\n"
		     "                      what an editor has not saved\n"
		     "  -MD                 also writes the files the output is made from, "
		     "as\n"
		     "                      a makefile rule, for make and ninja.  It is "
		     "put\n"
		     "                      beside the output, with the extension .d\n"
		     "  -MF file            with -MD, the file to write the rule to\n"
		     "  -MT name            with -MD, the target of the rule; the default "
		     "is\n"
		     "                      the output\n"
		     "Code generation:\n"
		     "  -g                  debug information, to run the program in a\n"
		     "                      debugger such as gdb or lldb.  For a program\n"
		     "                      it is put in program.debug on Linux, and in\n"
		     "                      program.dSYM on macOS\n"
		     "  -gnosplit           with -g, keeps the debug information in the\n"
		     "                      program\n"
		     "  -O0 -O1 -O2 -O3 -Os -Oz\n"
		     "                      how much to optimize; the default is -O0\n"
		     "  -fno-inline         prevents inlining of user functions\n"
		     "  -fstack-clash-protection, -fno-stack-clash-protection\n"
		     "                      whether a function with a large frame touches "
		     "each\n"
		     "                      page of it, so that running out of stack "
		     "cannot\n"
		     "                      write past the guard page into other memory; "
		     "the\n"
		     "                      default is to\n"
		     "  -fstack-protector-strong, -fno-stack-protector\n"
		     "                      whether a function with local arrays checks "
		     "on\n"
		     "                      return that its return address was not "
		     "written\n"
		     "                      over; the default is not to\n"
		     "  -fhardened, -fno-hardened\n"
		     "                      turns both of the above and --check-std-post "
		     "on,\n"
		     "                      or off.  The last option given for a check is "
		     "the\n"
		     "                      one used\n"
		     "  -ftrapv, -fwrapv    whether integer arithmetic that overflows "
		     "stops the\n"
		     "                      program or wraps; the default is to stop it "
		     "with\n"
		     "                      -O0 and to wrap otherwise.  -fno-trapv is "
		     "-fwrapv\n"
		     "  --check-std-post, --no-check-std-post\n"
		     "                      whether post conditions in prelude/std "
		     "functions\n"
		     "                      are checked inside the callee; the default is "
		     "to\n"
		     "                      check with -O0 and assume-only otherwise.  It "
		     "is\n"
		     "                      what std.target.is_debug is\n"
		     "  --target=triple     the target, such as aarch64-linux-gnu; the "
		     "default\n"
		     "                      is the machine the compiler runs on\n"
		     "  -march=cpu, -mcpu=cpu\n"
		     "                      the CPU, such as znver4; native is this "
		     "machine's,\n"
		     "                      which is the default without --target when "
		     "LLVM\n"
		     "                      knows it.  generic makes code for any CPU of "
		     "the\n"
		     "                      target\n"
		     "  -mattr=features     target features, such as +avx2,-sse4.1\n"
		     "  --no-trap-messages  a precondition violation stops the program "
		     "without\n"
		     "                      printing what it was and where, for smaller "
		     "programs\n"
		     "  --warn-spills[=loops|all]\n"
		     "                      warns when LLVM's register allocator spills "
		     "registers\n"
		     "                      (default: loops; requires -O1 or higher)\n"
		     "  --stack-limit=bytes the most bytes one variable can have on the "
		     "stack;\n"
		     "                      more is a compile error.  The default is "
		     "65536,\n"
		     "                      and 0 is no limit\n"
		     "  --const-eval-limit=seconds\n"
		     "                      the longest working out one const while "
		     "compiling\n"
		     "                      can take; more is a compile error.  The "
		     "default\n"
		     "                      is 10\n"
		     "Libraries:\n"
		     "  -I dir              also searches dir for libraries to import\n"
		     "  --std-dir dir       reads the prelude and the std libraries from "
		     "dir/prelude\n"
		     "                      and dir/std, instead of those that come with "
		     "the\n"
		     "                      compiler\n"
		     "  --embed-dir dir     also searches dir for std.compile.read_file\n"
		     "  --embed-no-absolute rejects absolute paths in "
		     "std.compile.read_file\n"
		     "Linking:\n"
		     "  --linker=program    links with program; the default is cc, or "
		     "clang with\n"
		     "                      --sanitize\n"
		     "  --sanitize=address|thread\n"
		     "                      checks the program as it runs with "
		     "AddressSanitizer\n"
		     "                      or ThreadSanitizer\n"
		     "  -L dir              also searches dir for lib libraries\n"
		     "  -l name             also links with a library\n"
		     "  -Wl,args, -Xlinker arg\n"
		     "                      passes arguments to the linker, as with cc\n"
		     "  --shared-runtime    uses the shared utf8proc and runtime libraries "
		     "that\n"
		     "                      come with the compiler, instead of putting "
		     "what is\n"
		     "                      needed of them in the program\n"
		     "Testing:\n"
		     "  --allow-reserved    lets the program use the names starting with "
		     "__\n"
		     "                      that the prelude uses, to test them\n";
		return 2;
	}

	/// A path as it is written in a makefile rule
	[[nodiscard]] std::string make_escaped( std::string_view path ) {
		auto result = std::string( );
		for( auto const c : path ) {
			if( c == ' ' or c == '#' ) {
				result += '\\';
			} else if( c == '$' ) {
				result += '$';
			}
			result += c;
		}
		return result;
	}

	/// The files that what is compiled is made from, other than those that are
	/// part of the compiler.  A directory of source files is one too, so that a
	/// file added to it is noticed
	[[nodiscard]] std::vector<std::string>
	dependencies_of( daw::basically::sources const &files,
	                 daw::basically::check::program const &program ) {
		auto result = std::vector<std::string>( );
		for( auto const &unit : files.units ) {
			if( unit.is_system ) {
				continue;
			}
			if( auto error = std::error_code( );
			    std::filesystem::is_directory( unit.path, error ) ) {
				result.push_back( unit.path );
			}
			for( auto const file : unit.files ) {
				result.push_back( files.file( file ).path );
			}
		}
		for( auto const &embedded : program.embedded_files ) {
			result.push_back( embedded.path );
		}
		// A file can be embedded more than once
		auto seen = std::set<std::string>( );
		std::erase_if( result, [&]( std::string const &path ) {
			return not seen.insert( path ).second;
		} );
		return result;
	}

	[[nodiscard]] bool
	write_dependencies( std::string const &depfile, std::string_view target,
	                    std::vector<std::string> const &dependencies ) {
		auto out = std::ofstream( depfile, std::ios::binary | std::ios::trunc );
		out << make_escaped( target ) << ':';
		for( auto const &dependency : dependencies ) {
			out << " \\\n  " << make_escaped( dependency );
		}
		out << '\n';
		out.close( );
		if( not out ) {
			std::cerr << "basically: error: cannot write " << depfile << '\n';
			return false;
		}
		return true;
	}

	/// The default output file: the source's name without its directory or
	/// extension, then the extension of the kind of output
	[[nodiscard]] std::string
	default_output( std::string_view source,
	                daw::basically::compile::OutputKind kind,
	                std::string const &target = { } ) {
		using daw::basically::compile::OutputKind;
		while( source.size( ) > 1 and source.ends_with( '/' ) ) {
			source.remove_suffix( 1 );
		}
		if( auto slash = source.find_last_of( '/' );
		    slash != std::string_view::npos ) {
			source.remove_prefix( slash + 1 );
		}
		if( auto dot = source.find_last_of( '.' );
		    dot != std::string_view::npos and dot > 0 ) {
			source = source.substr( 0, dot );
		}
		auto name = std::string( source );
		switch( kind ) {
		case OutputKind::Executable:
			return name;
		case OutputKind::SharedLibrary: {
			auto const triple =
			  llvm::Triple( target.empty( ) ? llvm::sys::getDefaultTargetTriple( )
			                                : llvm::Triple::normalize( target ) );
			if( triple.isOSDarwin( ) ) {
				return "lib" + name + ".dylib";
			}
			if( triple.isOSWindows( ) ) {
				return name + ".dll";
			}
			return "lib" + name + ".so";
		}
		case OutputKind::StaticLibrary:
			return "lib" + name + ".a";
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
	/// The text of a line of source, counting from 1, or nothing past the end
	std::string_view source_line( std::string_view text, std::uint32_t line ) {
		auto start = std::size_t{ 0 };
		for( auto n = std::uint32_t{ 1 };
		     n < line and start != std::string_view::npos;
		     ++n ) {
			start = text.find( '\n', start );
			start = start == std::string_view::npos ? start : start + 1;
		}
		if( start == std::string_view::npos or start >= text.size( ) ) {
			return { };
		}
		auto result = text.substr( start, text.find( '\n', start ) - start );
		if( result.ends_with( '\r' ) ) {
			result.remove_suffix( 1 );
		}
		return result;
	}

	/// A JSON string holding text.  A byte that is not part of UTF-8, as a path
	/// can have, becomes U+FFFD
	std::string json_string( std::string_view text ) {
		auto result = std::string( "\"" );
		for( std::size_t n = 0; n < text.size( ); ) {
			auto const c = static_cast<unsigned char>( text[n] );
			if( c >= 0x80U ) {
				auto code_point = llvm::UTF32{ };
				auto const *first =
				  reinterpret_cast<llvm::UTF8 const *>( text.data( ) + n );
				auto const *const start = first;
				auto const *const last =
				  reinterpret_cast<llvm::UTF8 const *>( text.data( ) + text.size( ) );
				if( llvm::convertUTF8Sequence(
				      &first, last, &code_point, llvm::strictConversion ) ==
				    llvm::conversionOK ) {
					auto const size = static_cast<std::size_t>( first - start );
					result += text.substr( n, size );
					n += size;
				} else {
					result += "\\ufffd";
					++n;
				}
				continue;
			}
			if( c == '"' or c == '\\' ) {
				result += '\\';
				result += static_cast<char>( c );
			} else if( c < 0x20U ) {
				result += std::format( "\\u{:04x}", static_cast<unsigned>( c ) );
			} else {
				result += static_cast<char>( c );
			}
			++n;
		}
		result += '"';
		return result;
	}

	/// With --check=json, the errors and warnings, each as a JSON object, to be
	/// written as one document at the end
	std::optional<std::vector<std::string>> json_diagnostics{ };

	/// The members that say where something is.  A line or column of 0 is not
	/// known
	std::string json_place( daw::basically::impl::source_location const &where,
	                        daw::basically::sources const &files ) {
		return std::format( "\"file\":{},\"line\":{},\"column\":{}",
		                    json_string( files.file( where.file ).path ),
		                    where.line,
		                    where.column );
	}

	/// For --complete, whose document is written in place of the diagnostics
	std::optional<daw::basically::check::completion_request> completions{ };
	std::vector<std::string> aliases{ };

	/// The text with what is being typed at line and column replaced by an
	/// expression of the marker, after what it is a member of.  There is none
	/// where there is nothing to list, such as in a string or a comment.  A line
	/// that begins a block has two, for when its end is there and is not.  The
	/// column counts bytes from 1
	std::vector<std::string> mark_completion( std::string_view text,
	                                          std::size_t line,
	                                          std::size_t column,
	                                          std::string_view marker ) {
		auto start = std::size_t{ 0 };
		for( std::size_t n = 1; n < line; ++n ) {
			start = text.find( '\n', start );
			if( start == std::string_view::npos ) {
				return { };
			}
			++start;
		}
		auto const end = std::min( text.find( '\n', start ), text.size( ) );
		auto const whole = text.substr( start, end - start );
		if( column == 0 or column - 1 > whole.size( ) ) {
			return { };
		}
		auto const before = whole.substr( 0, column - 1 );
		// Whether the cursor is in a string or a comment.  The braces of a $"..."
		// hold code
		auto in_string = false;
		auto interpolated = false;
		auto depth = 0;
		for( std::size_t n = 0; n < before.size( ); ++n ) {
			auto const c = before[n];
			if( in_string and depth == 0 ) {
				if( c == '\\' ) {
					++n;
				} else if( c == '"' ) {
					in_string = false;
				} else if( interpolated and c == '{' ) {
					depth = 1;
				}
			} else if( depth > 0 and ( c == '{' or c == '}' ) ) {
				depth += c == '{' ? 1 : -1;
			} else if( c == '"' ) {
				in_string = true;
				interpolated = n > 0 and before[n - 1] == '$';
			} else if( c == '\'' ) {
				return { };
			}
		}
		if( in_string and depth == 0 ) {
			return { };
		}
		auto const is_word = []( char c ) {
			auto const u = static_cast<unsigned char>( c );
			return std::isalnum( u ) != 0 or c == '_' or u >= 0x80U;
		};
		auto word = before.size( );
		while( word > 0 and is_word( before[word - 1] ) ) {
			--word;
		}
		// Back over what it is a member of: names, calls, indexes and strings
		auto first = word;
		while( first > 0 and before[first - 1] == '.' ) {
			--first;
			while( first > 0 ) {
				auto const c = before[first - 1];
				if( is_word( c ) ) {
					--first;
				} else if( c == ')' or c == ']' ) {
					auto open = 0;
					while( first > 0 ) {
						auto const b = before[--first];
						open += ( b == ')' or b == ']' ) ? 1 : 0;
						open -= ( b == '(' or b == '[' ) ? 1 : 0;
						if( open == 0 ) {
							break;
						}
					}
				} else if( c == '"' ) {
					--first;
					while( first > 0 and before[--first] != '"' ) {}
				} else {
					break;
				}
			}
		}
		auto const expression =
		  std::format( "{}{}", before.substr( first, word - first ), marker );
		auto const indent =
		  whole.substr( 0, std::min( whole.find_first_not_of( " \t" ), first ) );
		auto keyword = before.substr( indent.size( ) );
		keyword = keyword.substr(
		  0, std::min( keyword.find_first_of( " \t" ), keyword.size( ) ) );
		auto lower = std::string( keyword );
		for( auto &c : lower ) {
			c = static_cast<char>( std::tolower( static_cast<unsigned char>( c ) ) );
		}
		auto const with = [&]( std::string const &replacement ) {
			return std::format(
			  "{}{}{}", text.substr( 0, start ), replacement, text.substr( end ) );
		};
		auto const statement = std::format( "{}_ = {}", indent, expression );
		// A line that begins a block still has to, so that its end has one
		auto replacement = std::string( );
		if( lower == "if" or lower == "elseif" ) {
			replacement = std::format( "{}{} {} then", indent, lower, expression );
		} else if( lower == "while" or lower == "switch" ) {
			replacement = std::format( "{}{} {}", indent, lower, expression );
		} else if( lower == "foreach" and first > 0 ) {
			replacement =
			  std::format( "{}{}", before.substr( 0, first ), expression );
		} else if( lower == "function" or lower == "class" or lower == "import" ) {
			return { };
		} else {
			return { with( statement ) };
		}
		return { with( replacement ), with( statement ) };
	}

	/// The names that ALIAS lines of the text give, which for a namespace are
	/// only known while parsing
	std::vector<std::string> alias_names( std::string_view text ) {
		auto result = std::vector<std::string>( );
		auto lines = std::istringstream( std::string( text ) );
		for( auto line = std::string( ); std::getline( lines, line ); ) {
			auto words = std::istringstream( line );
			auto keyword = std::string( );
			auto name = std::string( );
			auto equals = std::string( );
			if( words >> keyword >> name >> equals and keyword == "alias" and
			    equals == "=" ) {
				result.push_back( std::move( name ) );
			}
		}
		return result;
	}

	/// When line of the text is an IMPORT: what of it comes before column, and
	/// the text without the line
	struct import_line {
		std::string typed;
		std::string without;
	};
	std::optional<import_line>
	importing_at( std::string_view text, std::size_t line, std::size_t column ) {
		auto start = std::size_t{ 0 };
		for( std::size_t n = 1; n < line; ++n ) {
			start = text.find( '\n', start );
			if( start == std::string_view::npos ) {
				return std::nullopt;
			}
			++start;
		}
		auto const end = std::min( text.find( '\n', start ), text.size( ) );
		auto before = text.substr( start, end - start ).substr( 0, column - 1 );
		before.remove_prefix(
		  std::min( before.find_first_not_of( " \t" ), before.size( ) ) );
		if( not before.starts_with( "import " ) ) {
			return std::nullopt;
		}
		before.remove_prefix( before.find_first_not_of( ' ', 6 ) ==
		                          std::string_view::npos
		                        ? before.size( )
														: before.find_first_not_of( ' ', 6 ) );
		return import_line{
		  std::string( before ),
		  std::format( "{}{}", text.substr( 0, start ), text.substr( end ) ) };
	}

	/// Writes the document when it goes out of scope, however checking ends
	struct json_document {
		json_document( ) {}
		json_document( json_document const & ) = delete;
		json_document &operator=( json_document const & ) = delete;
		~json_document( ) {
			if( completions ) {
				if( completions->bare ) {
					for( auto const &name : aliases ) {
						if( std::ranges::none_of( completions->items,
						                          [&]( auto const &item ) {
							                          return item.name == name;
						                          } ) ) {
							completions->items.push_back( { name, "module", { } } );
						}
					}
				}
				std::cout << "{\"completions\":[";
				auto separator = std::string_view( );
				for( auto const &item : completions->items ) {
					std::cout << separator
					          << std::format(
					               "{{\"label\":{},\"kind\":{},\"detail\":{}}}",
					               json_string( item.name ),
					               json_string( item.kind ),
					               json_string( item.detail ) );
					separator = ",";
				}
				std::cout << "]}\n";
				return;
			}
			if( not json_diagnostics ) {
				return;
			}
			std::cout << "{\"diagnostics\":[";
			auto separator = std::string_view( );
			for( auto const &diagnostic : *json_diagnostics ) {
				std::cout << separator << diagnostic;
				separator = ",";
			}
			std::cout << "]}\n";
		}
	};

	void print_notes( std::vector<daw::basically::impl::error_note> const &notes,
	                  daw::basically::sources const &files ) {
		for( auto const &note : notes ) {
			if( note.where.line == 0 ) {
				std::cerr << "  " << note.text << '\n';
				continue;
			}
			auto const &source = files.file( note.where.file );
			auto line = source_line( source.text, note.where.line );
			auto const first = line.find_first_not_of( " \t" );
			line = first == std::string_view::npos ? std::string_view( )
			                                       : line.substr( first );
			std::cerr << "    " << source.path << ':' << note.where.line << "   "
			          << daw::basically::unicode::shown( line );
			if( not note.text.empty( ) ) {
				std::cerr << "    ' " << note.text;
			}
			std::cerr << '\n';
		}
	}

	void report( std::string_view kind, std::string const &message,
	             daw::basically::impl::source_location const &where,
	        daw::basically::sources const &files,
	        std::vector<daw::basically::impl::error_note> const &notes = { } ) {
		if( json_diagnostics ) {
			auto entry =
			  std::format( "{{{},\"severity\":{},\"message\":{},\"notes\":[",
				             json_place( where, files ),
				             json_string( kind ),
				             json_string( message ) );
			auto separator = std::string_view( );
			for( auto const &note : notes ) {
				entry += std::format( "{}{{{},\"message\":{}}}",
				                      separator,
				                      json_place( note.where, files ),
				                      json_string( note.text ) );
				separator = ",";
			}
			json_diagnostics->push_back( entry + "]}" );
			return;
		}
		auto const &source = files.file( where.file );
		auto const &file = source.path;
		auto const text = std::string_view( source.text );
		if( where.line == 0 ) {
			std::cerr << file << ": " << kind << ": " << message << '\n';
			print_notes( notes, files );
			return;
		}
		std::cerr << file << ':' << where.line;
		if( where.column != 0 ) {
			std::cerr << ':' << where.column;
		}
		std::cerr << ": " << kind << ": " << message << '\n';
		// The line itself
		auto start = std::size_t{ 0 };
		for( auto n = std::uint32_t{ 1 };
		     n < where.line and start != std::string_view::npos;
		     ++n ) {
			start = text.find( '\n', start );
			start = start == std::string_view::npos ? start : start + 1;
		}
		if( start == std::string_view::npos or start >= text.size( ) ) {
			print_notes( notes, files );
			return;
		}
		auto line = text.substr( start, text.find( '\n', start ) - start );
		if( line.ends_with( '\r' ) ) {
			line.remove_suffix( 1 );
		}
		auto const number = std::to_string( where.line );
		std::cerr << ' ' << number << " | "
		          << daw::basically::unicode::shown( line ) << '\n';
		if( where.column != 0 and where.column <= line.size( ) + 1 ) {
			// Tabs are kept, so that the mark lines up however they are shown
			auto mark = std::string( );
			for( auto c : daw::basically::unicode::shown(
			       line.substr( 0, where.column - 1 ) ) ) {
				// Only the first byte of a character has a place of its own
				if( ( static_cast<unsigned char>( c ) & 0xC0U ) != 0x80U ) {
					mark += c == '\t' ? '\t' : ' ';
				}
			}
			std::cerr << ' ' << std::string( number.size( ), ' ' ) << " | " << mark
			          << "^\n";
		}
		print_notes( notes, files );
	}
} // namespace

int main( int argc, char **argv ) {
	daw::basically::compile::find_installation( argc > 0 ? argv[0] : "" );
	using daw::basically::compile::AsmSyntax;
	using daw::basically::compile::OptimizeLevel;
	using daw::basically::compile::OutputKind;
	using daw::basically::compile::WarnSpills;
	bool show_ast = false;
	bool check_only = false;
	std::size_t complete_line = 0;
	std::size_t complete_column = 0;
	auto unsaved = std::optional<daw::basically::unsaved_file>( );
	bool allow_reserved = false;
	bool shared = false;
	bool static_lib = false;
	bool object = false;
	bool assembly = false;
	bool ir = false;
	bool emit_header = false;
	std::string header_output{ };
	bool write_depfile = false;
	std::string depfile{ };
	std::string dep_target{ };
	auto options = daw::basically::compile::emit_options( );
	auto compile_options = daw::basically::compile::compile_options( );
	// Decided by the optimization level when no option says
	auto trap_overflow = std::optional<bool>( );
	auto check_std_post = std::optional<bool>( );
	auto const_eval_limit = std::chrono::seconds( 10 );
	char const *path = nullptr;
	auto import_dirs = std::vector<std::string>( );
	auto embed_dirs = std::vector<std::string>( );
	auto std_dir = std::string( );
	bool embed_no_absolute = false;
	auto value = []( std::string_view arg, std::string_view prefix ) {
		return std::string( arg.substr( prefix.size( ) ) );
	};
	for( int n = 1; n < argc; ++n ) {
		auto const arg = std::string_view( argv[n] );
		if( arg == "--ast" ) {
			show_ast = true;
		} else if( arg == "--check" ) {
			check_only = true;
		} else if( arg.starts_with( "--stdin-file=" ) ) {
			unsaved.emplace( ).path = value( arg, "--stdin-file=" );
		} else if( arg.starts_with( "--complete=" ) ) {
			auto const place = std::string( value( arg, "--complete=" ) );
			auto const colon = place.find( ':' );
			auto const number = []( std::string_view digits ) {
				auto result = std::size_t{ 0 };
				auto const [end, error] = std::from_chars(
				  digits.data( ), digits.data( ) + digits.size( ), result );
				return error == std::errc{ } and end == digits.data( ) + digits.size( )
				         ? result
								 : 0U;
			};
			auto const view = std::string_view( place );
			if( colon != std::string::npos ) {
				complete_line = number( view.substr( 0, colon ) );
				complete_column = number( view.substr( colon + 1 ) );
			}
			if( complete_line == 0 or complete_column == 0 ) {
				std::cerr << "basically: error: --complete needs line:column\n";
				return 2;
			}
			check_only = true;
		} else if( arg == "--check=json" ) {
			check_only = true;
			json_diagnostics.emplace( );
		} else if( arg.starts_with( "--check=" ) ) {
			std::cerr << "basically: error: --check is --check or --check=json, not "
			          << arg << '\n';
			return 2;
		} else if( arg == "--allow-reserved" ) {
			allow_reserved = true;
		} else if( arg == "-g" ) {
			compile_options.debug = true;
			options.debug = true;
		} else if( arg == "-gnosplit" ) {
			options.split_debug = false;
		} else if( arg == "--shared" or arg == "-shared" ) {
			shared = true;
		} else if( arg == "--static" ) {
			static_lib = true;
		} else if( arg == "--emit-header" ) {
			emit_header = true;
		} else if( arg.starts_with( "--emit-header=" ) ) {
			emit_header = true;
			header_output = value( arg, "--emit-header=" );
		} else if( arg == "-MD" ) {
			write_depfile = true;
		} else if( arg == "-MF" and n + 1 < argc ) {
			depfile = argv[++n];
		} else if( arg == "-MT" and n + 1 < argc ) {
			dep_target = argv[++n];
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
		} else if( arg == "-fasm=att" ) {
			options.asm_syntax = AsmSyntax::ATT;
		} else if( arg == "-fasm=intel" ) {
			options.asm_syntax = AsmSyntax::Intel;
		} else if( arg.starts_with( "-fasm=" ) ) {
			std::cerr << "basically: error: -fasm is att or intel, not "
			          << value( arg, "-fasm=" ) << '\n';
			return 2;
		} else if( arg == "-fverbose-asm" ) {
			options.verbose_asm = true;
		} else if( arg == "-fno-verbose-asm" ) {
			options.verbose_asm = false;
		} else if( arg == "-fstack-clash-protection" ) {
			options.stack_probes = true;
		} else if( arg == "-fno-stack-clash-protection" ) {
			options.stack_probes = false;
		} else if( arg == "-fstack-protector-strong" ) {
			options.stack_protector = true;
		} else if( arg == "-fno-stack-protector" ) {
			options.stack_protector = false;
		} else if( arg == "-fhardened" ) {
			options.stack_probes = true;
			options.stack_protector = true;
			check_std_post = true;
		} else if( arg == "-fno-hardened" ) {
			options.stack_probes = false;
			options.stack_protector = false;
			check_std_post = false;
		} else if( arg == "-fno-inline" ) {
			compile_options.no_inline = true;
		} else if( arg == "-ftrapv" ) {
			trap_overflow = true;
		} else if( arg == "-fwrapv" or arg == "-fno-trapv" ) {
			trap_overflow = false;
		} else if( arg == "--check-std-post" ) {
			check_std_post = true;
		} else if( arg == "--no-check-std-post" ) {
			check_std_post = false;
		} else if( arg.starts_with( "--target=" ) ) {
			options.target = value( arg, "--target=" );
		} else if( arg.starts_with( "-march=" ) ) {
			options.cpu = value( arg, "-march=" );
		} else if( arg.starts_with( "-mcpu=" ) ) {
			options.cpu = value( arg, "-mcpu=" );
		} else if( arg.starts_with( "-mattr=" ) ) {
			options.features = value( arg, "-mattr=" );
		} else if( arg == "--no-trap-messages" ) {
			compile_options.trap_messages = false;
		} else if( arg == "--warn-spills" or arg == "--warn-spills=loops" ) {
			options.warn_spills = WarnSpills::Loops;
		} else if( arg == "--warn-spills=all" ) {
			options.warn_spills = WarnSpills::All;
		} else if( arg.starts_with( "--warn-spills=" ) ) {
			std::cerr << "basically: error: --warn-spills is loops or all, not "
			          << value( arg, "--warn-spills=" ) << '\n';
			return 2;
		} else if( arg.starts_with( "--stack-limit=" ) ) {
			auto const text = value( arg, "--stack-limit=" );
			auto limit = std::uint64_t{ 0 };
			auto const [end, ec] =
			  std::from_chars( text.data( ), text.data( ) + text.size( ), limit );
			if( ec != std::errc( ) or end != text.data( ) + text.size( ) ) {
				std::cerr
				  << "basically: error: --stack-limit needs a number of bytes, not "
				  << text << '\n';
				return 2;
			}
			compile_options.stack_limit = limit;
		} else if( arg.starts_with( "--const-eval-limit=" ) ) {
			auto const text = value( arg, "--const-eval-limit=" );
			auto limit = std::int64_t{ 0 };
			auto const [end, ec] =
			  std::from_chars( text.data( ), text.data( ) + text.size( ), limit );
			if( ec != std::errc( ) or end != text.data( ) + text.size( ) or
			    limit <= 0 ) {
				std::cerr << "basically: error: --const-eval-limit needs a number of "
				             "seconds, not "
				          << text << '\n';
				return 2;
			}
			const_eval_limit = std::chrono::seconds( limit );
		} else if( arg == "--sanitize=address" or arg == "--sanitize=thread" ) {
			using daw::basically::compile::Sanitizer;
			auto const wanted =
			  arg.ends_with( "address" ) ? Sanitizer::Address : Sanitizer::Thread;
			if( options.sanitize != Sanitizer::None and options.sanitize != wanted ) {
				std::cerr << "basically: error: --sanitize=address and "
				             "--sanitize=thread cannot be used together\n";
				return 2;
			}
			options.sanitize = wanted;
		} else if( arg.starts_with( "--linker=" ) ) {
			options.linker = value( arg, "--linker=" );
		} else if( arg == "-L" and n + 1 < argc ) {
			options.library_dirs.emplace_back( argv[++n] );
		} else if( arg.starts_with( "-L" ) and arg.size( ) > 2 ) {
			options.library_dirs.push_back( value( arg, "-L" ) );
		} else if( arg == "-I" and n + 1 < argc ) {
			import_dirs.emplace_back( argv[++n] );
		} else if( arg.starts_with( "-I" ) and arg.size( ) > 2 ) {
			import_dirs.push_back( value( arg, "-I" ) );
		} else if( arg == "--std-dir" and n + 1 < argc ) {
			std_dir = argv[++n];
		} else if( arg.starts_with( "--std-dir=" ) ) {
			std_dir = value( arg, "--std-dir=" );
		} else if( arg == "--embed-dir" and n + 1 < argc ) {
			embed_dirs.emplace_back( argv[++n] );
		} else if( arg.starts_with( "--embed-dir=" ) ) {
			embed_dirs.push_back( value( arg, "--embed-dir=" ) );
		} else if( arg == "--embed-no-absolute" ) {
			embed_no_absolute = true;
		} else if( arg == "--shared-runtime" ) {
			options.shared_runtime = true;
		} else if( ( arg == "-l" or arg == "-Xlinker" ) and n + 1 < argc ) {
			options.linker_args.emplace_back( arg );
			options.linker_args.emplace_back( argv[++n] );
		} else if( ( arg.starts_with( "-l" ) and arg.size( ) > 2 ) or
		           arg.starts_with( "-Wl," ) ) {
			options.linker_args.emplace_back( arg );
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
	if( options.shared_runtime and
	    options.sanitize != daw::basically::compile::Sanitizer::None ) {
		std::cerr
		  << "basically: error: --shared-runtime cannot be used with --sanitize\n";
		return 2;
	}
	if( not write_depfile and
	    ( not depfile.empty( ) or not dep_target.empty( ) ) ) {
		std::cerr << "basically: error: -MF and -MT need -MD\n";
		return 2;
	}
	compile_options.trap_overflow =
	  trap_overflow.value_or( options.optimize == OptimizeLevel::O0 );
	compile_options.check_std_post =
	  check_std_post.value_or( options.optimize == OptimizeLevel::O0 );
	// As with clang, --emit-llvm writes IR whether or not -S or -c is given
	options.kind = ir           ? OutputKind::IR
	               : assembly   ? OutputKind::Assembly
	               : object     ? OutputKind::Object
	               : shared     ? OutputKind::SharedLibrary
	               : static_lib ? OutputKind::StaticLibrary
	                            : OutputKind::Executable;
	auto error_fs = std::error_code( );
	auto const directory =
	  std::filesystem::is_directory( path, error_fs )
	    ? std::filesystem::canonical( path, error_fs ).string( )
	    : std::string( );
	auto const source_base = directory.empty( ) ? std::string_view( path )
	                                            : std::string_view( directory );
	if( options.output.empty( ) ) {
		// A directory such as . has its name elsewhere
		options.output =
		  default_output( source_base, options.kind, options.target );
		if( std::filesystem::is_directory( options.output, error_fs ) ) {
			// A program in a directory, compiled from beside it
			options.output += ".out";
		}
	}
	if( write_depfile ) {
		if( dep_target.empty( ) ) {
			dep_target = options.output;
		}
		if( depfile.empty( ) ) {
			if( options.output == "-" ) {
				std::cerr << "basically: error: -MD needs -MF when the output is "
				             "standard output\n";
				return 2;
			}
			depfile = std::filesystem::path( options.output )
			            .replace_extension( ".d" )
			            .string( );
		}
	}
	if( emit_header and header_output.empty( ) ) {
		header_output =
		  default_output( source_base, OutputKind::Executable ) + ".h";
	}
	auto const std_dir_has = [&]( char const *name ) {
		return std::filesystem::is_directory(
		  std::filesystem::path( std_dir ) / name, error_fs );
	};
	if( not std_dir.empty( ) and
	    not( std_dir_has( "prelude" ) and std_dir_has( "std" ) ) ) {
		std::cerr << "basically: error: --std-dir " << std_dir
		          << " needs a prelude and a std directory\n";
		return 2;
	}
	import_dirs.push_back(
	  daw::basically::compile::installed_files( ).libraries );
	if( unsaved ) {
		if( not check_only ) {
			std::cerr << "basically: error: --stdin-file needs --check\n";
			return 2;
		}
		auto text = std::stringstream( );
		text << std::cin.rdbuf( );
		unsaved->text = std::move( text ).str( );
	}
	if( complete_line != 0 ) {
		auto const marker = std::string_view( "basically_completion" );
		completions.emplace( ).marker = marker;
		// What is wrong is kept and not shown
		json_diagnostics.emplace( );
		if( not unsaved ) {
			auto stream = std::ifstream( path, std::ios::binary );
			auto text = std::stringstream( );
			text << stream.rdbuf( );
			unsaved.emplace( ).path = path;
			unsaved->text = std::move( text ).str( );
		}
		if( auto const import =
		      importing_at( unsaved->text, complete_line, complete_column );
		    import ) {
			// The next part of the name of a library
			auto const dot = import->typed.rfind( '.' );
			auto const prefix = dot == std::string::npos
			                      ? std::string( )
			                      : import->typed.substr( 0, dot + 1 );
			auto found = daw::basically::sources( );
			auto without =
			  daw::basically::unsaved_file{ unsaved->path, import->without };
			try {
				daw::basically::load_sources(
				  path,
				  import_dirs,
				  daw::basically::compile::installed_files( ).prelude,
				  std_dir,
				  found,
				  true,
				  &without,
				  true );
			} catch( daw::basically::impl::compile_error const & ) {}
			auto names = std::set<std::string>( );
			for( auto const &library : found.system_libraries ) {
				if( library.name.starts_with( prefix ) and
				    not library.name.ends_with( "_runtime" ) ) {
					auto const rest = library.name.substr( prefix.size( ) );
					names.insert( rest.substr( 0, rest.find( '.' ) ) );
				}
			}
			for( auto const &name : names ) {
				completions->items.push_back( { name, "module", { } } );
			}
			auto const listed = json_document( );
			return 0;
		}
		auto marked =
		  mark_completion( unsaved->text, complete_line, complete_column, marker );
		if( marked.empty( ) ) {
			auto const empty = json_document( );
			return 0;
		}
		// The one that parses best.  An error in it can leave out the function
		// that is being typed in
		auto const syntax_errors = [&]( std::string const &candidate ) {
			auto count = std::size_t{ 0 };
			auto trial = daw::basically::sources( );
			auto trial_unsaved =
			  daw::basically::unsaved_file{ unsaved->path, candidate };
			try {
				daw::basically::load_sources(
				  path,
				  import_dirs,
				  daw::basically::compile::installed_files( ).prelude,
				  std_dir,
				  trial,
				  true,
				  &trial_unsaved,
				  true );
				(void)daw::basically::parser::parse(
				  trial,
				  allow_reserved,
				  [&]( daw::basically::impl::compile_error const & ) {
					  ++count;
				  } );
			} catch( daw::basically::impl::compile_error const & ) { ++count; }
			return count;
		};
		aliases = alias_names( unsaved->text );
		auto best = std::size_t{ 0 };
		if( marked.size( ) > 1 and
		    syntax_errors( marked[1] ) < syntax_errors( marked[0] ) ) {
			best = 1;
		}
		unsaved->text = std::move( marked[best] );
	}
	auto files = daw::basically::sources( );
	auto const document = json_document( );

	try {
		auto const &installation = daw::basically::compile::installed_files( );
		daw::basically::load_sources( path,
		                              import_dirs,
		                              installation.prelude,
		                              std_dir,
		                              files,
		                              check_only,
		                              unsaved ? &*unsaved : nullptr,
		                              check_only );
		if( unsaved and not unsaved->used ) {
			report( "warning",
			        "--stdin-file: " + unsaved->path +
			          " is not a file of this program, so it was not read",
			        { },
			        files );
		}
		auto error_count = std::size_t{ 0 };
		auto on_error =
		  std::function<void( daw::basically::impl::compile_error const & )>( );
		if( check_only ) {
			on_error = [&]( daw::basically::impl::compile_error const &e ) {
				++error_count;
				report( "error", e.message, e.where, files, e.notes );
			};
		}
		auto ast = daw::basically::parser::parse( files, allow_reserved, on_error );
		// With a syntax error, what was skipped would be reported as missing
		if( error_count != 0 and not completions ) {
			return 1;
		}
		if( show_ast ) {
			std::cout << daw::basically::ast::to_json( ast ) << '\n';
			return 0;
		}
		if( not daw::basically::compile::target_layout(
		      options, compile_options.triple, compile_options.data_layout ) ) {
			return 1;
		}
		auto check_options = daw::basically::check::check_options( );
		check_options.files = &files;
		check_options.embed_dirs = embed_dirs;
		check_options.embed_no_absolute = embed_no_absolute;
		check_options.is_debug = compile_options.check_std_post;
		daw::basically::compile::target_names( compile_options.triple,
		                                       check_options.target_arch,
		                                       check_options.target_os );
		check_options.has_feature =
		  daw::basically::compile::feature_test( options );
		compile_options.has_avx =
		  check_options.has_feature( "avx" ).value_or( false );
		compile_options.has_avx2 =
		  check_options.has_feature( "avx2" ).value_or( false );
		compile_options.has_avx512bw =
		  check_options.has_feature( "avx512bw" ).value_or( false );
		compile_options.has_ssse3 =
		  check_options.has_feature( "ssse3" ).value_or( false );
		compile_options.has_simd128 =
		  check_options.has_feature( "simd128" ).value_or( false );
		check_options.abi_alignment =
		  [&]( daw::basically::check::program const &prog,
		       daw::basically::check::TypePtr type ) {
			  return daw::basically::compile::abi_alignment(
			    prog, type, compile_options.data_layout );
		  };
		check_options.abi_size = [&]( daw::basically::check::program const &prog,
		                              daw::basically::check::TypePtr type ) {
			return daw::basically::compile::abi_size(
			  prog, type, compile_options.data_layout );
		};
		if( compile_options.triple == llvm::sys::getDefaultTargetTriple( ) ) {
			check_options.malloc_alignment = alignof( std::max_align_t );
		}
		check_options.evaluate =
		  [&](
		    daw::basically::check::program const &prog,
		    std::vector<daw::basically::ast::ASTNode const *> const &expressions ) {
			  return daw::basically::compile::evaluate(
			    prog,
			    expressions,
			    daw::basically::compile::installed_files( ).shared_dirs,
			    const_eval_limit );
		  };
		check_options.on_error = on_error;
		if( completions ) {
			check_options.completion = &*completions;
		}
		auto program = daw::basically::check::check_program( *ast, check_options );
		for( auto const &warning : files.warnings ) {
			report( "warning", warning.message, warning.where, files );
		}
		for( auto const &warning : program->warnings ) {
			report( "warning", warning.message, warning.where, files );
		}
		if( completions ) {
			return 0;
		}
		if( check_only ) {
			if( error_count != 0 ) {
				return 1;
			}
			// Some errors are only found while generating code, which stops at
			// the first
			for( auto const &file : files.files ) {
				compile_options.source_paths.push_back( file.path );
			}
			(void)daw::basically::compile::compile_module( *program,
			                                               compile_options );
			return 0;
		}
		if( write_depfile and
		    not write_dependencies(
		      depfile, dep_target, dependencies_of( files, *program ) ) ) {
			return 1;
		}
		if( emit_header ) {
			auto const header = daw::basically::compile::emit_c_header( *program );
			if( header_output == "-" ) {
				std::cout << header;
			} else {
				auto out =
				  std::ofstream( header_output, std::ios::binary | std::ios::trunc );
				if( not out ) {
					std::cerr << "basically: error: cannot write " << header_output
					          << '\n';
					return 1;
				}
				out << header;
				if( not out ) {
					std::cerr << "basically: error: cannot write " << header_output
					          << '\n';
					return 1;
				}
			}
			if( not program->main and options.kind == OutputKind::Executable ) {
				return 0;
			}
		}
		if( ( shared or static_lib ) and not program->isolated.empty( ) ) {
			std::cerr << path
			          << ": error: std.process.isolate starts this program again, "
			             "which a shared or static library cannot do\n";
			return 1;
		}
		if( not program->main and options.kind == OutputKind::Executable ) {
			std::cerr << path
			          << ": error: there is no Main, so this is a library.  Use "
			             "--shared, --static, -c, -S or "
			             "--emit-llvm\n";
			return 1;
		}
		for( auto const &file : files.files ) {
			compile_options.source_paths.push_back( file.path );
		}
		if( options.warn_spills != WarnSpills::None ) {
			if( options.kind == OutputKind::IR ) {
				std::cerr << "basically: warning: --warn-spills has no effect with "
				             "--emit-llvm\n";
			} else if( options.optimize == OptimizeLevel::O0 ) {
				std::cerr << "basically: warning: --warn-spills has no effect at -O0; "
				             "use -O1 or higher\n";
			} else {
				compile_options.debug_locations = true;
			}
		}
		auto abs_source_paths = std::vector<std::string>( );
		if( options.warn_spills != WarnSpills::None ) {
			abs_source_paths.reserve( files.files.size( ) );
			for( auto const &file : files.files ) {
				auto abs = llvm::SmallString<256>( file.path );
				(void)llvm::sys::fs::make_absolute( abs );
				abs_source_paths.emplace_back( abs.str( ) );
			}
		}
		auto find_source_file = [&]( std::string const &p )
		  -> std::optional<daw::basically::ast::SourceFile> {
			if( p.empty( ) ) {
				return std::nullopt;
			}
			for( std::size_t n = 0; n < abs_source_paths.size( ); ++n ) {
				if( abs_source_paths[n] == p or files.files[n].path == p ) {
					return static_cast<daw::basically::ast::SourceFile>( n );
				}
			}
			return std::nullopt;
		};
		options.on_register_spill =
		  [&]( daw::basically::compile::register_spill const &found ) {
			  auto const func_file = find_source_file( found.function_path );
			  auto const loc_file = find_source_file( found.path );
			  if( func_file and daw::basically::ast::is_system( *func_file ) ) {
				  return;
			  }
			  auto where = daw::basically::impl::source_location( );
			  if( loc_file and not daw::basically::ast::is_system( *loc_file ) and
			      found.line != 0 ) {
				  where.file = *loc_file;
				  where.line = found.line;
			  } else if( func_file ) {
				  where.file = *func_file;
				  where.line = found.function_line;
			  } else {
				  return;
			  }
			  auto const total_spills = found.spills + found.folded_spills;
			  auto const total_reloads = found.reloads + found.folded_reloads;
			  auto message = std::string( );
			  if( total_spills > 0 ) {
				  message +=
				    std::to_string( total_spills ) +
				    ( total_spills == 1 ? " register spill" : " register spills" );
				  if( total_reloads > 0 ) {
					  message += ", " + std::to_string( total_reloads ) +
					             ( total_reloads == 1 ? " reload" : " reloads" );
				  }
			  } else if( total_reloads > 0 ) {
				  message +=
				    std::to_string( total_reloads ) +
				    ( total_reloads == 1 ? " register reload" : " register reloads" );
			  }
			  if( found.in_loop ) {
				  message += " in loop";
				  if( not found.function_name.empty( ) ) {
					  message += " (in function '" + found.function_name + "')";
				  }
			  } else {
				  message += " in function";
				  if( not found.function_name.empty( ) ) {
					  message += " '" + found.function_name + "'";
				  }
			  }
			  report( "warning", message, where, files );
		  };
		options.on_certain_violation =
		  [&]( daw::basically::compile::certain_violation const &found ) {
			  auto message = std::string(
			    found.is_error
			      ? "the program always ends with an error that nothing catches"
			      : "the program always stops at a precondition violation" );
			  if( not found.what.empty( ) ) {
				  message += ": " + found.what;
			  }
			  auto where = daw::basically::impl::source_location( );
			  for( std::size_t n = 0; n < files.files.size( ); ++n ) {
				  if( found.line != 0 and files.files[n].path == found.path ) {
					  where.line = found.line;
					  where.file = static_cast<daw::basically::ast::SourceFile>( n );
				  }
			  }
			  report( "warning", message, where, files );
		  };
		if( not daw::basically::compile::emit(
		      daw::basically::compile::compile_module( *program, compile_options ),
		      options ) ) {
			return 1;
		}
	} catch( daw::basically::check::completion_done const & ) {
		return 0;
	} catch( daw::basically::impl::compile_error const &e ) {
		report( "error", e.message, e.where, files, e.notes );
		return 1;
	}
}
