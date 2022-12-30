// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_assume.h>

#include <exception>

namespace daw::basically::impl {
	[[noreturn, gnu::noinline]] inline void do_error( ) {
		std::terminate( );
	}
} // namespace daw::basically::impl

#define daw_fail_if( ... )                                           \
	do {                                                               \
		auto const DAW_FAIL_IF_COND_ = static_cast<bool>( __VA_ARGS__ ); \
		if( DAW_FAIL_IF_COND_ ) {                                        \
			::daw::basically::impl::do_error( );                           \
		}                                                                \
		DAW_ASSUME( not( __VA_ARGS__ ) );                                \
	} while( false )

#define daw_basically_assert( ... )                                  \
	do {                                                               \
		auto const DAW_FAIL_IF_COND_ = static_cast<bool>( __VA_ARGS__ ); \
		if( not DAW_FAIL_IF_COND_ ) {                                    \
			::daw::basically::impl::do_error( );                           \
		}                                                                \
		DAW_ASSUME( __VA_ARGS__ );                                       \
	} while( false )
