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

#include <cstdlib>

namespace daw::basically::parser::details {
	DAW_ATTRIB_NOINLINE [[nodiscard]] inline double
	parse_with_strtod( char const *first, char const *last ) {
		(void)last;
		char **end = nullptr;
		auto result = strtod( first, end );
		daw_fail_if( result == HUGE_VAL,
		             "Error parsing floating point literal, too big" );
		daw_fail_if( end == nullptr, "Invalid floating point literal" );
		daw_fail_if( *end == first, "Invalid floating point literal" );
		return result;
	}
} // namespace daw::basically::parser::details
