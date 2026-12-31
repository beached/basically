// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/errors.h"

#include <daw/daw_attributes.h>

#include <charconv>
#include <system_error>

namespace daw::basically::parser::details {
	/// For the literals the fast path cannot give exactly.  from_chars rounds
	/// correctly and does not use the locale
	DAW_ATTRIB_NOINLINE [[nodiscard]] inline double
	parse_with_strtod( char const *first, char const *last ) {
		double result = 0.0;
		auto const [end, ec] = std::from_chars( first, last, result );
		daw_fail_if( ec == std::errc::result_out_of_range,
		             "Floating point literal is out of range" );
		daw_fail_if( ec != std::errc{ } or end != last,
		             "Invalid floating point literal" );
		return result;
	}
} // namespace daw::basically::parser::details
