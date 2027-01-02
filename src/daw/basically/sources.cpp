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
#include <optional>
#include <sstream>
#include <utility>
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

		/// Whether two paths are of one file, which need not exist
		bool is_same_file( fs::path const &a, fs::path const &b ) {
			auto error = std::error_code( );
			if( fs::equivalent( a, b, error ) ) {
				return true;
			}
			auto const full = []( fs::path const &p ) {
				auto ignored = std::error_code( );
				return fs::weakly_canonical( fs::absolute( p, ignored ), ignored );
			};
			return full( a ) == full( b );
		}

		struct loader {
			sources &result;
			std::vector<std::string> const &import_dirs;
			fs::path prelude_dir;
			/// The units being loaded, each imported by the one before
			std::vector<std::size_t> loading{ };
			/// As load_sources was given them
			bool every_import = false;
			unsaved_file *unsaved = nullptr;
			/// The file being checked, when it comes with the compiler.  It is
			/// named as it was given, which is how an editor knows it
			std::string const *library_source = nullptr;

			/// The text to use for a file, when it is not what the file holds
			[[nodiscard]] std::optional<std::string>
			unsaved_text( fs::path const &path ) {
				if( not unsaved or not is_same_file( path, unsaved->path ) ) {
					return std::nullopt;
				}
				unsaved->used = true;
				return unsaved->text;
			}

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
			[[nodiscard]] system_file
			read_system_file( fs::path const &path, impl::source_location where ) {
				auto name = library_source and is_same_file( path, *library_source )
				              ? *library_source
				              : path.string( );
				if( auto text = unsaved_text( path ); text ) {
					return { std::move( name ), std::move( *text ) };
				}
				auto stream = std::ifstream( path, std::ios::binary );
				if( not stream ) {
					fail_at( where,
					         std::format( "cannot open {}, which comes with the compiler",
					                      path.string( ) ) );
				}
				auto text = std::stringstream( );
				text << stream.rdbuf( );
				return { std::move( name ), std::move( text ).str( ) };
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
				auto at_line_start = true;
				for( std::size_t n = 0; n + 1 < file.tokens.size( ); ++n ) {
					auto const &token = file.tokens[n];
					if( token.type == LexTypes::StartOfFile or
					    token.type == LexTypes::EndOfLine ) {
						at_line_start = true;
						continue;
					}
					bool const starts_line = std::exchange( at_line_start, false );
					// They are before everything else, which the parser checks
					if( token.type != LexTypes::Identifier or
					    not is_import( token.part ) or
					    file.tokens[n + 1].type != LexTypes::Identifier ) {
						if( every_import ) {
							continue;
						}
						break;
					}
					if( not starts_line ) {
						continue;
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
					// One that has not been saved yet is there too
					if( not error and unsaved ) {
						auto const added = fs::path( unsaved->path );
						auto const parent =
						  added.has_parent_path( ) ? added.parent_path( ) : fs::path( "." );
						auto ignored = std::error_code( );
						if( added.extension( ) == ".bas" and
						    not fs::exists( added, ignored ) and
						    is_same_file( parent, path ) ) {
							paths.push_back( path / added.filename( ) );
						}
					}
					// A library can have all of its files in directories in it
					if( error or ( paths.empty( ) and unit == sources::program_unit ) ) {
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
					auto given = unsaved_text( p );
					auto text = std::stringstream( );
					if( given ) {
						text.str( std::move( *given ) );
					} else {
						auto stream = std::ifstream( p, std::ios::binary );
						if( not stream ) {
							fail_at( where, std::format( "cannot open {}", p.string( ) ) );
						}
						text << stream.rdbuf( );
					}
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
				return not find_sources( directory, error ).empty( );
			}

			/// Where a library is, and the directory that was looked in
			struct found_library {
				std::string path;
				std::string root;
			};

			[[nodiscard]] found_library
			find_library( std::size_t importer,
			              import_statement const &import ) const {
				auto const path = fs::path( result.units[importer].path );
				auto relative = fs::path( );
				for( auto rest = std::string_view( import.name );; ) {
					auto const dot = rest.find( '.' );
					relative /= rest.substr( 0, dot );
					if( dot == std::string_view::npos ) {
						break;
					}
					rest.remove_prefix( dot + 1 );
				}
				auto looked = std::string( );
				auto file_instead = std::string( );
				auto found = found_library{ };
				auto look = [&]( fs::path const &dir ) {
					looked +=
					  std::format( "{}{}",
					               looked.empty( ) ? "" : ", ",
					               dir.empty( ) ? std::string( "." ) : dir.string( ) );
					auto error = std::error_code( );
					auto const directory = dir / relative;
					if( fs::is_directory( directory, error ) and
					    has_sources( directory ) ) {
						found = { directory.string( ),
						          dir.empty( ) ? std::string( "." ) : dir.string( ) };
						return true;
					}
					auto file = directory;
					file += ".bas";
					if( file_instead.empty( ) and fs::is_regular_file( file, error ) ) {
						file_instead = file.string( );
					}
					return false;
				};
				auto error = std::error_code( );
				if( fs::is_directory( path, error ) and look( path ) ) {
					return found;
				}
				// The text of . and .. does not hold their parent's name
				auto const last = path.filename( );
				auto const parent =
				  last == "." or last == ".." ? path / ".." : path.parent_path( );
				if( look( parent ) ) {
					return found;
				}
				if( auto const &root = result.units[importer].root;
				    not root.empty( ) and fs::path( root ) != parent and
				    look( root ) ) {
					return found;
				}
				for( auto const &dir : import_dirs ) {
					if( look( dir ) ) {
						return found;
					}
				}
				fail_at( import.where,
				         std::format(
				           "There is no library {}.  Looked for the directory {} in: "
				           "{}{}",
				           import.name,
				           relative.string( ),
				           looked,
				           file_instead.empty( )
				             ? std::string( )
										 : std::format( ".  {} is there, and a library has to be a "
										                "directory",
										                file_instead ) ) );
			}

			/// Fails when unit is one that is being loaded, so imports itself
			void check_circle( std::size_t unit, std::string_view name,
			                   impl::source_location where ) const {
				auto it = std::find( loading.begin( ), loading.end( ), unit );
				if( it == loading.end( ) ) {
					return;
				}
				auto cycle = std::string( );
				for( ; it != loading.end( ); ++it ) {
					cycle += result.units[*it].name + " imports ";
				}
				fail_at(
				  where,
				  std::format( "Libraries cannot import each other in a circle: {}{}",
					             cycle,
					             name ) );
			}

			void load_imports( std::size_t unit ) {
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
			}

			[[nodiscard]] std::string system_library_names( ) const {
				auto names = std::string( );
				for( auto const &library : result.system_libraries ) {
					// Those that only other libraries use are not offered
					if( library.name.ends_with( "_runtime" ) ) {
						continue;
					}
					// Those in a library come with it
					if( library.name.find( '.' ) != library.name.rfind( '.' ) ) {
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
			load_system_library( std::string_view name,
			                     impl::source_location where ) {
				for( std::size_t n = sources::prelude_unit + 1;
				     n < result.units.size( );
				     ++n ) {
					if( result.units[n].is_system and result.units[n].name == name ) {
						check_circle( n, name, where );
						return n;
					}
				}
				for( auto const &library : result.system_libraries ) {
					if( library.name != name ) {
						continue;
					}
					auto const id = result.units.size( );
					result.units.push_back( source_unit{
					  library.name,
					  library.paths.empty( ) ? std::string( ) : library.paths.front( ),
					  { },
					  true,
					  { },
					  { } } );
					for( std::size_t n = 0; n < library.paths.size( ); ++n ) {
						auto const file = library.first_file + n;
						auto source = read_system_file( library.paths[n], where );
						result.files[file].path = std::move( source.path );
						result.files[file].text = std::move( source.text );
						result.files[file].unit = id;
						result.units[id].files.push_back(
						  static_cast<ast::SourceFile>( file ) );
					}
					loading.push_back( id );
					load_imports( id );
					auto const prefix = library.name + ".";
					for( auto const &child : result.system_libraries ) {
						if( child.name.starts_with( prefix ) and
						    child.name.find( '.', prefix.size( ) ) == std::string::npos ) {
							auto const unit = load_system_library( child.name, where );
							result.units[id].children.push_back( unit );
						}
					}
					loading.pop_back( );
					result.libraries.push_back( id );
					return id;
				}
				fail_at( where,
				         std::format( "There is no library {}.  Those that come with "
				                      "the compiler are: {}",
				                      name,
				                      system_library_names( ) ) );
			}

			/// The library in a directory, and those in the directories in it
			[[nodiscard]] std::size_t load_directory( std::string const &name,
			                                          std::string const &path,
			                                          std::string const &root,
			                                          impl::source_location where ) {
				for( std::size_t n = sources::prelude_unit + 1;
				     n < result.units.size( );
				     ++n ) {
					auto const &unit = result.units[n];
					if( unit.is_system ) {
						continue;
					}
					auto error = std::error_code( );
					if( fs::equivalent( unit.path, path, error ) ) {
						check_circle( n, name, where );
						return n;
					}
					if( unit.name == name ) {
						fail_at( where,
						         std::format( "Two libraries are named {}: {} and {}",
						                      name,
						                      unit.path,
						                      path ) );
					}
				}
				auto const id = result.units.size( );
				result.units.push_back(
				  source_unit{ name, path, { }, false, root, { } } );
				add_files( id, where );
				loading.push_back( id );
				load_imports( id );
				auto directories = std::vector<fs::path>( );
				auto error = std::error_code( );
				for( auto it = fs::directory_iterator( path, error );
				     not error and it != fs::directory_iterator( );
				     it.increment( error ) ) {
					// A link can lead back to where it is from
					if( it->is_directory( error ) and not it->is_symlink( error ) and
					    not it->path( ).filename( ).string( ).starts_with( '.' ) and
					    has_sources( it->path( ) ) ) {
						directories.push_back( it->path( ) );
					}
				}
				std::sort( directories.begin( ), directories.end( ) );
				for( auto const &directory : directories ) {
					auto const child =
					  load_directory( name + "." + directory.filename( ).string( ),
						                directory.string( ),
						                root,
						                where );
					result.units[id].children.push_back( child );
				}
				loading.pop_back( );
				result.libraries.push_back( id );
				return id;
			}

			[[nodiscard]] std::size_t load_library( std::size_t importer,
			                                        import_statement const &import ) {
				if( import.name == "std" ) {
					fail_at( import.where,
					         std::format( "std is always there, so it is not imported.  "
					                      "These parts of it are: {}",
					                      system_library_names( ) ) );
				}
				if( import.name.starts_with( "std." ) ) {
					return load_system_library( import.name, import.where );
				}
				if( import.name == result.units[importer].name ) {
					fail_at(
					  import.where,
					  std::format( "Library {} cannot import itself", import.name ) );
				}
				auto const found = find_library( importer, import );
				return load_directory(
				  import.name, found.path, found.root, import.where );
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

		/// Each directory in directory, at any depth, that has .bas files in it or
		/// in one that is in it, in order of name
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
			for( auto it = fs::recursive_directory_iterator( directory, error );
			     not error and it != fs::recursive_directory_iterator( );
			     it.increment( error ) ) {
				if( not it->is_directory( error ) ) {
					continue;
				}
				auto const &path = it->path( );
				if( find_sources( path, error ).empty( ) ) {
					continue;
				}
				auto name = std::string( "std" );
				for( auto const &part : path.lexically_relative( directory ) ) {
					if( part.string( ).find( '.' ) != std::string::npos ) {
						fail_at( { },
						         std::format( "{}: the name of a library that comes with "
						                      "the compiler cannot have a dot",
						                      path.string( ) ) );
					}
					name += "." + part.string( );
				}
				auto paths = std::vector<std::string>( );
				for( auto file = fs::directory_iterator( path, error );
				     not error and file != fs::directory_iterator( );
				     file.increment( error ) ) {
					if( is_source( *file ) ) {
						paths.push_back( file->path( ).string( ) );
					}
				}
				check( );
				std::ranges::sort( paths );
				result.push_back(
				  system_library{ std::move( name ), std::move( paths ), 0, { } } );
			}
			check( );
			std::ranges::sort( result, { }, &system_library::name );
			auto next_file = sources::first_system_library;
			for( auto &library : result ) {
				if( library.name.find( '.' ) == library.name.rfind( '.' ) ) {
					auto const top =
					  directory / std::string_view( library.name ).substr( 4 );
					for( auto const &path : find_sources( top, error ) ) {
						add_provided_names( path, library.provides );
					}
					check( );
					if( library.provides.empty( ) ) {
						library.provides.push_back( library.name );
					}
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
	                   std::string const &std_dir, sources &result,
	                   bool every_import, unsaved_file *unsaved,
	                   bool check_library_source ) {
		auto const prelude_dir = std_dir.empty( ) ? fs::path( prelude_path )
		                                          : fs::path( std_dir ) / "prelude";
		auto const std_library_dir =
		  std_dir.empty( ) ? fs::path( prelude_path ).parent_path( ) / "std"
		                   : fs::path( std_dir ) / "std";
		auto load = loader{ result, import_dirs, prelude_dir };
		load.every_import = every_import;
		load.unsaved = unsaved;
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
		auto const prelude_files = find_prelude_files( prelude_dir );
		auto const system_libraries = find_system_libraries( std_library_dir );
		// A file that comes with the compiler is not a program.  It is checked as
		// part of what it belongs to, which a program made up here imports
		auto library_program = std::optional<std::string>( );
		if( check_library_source ) {
			auto const is_checked = [&]( fs::path const &file ) {
				return is_same_file( file, path );
			};
			if( std::ranges::any_of( prelude_files, is_checked ) ) {
				library_program = "";
			}
			for( auto const &library : system_libraries ) {
				if( std::ranges::any_of( library.paths, is_checked ) ) {
					library_program = std::format( "import {}\n", library.name );
				}
			}
			if( library_program ) {
				load.library_source = &path;
			}
		}
		for( auto const &entry : prelude_files ) {
			auto source = load.read_system_file( entry, { } );
			auto const id = load.add_file( sources::prelude_unit,
			                               std::move( source.path ),
			                               std::move( source.text ) );
			load.read( id );
		}
		// The places the prelude does not use, then those for the files that are
		// only used when they are imported
		result.files.resize( sources::first_system_library );
		result.system_libraries = system_libraries;
		result.files.resize( result.files.size( ) + ast::system_library_capacity );
		if( library_program ) {
			auto const id = load.add_file(
			  sources::program_unit, path, std::move( *library_program ) );
			load.read( id );
		} else {
			load.add_files( sources::program_unit, { } );
		}
		load.loading.push_back( sources::program_unit );
		load.load_imports( sources::program_unit );
	}
} // namespace daw::basically
