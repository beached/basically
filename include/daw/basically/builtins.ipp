// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/source_file.h"

#include <array>
#include <string_view>

namespace daw::basically::builtins {
	namespace {
		// The prelude is Basically source in lib/prelude, parsed before user code.
		// It and lib/std are read when the compiler runs
		inline constexpr auto prelude_files = std::to_array<std::string_view>( {
		  "core.bas",
		  "text.bas",
		  "zmij.bas",
		  "eisel_lemire.bas",
		  "io.bas",
		  "numeric.bas",
		  "files.bas",
		  "optional.bas",
		  "integers.bas",
		  "bits.bas",
		  "hash.bas",
		  "errors.bas",
		} );
		static_assert( prelude_files.size( ) == ast::prelude_file_count );

		/// A library that a program has to import, in lib/std
		struct system_library {
			std::string_view name;
			std::string_view file;
			/// The names in it that a program uses, for the error when it is not
			/// imported.  Those of a namespace or class are part of it
			std::array<std::string_view, 5> has;
		};

		inline constexpr auto system_libraries = std::array{
		  system_library{ "std.hash_map", "hash_map.bas",
		                  { "std.HashMap", "std.HashSet", "std.Entry", { }, { } } },
		  system_library{ "std.task", "task.bas",
		                  { "std.task", { }, { }, { }, { } } },
		  system_library{ "std.time", "time.bas",
		                  { "std.time", { }, { }, { }, { } } },
		  system_library{ "std.calendar", "calendar.bas",
		                  { "std.calendar", { }, { }, { }, { } } },
		  system_library{ "std.time_zone", "time_zone.bas",
		                  { "std.time_zone", { }, { }, { }, { } } },
		  system_library{ "std.bitset", "bitset.bas",
		                  { "std.Bitset", "std.is_unsigned_integer", "std.DynamicBitset", "std.BitView", "std.MutableBitView" } },
		  system_library{ "std.char8_view", "char8_view.bas",
		                  { "std.Char8View", { }, { }, { }, { } } },
		  system_library{ "std.algorithm", "algorithm.bas",
		                  { "std.algorithm", { }, { }, { }, { } } },
		  system_library{ "std.bigint", "bigint.bas",
		                  { "std.BigInt", { }, { }, { }, { } } },
		  system_library{ "std.signal", "signal.bas",
		                  { "std.signal", { }, { }, { }, { } } } };
		static_assert( system_libraries.size( ) == ast::system_library_count );
	} // namespace
} // namespace daw::basically::builtins
