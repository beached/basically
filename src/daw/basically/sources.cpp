// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/sources.h"
#include "daw/basically/lexer.h"
#include "daw/basically/unicode_text.h"

#include <algorithm>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <sstream>
#include <string_view>
#include <system_error>

namespace daw::basically {
	namespace {
		namespace fs = std::filesystem;

		[[noreturn]] void fail_at( impl::source_location where,
		                           std::string message ) {
			auto error = impl::compile_error( std::move( message ), where );
			error.located = true;
			throw error;
		}

		struct loader {
			sources &result;
			std::vector<std::string> const &import_dirs;
			fs::path prelude_dir;
			/// The units being loaded, each imported by the one before
			std::vector<std::size_t> loading{ };

			/// An error for what no part of a file can have, even a comment
			static void check_unicode( source_text const &file, ast::SourceFile id ) {
				auto const wrong = unicode::check_text( file.text );
				if( not wrong ) {
					return;
				}
				auto const before =
				  std::string_view( file.text ).substr( 0, wrong->offset );
				auto const line =
				  1 + std::count( before.begin( ), before.end( ), '\n' );
				// npos + 1 is 0, for the first line
				auto const column = before.size( ) - ( before.rfind( '\n' ) + 1 ) + 1;
				fail_at( { static_cast<std::uint32_t>( line ),
				           static_cast<std::uint32_t>( column ),
				           id },
				         wrong->message );
			}

			struct system_file {
				std::string path;
				std::string text;
			};

			/// Reads a file that comes with the compiler
			[[nodiscard]] static system_file
			read_system_file( fs::path const &path, impl::source_location where ) {
				auto stream = std::ifstream( path, std::ios::binary );
				if( not stream ) {
					fail_at( where,
					         std::format( "cannot open {}, which comes with the compiler",
					                      path.string( ) ) );
				}
				auto text = std::stringstream( );
				text << stream.rdbuf( );
				return { path.string( ), std::move( text ).str( ) };
			}

			/// Splits a file into tokens, and finds its IMPORTs
			void read( ast::SourceFile id ) {
				auto &file = result.files[static_cast<std::size_t>( id )];
				impl::error_location = impl::source_location{ 0, 0, id };
				// Some editors start UTF-8 files with a byte order mark, which is not
				// part of the source
				if( file.text.starts_with( "\xEF\xBB\xBF" ) ) {
					file.text.erase( 0, 3 );
				}
				check_unicode( file, id );
				auto const text =
				  daw::string_view( file.text.data( ), file.text.size( ) );
				auto const lexed = lexer::lexer( text );
				file.tokens.assign( lexed.data( ), lexed.data( ) + lexed.size( ) );
				for( auto const &token : file.tokens ) {
					if( token.type != LexTypes::Identifier ) {
						continue;
					}
					// A destructor's name is after a ~
					auto name = std::string_view( token.part );
					auto const before = name.starts_with( '~' ) ? 1U : 0U;
					if( auto const wrong = unicode::check_name( name.substr( before ) );
					    wrong ) {
						fail_at( { token.line,
						           token.column + before +
						             static_cast<std::uint32_t>( wrong->offset ),
						           id },
						         wrong->message );
					}
				}
				impl::error_location = { };
				auto is_import = []( std::string_view word ) {
					constexpr auto import = std::string_view( "import" );
					return std::equal( word.begin( ),
					                   word.end( ),
					                   import.begin( ),
					                   import.end( ),
					                   []( char a, char b ) {
						                   return ( a >= 'A' and a <= 'Z'
						                              ? static_cast<char>( a - 'A' + 'a' )
						                              : a ) == b;
					                   } );
				};
				for( std::size_t n = 0; n + 1 < file.tokens.size( ); ++n ) {
					auto const &token = file.tokens[n];
					if( token.type == LexTypes::StartOfFile or
					    token.type == LexTypes::EndOfLine ) {
						continue;
					}
					// They are before everything else, which the parser checks
					if( token.type != LexTypes::Identifier or
					    not is_import( token.part ) or
					    file.tokens[n + 1].type != LexTypes::Identifier ) {
						break;
					}
					++n;
					auto name = file.tokens[n].part;
					while( n + 2 < file.tokens.size( ) and
					       file.tokens[n + 1].type == LexTypes::Dot and
					       file.tokens[n + 2].type == LexTypes::Identifier ) {
						n += 2;
						name += "." + file.tokens[n].part;
					}
					file.imports.push_back( import_statement{
					  std::move( name ), { token.line, token.column, id } } );
				}
			}

			ast::SourceFile add_file( std::size_t unit, std::string path,
			                          std::string text ) {
				auto const id = static_cast<ast::SourceFile>( result.files.size( ) );
				auto file = source_text( );
				file.path = std::move( path );
				file.text = std::move( text );
				file.unit = unit;
				result.files.push_back( std::move( file ) );
				result.units[unit].files.push_back( id );
				return id;
			}

			/// Adds the files of a unit, which is a file or a directory of them
			void add_files( std::size_t unit, impl::source_location where ) {
				auto const path = fs::path( result.units[unit].path );
				auto error = std::error_code( );
				auto paths = std::vector<fs::path>( );
				if( fs::is_directory( path, error ) ) {
					for( auto it = fs::directory_iterator( path, error );
					     not error and it != fs::directory_iterator( );
					     it.increment( error ) ) {
						if( it->path( ).extension( ) == ".bas" and
						    it->is_regular_file( ) ) {
							paths.push_back( it->path( ) );
						}
					}
					if( error or paths.empty( ) ) {
						fail_at(
						  where,
						  std::format( "There are no .bas files in {}", path.string( ) ) );
					}
					// So that compiling does not depend on the file system's order
					std::sort( paths.begin( ), paths.end( ) );
				} else {
					paths.push_back( path );
				}
				for( auto const &p : paths ) {
					auto stream = std::ifstream( p, std::ios::binary );
					if( not stream ) {
						fail_at( where, std::format( "cannot open {}", p.string( ) ) );
					}
					auto text = std::stringstream( );
					text << stream.rdbuf( );
					if( unit == sources::program_unit and
					    result.units[unit].files.empty( ) ) {
						// Its place was made first
						auto &file = result.files.front( );
						file.path = p.string( );
						file.text = text.str( );
						result.units[unit].files.push_back( ast::SourceFile::Program );
					} else {
						(void)add_file( unit, p.string( ), text.str( ) );
					}
				}
			}

			/// Whether a directory can be a library, rather than one that happens to
			/// have its name
			[[nodiscard]] static bool has_sources( fs::path const &directory ) {
				auto error = std::error_code( );
				for( auto it = fs::directory_iterator( directory, error );
				     not error and it != fs::directory_iterator( );
				     it.increment( error ) ) {
					if( it->path( ).extension( ) == ".bas" ) {
						return true;
					}
				}
				return false;
			}

			/// Where the library is: name.bas or the directory name, or empty
			[[nodiscard]] static std::string find_in( fs::path const &dir,
			                                          std::string const &name,
			                                          bool only_directory,
			                                          impl::source_location where ) {
				auto error = std::error_code( );
				auto const file = dir / ( name + ".bas" );
				auto const directory = dir / name;
				bool const has_file =
				  not only_directory and fs::is_regular_file( file, error );
				bool const has_directory =
				  fs::is_directory( directory, error ) and has_sources( directory );
				if( has_file and has_directory ) {
					fail_at( where,
					         std::format( "Library {} is both {} and the directory {}",
					                      name,
					                      file.string( ),
					                      directory.string( ) ) );
				}
				return has_file        ? file.string( )
				       : has_directory ? directory.string( )
				                       : std::string( );
			}

			[[nodiscard]] std::string
			find_library( std::size_t importer,
			              import_statement const &import ) const {
				auto const path = fs::path( result.units[importer].path );
				auto looked = std::string( );
				auto look = [&]( fs::path const &dir, bool only_directory ) {
					looked +=
					  std::format( "{}{}",
					               looked.empty( ) ? "" : ", ",
					               dir.empty( ) ? std::string( "." ) : dir.string( ) );
					return find_in( dir, import.name, only_directory, import.where );
				};
				auto error = std::error_code( );
				if( fs::is_directory( path, error ) ) {
					// The .bas files in it are its own, so only a directory in it can be
					// a library
					if( auto found = look( path, true ); not found.empty( ) ) {
						return found;
					}
				}
				// The text of . and .. does not hold their parent's name
				auto const last = path.filename( );
				auto const parent =
				  last == "." or last == ".." ? path / ".." : path.parent_path( );
				if( auto found = look( parent, false ); not found.empty( ) ) {
					return found;
				}
				for( auto const &dir : import_dirs ) {
					if( auto found = look( dir, false ); not found.empty( ) ) {
						return found;
					}
				}
				fail_at( import.where,
				         std::format( "There is no library {0}.  Looked for {0}.bas "
				                      "and the directory {0} in: {1}",
				                      import.name,
				                      looked ) );
			}

			void load_imports( std::size_t unit ) {
				loading.push_back( unit );
				// Loading adds files and units, so index rather than iterate
				for( std::size_t f = 0; f < result.units[unit].files.size( ); ++f ) {
					auto const id =
					  static_cast<std::size_t>( result.units[unit].files[f] );
					read( result.units[unit].files[f] );
					for( std::size_t n = 0; n < result.files[id].imports.size( ); ++n ) {
						auto const found =
						  load_library( unit, result.files[id].imports[n] );
						result.files[id].imports[n].unit = found;
					}
				}
				loading.pop_back( );
			}

			[[nodiscard]] std::string system_library_names( ) const {
				auto names = std::string( );
				for( auto const &library : result.system_libraries ) {
					// Those that only other libraries use are not offered
					if( library.name.ends_with( "_runtime" ) ) {
						continue;
					}
					names +=
					  std::format( "{}{}", names.empty( ) ? "" : ", ", library.name );
				}
				return names;
			}

			/// A library that comes with the compiler.  No library of the program's
			/// or in import_dirs can take its place
			[[nodiscard]] std::size_t
			load_system_library( import_statement const &import ) {
				for( auto const &library : result.system_libraries ) {
					if( library.name != import.name ) {
						continue;
					}
					if( auto const unit = result.files[library.first_file].unit;
					    unit != sources::program_unit ) {
						return unit;
					}
					auto const id = result.units.size( );
					result.units.push_back(
					  source_unit{ import.name, library.paths.front( ), { }, true } );
					for( std::size_t n = 0; n < library.paths.size( ); ++n ) {
						auto const file = library.first_file + n;
						auto source = read_system_file( library.paths[n], import.where );
						result.files[file].path = std::move( source.path );
						result.files[file].text = std::move( source.text );
						result.files[file].unit = id;
						result.units[id].files.push_back(
						  static_cast<ast::SourceFile>( file ) );
					}
					load_imports( id );
					result.libraries.push_back( id );
					return id;
				}
				fail_at( import.where,
				         std::format( "There is no library {}.  Those that come with "
				                      "the compiler are: {}",
				                      import.name,
				                      system_library_names( ) ) );
			}

			[[nodiscard]] std::size_t load_library( std::size_t importer,
			                                        import_statement const &import ) {
				if( import.name == "std" ) {
					fail_at( import.where,
					         std::format( "std is always there, so it is not imported.  "
					                      "These parts of it are: {}",
					                      system_library_names( ) ) );
				}
				if( import.name.find( '.' ) != std::string::npos ) {
					return load_system_library( import );
				}
				if( import.name == result.units[importer].name ) {
					fail_at(
					  import.where,
					  std::format( "Library {} cannot import itself", import.name ) );
				}
				auto const path = find_library( importer, import );
				for( std::size_t n = sources::prelude_unit + 1;
				     n < result.units.size( );
				     ++n ) {
					auto const &unit = result.units[n];
					if( unit.name != import.name ) {
						continue;
					}
					if( auto error = std::error_code( );
					    not fs::equivalent( unit.path, path, error ) ) {
						fail_at( import.where,
						         std::format( "Two libraries are named {}: {} and {}",
						                      import.name,
						                      unit.path,
						                      path ) );
					}
					if( auto it = std::find( loading.begin( ), loading.end( ), n );
					    it != loading.end( ) ) {
						auto cycle = std::string( );
						for( ; it != loading.end( ); ++it ) {
							cycle += result.units[*it].name + " imports ";
						}
						fail_at( import.where,
						         std::format(
						           "Libraries cannot import each other in a circle: {}{}",
						           cycle,
						           import.name ) );
					}
					return n;
				}
				auto const id = result.units.size( );
				result.units.push_back( source_unit{ import.name, path, { }, false } );
				add_files( id, import.where );
				load_imports( id );
				result.libraries.push_back( id );
				return id;
			}
		};
	} // namespace

	std::string_view sources::system_library_of( std::string_view name ) const {
		for( auto const &library : system_libraries ) {
			for( std::string_view has : library.provides ) {
				if( name.starts_with( has ) and
				    ( name.size( ) == has.size( ) or name[has.size( )] == '.' ) ) {
					return library.name;
				}
			}
		}
		return { };
	}

	namespace {
		bool is_source( fs::directory_entry const &entry ) {
			auto ignored = std::error_code( );
			return entry.path( ).extension( ) == ".bas" and
			       entry.is_regular_file( ignored );
		}

		/// The .bas files in directory and in the directories in it, in order of
		/// path.  error is set when they cannot be read
		std::vector<std::string> find_sources( fs::path const &directory,
		                                       std::error_code &error ) {
			auto result = std::vector<std::string>( );
			for( auto it = fs::recursive_directory_iterator( directory, error );
			     not error and it != fs::recursive_directory_iterator( );
			     it.increment( error ) ) {
				if( is_source( *it ) ) {
					result.push_back( it->path( ).string( ) );
				}
			}
			std::ranges::sort( result );
			return result;
		}

		std::vector<std::string> find_prelude_files( fs::path const &directory ) {
			auto error = std::error_code( );
			auto result = find_sources( directory, error );
			if( error ) {
				fail_at( { },
				         std::format( "cannot read {}, which comes with the compiler",
				                      directory.string( ) ) );
			}
			if( result.empty( ) or result.size( ) > ast::prelude_file_capacity ) {
				fail_at( { },
				         std::format( "{} has to have from 1 to {} .bas files",
				                      directory.string( ),
				                      ast::prelude_file_capacity ) );
			}
			return result;
		}

		/// Adds the names of the PROVIDES lines of a file's first comments
		void add_provided_names( fs::path const &path,
		                         std::vector<std::string> &result ) {
			constexpr auto marker = std::string_view( "' PROVIDES:" );
			auto stream = std::ifstream( path );
			auto line = std::string( );
			while( std::getline( stream, line ) and
			       ( line.empty( ) or line.starts_with( "'" ) or
			         line.starts_with( "\xEF\xBB\xBF'" ) ) ) {
				if( auto const at = line.find( marker ); at != std::string::npos ) {
					auto words = std::istringstream( line.substr( at + marker.size( ) ) );
					for( auto word = std::string( ); words >> word; ) {
						result.push_back( word );
					}
				}
			}
		}

		/// Each .bas file in directory, and each directory in it that has some,
		/// in order of name
		std::vector<system_library>
		find_system_libraries( fs::path const &directory ) {
			auto error = std::error_code( );
			auto const check = [&] {
				if( error ) {
					fail_at( { },
					         std::format( "cannot read {}, which comes with the compiler",
					                      directory.string( ) ) );
				}
			};
			auto result = std::vector<system_library>( );
			for( auto it = fs::directory_iterator( directory, error );
			     not error and it != fs::directory_iterator( );
			     it.increment( error ) ) {
				auto const &path = it->path( );
				auto paths = std::vector<std::string>( );
				auto name = std::string( );
				if( it->is_directory( error ) ) {
					paths = find_sources( path, error );
					name = path.filename( ).string( );
				} else if( is_source( *it ) ) {
					paths.push_back( path.string( ) );
					name = path.stem( ).string( );
				}
				check( );
				if( paths.empty( ) ) {
					continue;
				}
				if( name.find( '.' ) != std::string::npos ) {
					fail_at( { },
					         std::format( "{}: the name of a library that comes with the "
					                      "compiler cannot have a dot",
					                      path.string( ) ) );
				}
				result.push_back(
				  system_library{ "std." + name, std::move( paths ), 0, {} } );
			}
			check( );
			std::ranges::sort( result, { }, &system_library::name );
			auto next_file = sources::first_system_library;
			for( std::size_t n = 0; n < result.size( ); ++n ) {
				auto &library = result[n];
				if( n > 0 and result[n - 1].name == library.name ) {
					fail_at( { },
					         std::format( "{} is both a file and a directory in {}",
					                      library.name,
					                      directory.string( ) ) );
				}
				for( auto const &path : library.paths ) {
					add_provided_names( path, library.provides );
				}
				if( library.provides.empty( ) ) {
					library.provides.push_back( library.name );
				}
				library.first_file = next_file;
				next_file += library.paths.size( );
			}
			if( next_file - sources::first_system_library >
			    ast::system_library_capacity ) {
				fail_at( { },
				         std::format( "{} has more than {} files",
				                      directory.string( ),
				                      ast::system_library_capacity ) );
			}
			return result;
		}
	} // namespace

	void load_sources( std::string const &path,
	                   std::vector<std::string> const &import_dirs,
	                   std::string const &prelude_path,
	                   std::string const &std_dir, sources &result ) {
		auto const prelude_dir = std_dir.empty( ) ? fs::path( prelude_path )
		                                          : fs::path( std_dir ) / "prelude";
		auto const std_library_dir =
		  std_dir.empty( ) ? fs::path( prelude_path ).parent_path( ) / "std"
		                   : fs::path( std_dir ) / "std";
		auto load = loader{ result, import_dirs, prelude_dir };
		auto program = path;
		while( program.size( ) > 1 and program.ends_with( '/' ) ) {
			// Or its parent would be itself
			program.pop_back( );
		}
		result.units.push_back( source_unit{ { }, program, { }, false } );
		result.units.push_back(
		  source_unit{ { }, prelude_dir.string( ), { }, true } );
		result.files.emplace_back( );
		result.files.front( ).path = path;
		for( auto const &entry : find_prelude_files( prelude_dir ) ) {
			auto source = load.read_system_file( entry, { } );
			auto const id = load.add_file( sources::prelude_unit,
			                               std::move( source.path ),
			                               std::move( source.text ) );
			load.read( id );
		}
		// The places the prelude does not use, then those for the files that are
		// only used when they are imported
		result.files.resize( sources::first_system_library );
		result.system_libraries = find_system_libraries( std_library_dir );
		result.files.resize( result.files.size( ) + ast::system_library_capacity );
		load.add_files( sources::program_unit, { } );
		load.load_imports( sources::program_unit );
	}
} // namespace daw::basically
