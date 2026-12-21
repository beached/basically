// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "check.h"

#include <string>

namespace daw::basically::compile {
	/// Generates LLVM IR for a checked program and returns it as text.  When the
	/// program has a Main, a C main is added that builds its String[] from the
	/// command line
	[[nodiscard]] std::string compile( check::program const &prog );
} // namespace daw::basically::compile
