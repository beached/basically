// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/errors.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/source_file.h"

#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>
#include <vector>

namespace daw::basically {
	/// IMPORT name, at the start of a file
	struct import_statement {
		std::string name;
		impl::source_location where;
		/// The library's place in sources::units
		std::size_t unit = 0;
	};

	struct source_text {
		std::string path{ };
		std::string text{ };
		std::vector<LexValue> tokens{ };
		/// The place in sources::units of what it is part of
		std::size_t unit = 0;
		std::vector<import_statement> imports{ };
	};

	/// The program, the prelude, or a library: files that are compiled together
	/// and see each other's names
	struct source_unit {
		/// A library's name, as it is imported.  Empty for the others
		std::string name{ };
		/// The file or directory it is.  A library is a directory
		std::string path{ };
		std::vector<ast::SourceFile> files{ };
		/// The prelude, or a library that comes with the compiler
		bool is_system = false;
		/// The directory the outermost library it is part of was found in, where
		/// its own imports are also looked for
		std::string root{ };
		/// The libraries that are the directories in it.  Importing it imports
		/// them too
		std::vector<std::size_t> children{ };
	};

	/// A warning found while parsing, and where it is
	struct parse_warning {
		std::string message;
		impl::source_location where;
	};

	/// A library that comes with the compiler, which a program has to import: a
	/// directory in the std directory, at any depth
	struct system_library {
		/// std. and the directories' names, such as std.hash_map
		std::string name;
		/// The .bas files of its directory, in order of path.  Those of its
		/// subdirectories are libraries of their own
		std::vector<std::string> paths;
		/// The place in sources::files of the first of them.  The others follow it
		std::size_t first_file;
		/// The names in it that a program uses, for the error when it is not
		/// imported.  Those of a namespace or class are part of it.  They are the
		/// library's name, or what a line of a file's first comments says:
		/// ' PROVIDES: std.HashMap std.HashSet.  Only a library directly in std
		/// has any, with what those in it say
		std::vector<std::string> provides;
	};

	/// Everything that is compiled
	struct sources {
		static constexpr std::size_t program_unit = 0;
		static constexpr std::size_t prelude_unit = 1;
		/// The place in files of the first library that comes with the compiler
		static constexpr std::size_t first_system_library =
		  1 + ast::prelude_file_capacity;

		/// Numbered by SourceFile
		std::deque<source_text> files{ };
		std::vector<source_unit> units{ };
		/// The libraries, each after those it imports
		std::vector<std::size_t> libraries{ };
		/// Set by the parser
		std::vector<parse_warning> warnings{ };
		/// All that there are, in order of name, imported or not
		std::vector<system_library> system_libraries{ };

		/// The library that comes with the compiler that has a full name, such as
		/// std.hash_map for std.HashMap, or empty
		[[nodiscard]] std::string_view
		system_library_of( std::string_view name ) const;

		[[nodiscard]] source_text const &file( ast::SourceFile f ) const {
			return files.at( static_cast<std::size_t>( f ) );
		}

		[[nodiscard]] source_unit const &unit_of( ast::SourceFile f ) const {
			return units.at( file( f ).unit );
		}

		[[nodiscard]] bool is_program( ast::SourceFile f ) const {
			return file( f ).unit == program_unit;
		}

		[[nodiscard]] bool is_library( ast::SourceFile f ) const {
			return file( f ).unit > prelude_unit and not ast::is_system( f );
		}
	};

	/// Text to read in place of a file's, such as what an editor has not saved
	struct unsaved_file {
		std::string path{ };
		std::string text{ };
		/// Set when the file is one that was read
		bool used = false;
	};

	/// Reads the program at path, a file or a directory of them, and the
	/// libraries it imports.  A library is a directory, and import a.b is a/b.
	/// They are looked for beside what imports them, and then in import_dirs.  The prelude is the .bas files in prelude_path and
	/// the directories in it, and the libraries that come with the compiler are
	/// the directories in std beside it.  When std_dir is not empty,
	/// both are read from its prelude and std directories instead.  An error is
	/// an impl::compile_error, whose place is in result.
	///
	/// An IMPORT is only looked for before the first other line, unless
	/// every_import is set, so that a mistake above one does not hide it.
	///
	/// When unsaved is not null, its file's text is its text.  The file does not
	/// have to exist: it can be the program, or one in a directory that is
	/// compiled
	void load_sources( std::string const &path,
	                   std::vector<std::string> const &import_dirs,
	                   std::string const &prelude_path,
	                   std::string const &std_dir, sources &result,
	                   bool every_import = false, unsaved_file *unsaved = nullptr,
	                   bool check_library_source = false );
} // namespace daw::basically
