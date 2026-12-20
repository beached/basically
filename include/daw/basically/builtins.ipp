// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_string_view.h>

namespace daw::basically::builtins {
	namespace {
		// The prelude is Basically source in lib/prelude.bas, parsed before user
		// code. The lib directory is passed to the compiler via --embed-dir
		inline constexpr char prelude_source[] = {
#embed <prelude.bas>
		};

		inline constexpr daw::string_view prelude_sv =
		  daw::string_view( prelude_source, sizeof( prelude_source ) );
	} // namespace
} // namespace daw::basically::builtins
