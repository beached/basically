// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <cstddef>
#include <format>
#include <string>

namespace daw::basically::ast {
	/// While a function with a pack is copied for a call, the pack's arguments.
	/// Copying then expands what uses the pack: FOREACH over it becomes a copy
	/// of its body for each argument, and its Size( ) the number of them
	struct pack_expansion {
		/// The pack parameter's name, and how many arguments it has
		std::string pack;
		std::size_t count = 0;
		/// In a copy of a FOREACH body: its variable, and the parameter of the
		/// argument it stands for
		std::string variable{ };
		std::string element{ };
		/// FOREACH bodies being copied for the pack, and loops inside them, as
		/// BREAK and CONTINUE need a loop of their own there
		unsigned unrolled = 0;
		unsigned loops = 0;
	};

	/// The expansion being made, or null
	inline thread_local pack_expansion *current_expansion = nullptr;

	/// The name of the parameter for the pack's argument n, which a program
	/// cannot write
	[[nodiscard]] inline std::string pack_element( std::string const &pack, std::size_t n ) {
		return std::format( "{}.{}", pack, n );
	}
} // namespace daw::basically::ast
