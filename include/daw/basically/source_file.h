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
	/// first file and the prelude are always there; the others have no name here
	enum class SourceFile : std::uint32_t { Program = 0, Prelude = 1 };
} // namespace daw::basically::ast
