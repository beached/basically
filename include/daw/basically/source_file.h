// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <cstdint>

namespace daw::basically::ast {
	/// Which file a node's source is in: a place in sources::files.  The program's
	/// first file and the prelude files are always there; the others have no name here
	enum class SourceFile : std::uint32_t { Program = 0, Prelude = 1 };

	/// The most files that the prelude can have.  lib/prelude/prelude.txt lists
	/// them, and they have the first places after the program's first file
	inline constexpr std::uint32_t prelude_file_capacity = 256;

	/// The most files that the libraries that come with the compiler, such as
	/// std.hash_map, can have together.  They have the places after the prelude's,
	/// also when they are not imported
	inline constexpr std::uint32_t system_library_capacity = 2048;

	/// Whether a file is one of the prelude files
	[[nodiscard]] constexpr bool is_prelude( SourceFile f ) {
		auto const n = static_cast<std::uint32_t>( f );
		return n >= 1 and n <= prelude_file_capacity;
	}

	/// Whether a file is the prelude or a library that comes with the compiler.
	/// Only those can add to NAMESPACE std, and use names that start with __ and
	/// the compiler's own INTRINSICs
	[[nodiscard]] constexpr bool is_system( SourceFile f ) {
		auto const n = static_cast<std::uint32_t>( f );
		return n >= 1 and n <= prelude_file_capacity + system_library_capacity;
	}
} // namespace daw::basically::ast
