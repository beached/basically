// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/check.h"

#include <chrono>
#include <string>
#include <vector>

namespace daw::basically::compile {
	/// Works out the value of a checked expression while compiling.  The
	/// program checked so far is compiled for this machine and run with LLVM's
	/// JIT in a child process, so that a crash or an endless loop cannot stop
	/// the compiler.  The value is coded as check::evaluation says: a token for
	/// each part, i or u and a 64 bit integer, f and a double, t and a 64 bit
	/// length and that many units, [ and a 64 bit count and that many values, or
	/// o and the value of each member variable of an object.
	/// library_dirs are where the runtime and utf8proc libraries are, and limit
	/// is how long each can run.  Several are worked out in order, in one
	/// process.  The results stop at the first that is not ok
	[[nodiscard]] std::vector<check::evaluation> evaluate( check::program const &prog,
	                                                       std::vector<ast::ASTNode const *> const &expressions,
	                                                       std::vector<std::string> const &library_dirs,
	                                                       std::chrono::seconds limit );
} // namespace daw::basically::compile
