// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_string_view.h>

namespace daw::basically::ast {
	/// PUBLIC/PRIVATE on a class member.  Default is public, but records that
	/// nothing was stated
	enum class Access { Default, Public, Private };

	[[nodiscard]] constexpr daw::string_view to_string( Access a ) noexcept {
		switch( a ) {
		case Access::Public:
			return "public";
		case Access::Private:
			return "private";
		case Access::Default:
			break;
		}
		return "default";
	}
} // namespace daw::basically::ast
