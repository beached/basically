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
		// The prelude is Basically source in lib/prelude.bas, parsed before user
		// code. The lib directory is passed to the compiler via --embed-dir
		inline constexpr char prelude_source[] = {
#embed <prelude.bas>
		};

		inline constexpr daw::string_view prelude_sv =
		  daw::string_view( prelude_source, sizeof( prelude_source ) );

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

		struct system_library {
			std::string_view name;
			std::string_view file;
			std::string_view source;
			/// The names in it that a program uses, for the error when it is not
			/// imported.  Those of a namespace or class are part of it
			std::array<std::string_view, 3> has;
		};

		inline constexpr auto system_libraries = std::array{
		  system_library{ "std.hash_map", "hash_map.bas", { hash_map_source, sizeof( hash_map_source ) },
		                  { "std.HashMap", "std.HashSet", "std.Entry" } },
		  system_library{ "std.task", "task.bas", { task_source, sizeof( task_source ) },
		                  { "std.task", { }, { } } },
		  system_library{ "std.time", "time.bas", { time_source, sizeof( time_source ) },
		                  { "std.time", { }, { } } },
		  system_library{ "std.calendar", "calendar.bas", { calendar_source, sizeof( calendar_source ) },
		                  { "std.calendar", { }, { } } },
		  system_library{ "std.time_zone", "time_zone.bas", { time_zone_source, sizeof( time_zone_source ) },
		                  { "std.time_zone", { }, { } } },
		  system_library{ "std.bitset", "bitset.bas", { bitset_source, sizeof( bitset_source ) },
		                  { "std.Bitset", "std.is_unsigned_integer", { } } },
		  system_library{ "std.char8_view", "char8_view.bas", { char8_view_source, sizeof( char8_view_source ) },
		                  { "std.Char8View", { }, { } } } };
		static_assert( system_libraries.size( ) == ast::system_library_count );
	} // namespace
} // namespace daw::basically::builtins
