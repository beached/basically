// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <exception>

namespace daw::basically::impl {
	[[noreturn, gnu::noinline]] inline void do_error( ) {
		std::terminate( );
	}
} // namespace daw::basically::impl

#define daw_fail_if( Condition )          \
	do {                                    \
		if( !!( Condition ) ) {              \
			::daw::basically::impl::do_error( ); \
		}                                     \
	} while( false )
