// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "lexer/lexer_types.h"

#include <daw/daw_string_view.h>
#include <daw/vector.h>

namespace daw::basically::lexer {
#if defined( DAW_BASICALLY_CX_IMPL )
	constexpr
#endif
	  daw::vector<LexValue>
	  lexer( daw::string_view source );
} // namespace daw::basically::lexer

