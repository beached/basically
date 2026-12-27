// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/source_file.h"

#include <daw/daw_string_view.h>

#include <array>
#include <string_view>

namespace daw::basically::builtins {
	namespace {
		// The prelude is Basically source in lib/prelude/*.bas, parsed before user
		// code. The lib directory is passed to the compiler via --embed-dir
		inline constexpr char prelude_core_source[] = {
#embed <prelude/core.bas>
		};
		inline constexpr char prelude_text_source[] = {
#embed <prelude/text.bas>
		};
		inline constexpr char prelude_zmij_source[] = {
#embed <prelude/zmij.bas>
		};
		inline constexpr char prelude_eisel_lemire_source[] = {
#embed <prelude/eisel_lemire.bas>
		};
		inline constexpr char prelude_io_source[] = {
#embed <prelude/io.bas>
		};
		inline constexpr char prelude_numeric_source[] = {
#embed <prelude/numeric.bas>
		};
		inline constexpr char prelude_files_source[] = {
#embed <prelude/files.bas>
		};
		inline constexpr char prelude_optional_source[] = {
#embed <prelude/optional.bas>
		};
		inline constexpr char prelude_integers_source[] = {
#embed <prelude/integers.bas>
		};
		inline constexpr char prelude_bits_source[] = {
#embed <prelude/bits.bas>
		};
		inline constexpr char prelude_hash_source[] = {
#embed <prelude/hash.bas>
		};
		inline constexpr char prelude_errors_source[] = {
#embed <prelude/errors.bas>
		};

		struct prelude_file {
			std::string_view file;
			std::string_view source;
		};

		inline constexpr auto prelude_files = std::array{
		  prelude_file{ "core.bas", { prelude_core_source, sizeof( prelude_core_source ) } },
		  prelude_file{ "text.bas", { prelude_text_source, sizeof( prelude_text_source ) } },
		  prelude_file{ "zmij.bas", { prelude_zmij_source, sizeof( prelude_zmij_source ) } },
		  prelude_file{ "eisel_lemire.bas",
		                { prelude_eisel_lemire_source, sizeof( prelude_eisel_lemire_source ) } },
		  prelude_file{ "io.bas", { prelude_io_source, sizeof( prelude_io_source ) } },
		  prelude_file{ "numeric.bas", { prelude_numeric_source, sizeof( prelude_numeric_source ) } },
		  prelude_file{ "files.bas", { prelude_files_source, sizeof( prelude_files_source ) } },
		  prelude_file{ "optional.bas", { prelude_optional_source, sizeof( prelude_optional_source ) } },
		  prelude_file{ "integers.bas", { prelude_integers_source, sizeof( prelude_integers_source ) } },
		  prelude_file{ "bits.bas", { prelude_bits_source, sizeof( prelude_bits_source ) } },
		  prelude_file{ "hash.bas", { prelude_hash_source, sizeof( prelude_hash_source ) } },
		  prelude_file{ "errors.bas", { prelude_errors_source, sizeof( prelude_errors_source ) } } };
		static_assert( prelude_files.size( ) == ast::prelude_file_count );

		// The libraries that a program has to import, in lib/std
		inline constexpr char hash_map_source[] = {
#embed <std/hash_map.bas>
		};

		inline constexpr char task_source[] = {
#embed <std/task.bas>
		};

		inline constexpr char time_source[] = {
#embed <std/time.bas>
		};

		inline constexpr char calendar_source[] = {
#embed <std/calendar.bas>
		};

		inline constexpr char time_zone_source[] = {
#embed <std/time_zone.bas>
		};

		inline constexpr char bitset_source[] = {
#embed <std/bitset.bas>
		};

		inline constexpr char char8_view_source[] = {
#embed <std/char8_view.bas>
		};

		inline constexpr char algorithm_source[] = {
#embed <std/algorithm.bas>
		};

		inline constexpr char bigint_source[] = {
#embed <std/bigint.bas>
		};

		struct system_library {
			std::string_view name;
			std::string_view file;
			std::string_view source;
			/// The names in it that a program uses, for the error when it is not
			/// imported.  Those of a namespace or class are part of it
			std::array<std::string_view, 5> has;
		};

		inline constexpr auto system_libraries = std::array{
		  system_library{ "std.hash_map", "hash_map.bas", { hash_map_source, sizeof( hash_map_source ) },
		                  { "std.HashMap", "std.HashSet", "std.Entry", { }, { } } },
		  system_library{ "std.task", "task.bas", { task_source, sizeof( task_source ) },
		                  { "std.task", { }, { }, { }, { } } },
		  system_library{ "std.time", "time.bas", { time_source, sizeof( time_source ) },
		                  { "std.time", { }, { }, { }, { } } },
		  system_library{ "std.calendar", "calendar.bas", { calendar_source, sizeof( calendar_source ) },
		                  { "std.calendar", { }, { }, { }, { } } },
		  system_library{ "std.time_zone", "time_zone.bas", { time_zone_source, sizeof( time_zone_source ) },
		                  { "std.time_zone", { }, { }, { }, { } } },
		  system_library{ "std.bitset", "bitset.bas", { bitset_source, sizeof( bitset_source ) },
		                  { "std.Bitset", "std.is_unsigned_integer", "std.DynamicBitset", "std.BitView",
		                    "std.MutableBitView" } },
		  system_library{ "std.char8_view", "char8_view.bas", { char8_view_source, sizeof( char8_view_source ) },
		                  { "std.Char8View", { }, { }, { }, { } } },
		  system_library{ "std.algorithm", "algorithm.bas", { algorithm_source, sizeof( algorithm_source ) },
		                  { "std.algorithm", { }, { }, { }, { } } },
		  system_library{ "std.bigint", "bigint.bas", { bigint_source, sizeof( bigint_source ) },
		                  { "std.BigInt", { }, { }, { }, { } } } };
		static_assert( system_libraries.size( ) == ast::system_library_count );
	} // namespace
} // namespace daw::basically::builtins
