// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "check.h"

#include <cstdint>
#include <string>

namespace daw::basically::compile {
	/// What compile( ) makes, besides the program's code
	struct compile_options {
		/// Debug information, as with -g
		bool debug = false;
		/// The program's source file, for debug information
		std::string source_path{ };
		/// The target's triple and data layout, so that sizes and the layout of
		/// classes are the target's
		std::string triple{ };
		std::string data_layout{ };
		/// The most bytes one variable or temporary can have on the stack, so
		/// that a large fixed array is a compile error, not a crash.  0 is no
		/// limit
		std::uint64_t stack_limit = 65536;
	};

	/// Generates LLVM IR for a checked program and returns it as text.  When the
	/// program has a Main, a C main is added that builds its String[] from the
	/// command line
	[[nodiscard]] std::string compile( check::program const &prog,
	                                   compile_options const &options = { } );
} // namespace daw::basically::compile
