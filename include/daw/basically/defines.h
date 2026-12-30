// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_formatters.h>
#include <daw/daw_string_view.h>

#include <string_view>

#if defined( DAW_BASICALLY_CX_IMPL )
#define DAW_IMPL_CX constexpr
#else
#define DAW_IMPL_CX
#endif
