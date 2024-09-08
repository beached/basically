// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_assume.h>
#include <daw/daw_string_view.h>

#include <exception>
#include <iostream>

namespace daw::basically::impl {
	[[noreturn]] DAW_ATTRIB_NOINLINE inline void
	do_error( daw::string_view error_message ) {
		std::cerr << "Error: ";
		std::cerr.write( error_message.data( ),
		                 static_cast<std::streamsize>( error_message.size( ) ) );
		std::cerr << '\n';
		std::terminate( );
	}
} // namespace daw::basically::impl

#define daw_fail_if( Condition, Message )                          \
	do {                                                             \
		auto const DAW_FAIL_IF_COND_ = static_cast<bool>( Condition ); \
		if( DAW_FAIL_IF_COND_ ) {                                      \
			::daw::basically::impl::do_error( Message );                 \
		}                                                              \
	} while( false )

#define daw_basically_assert( Condition, Message )                 \
	do {                                                             \
		auto const DAW_FAIL_IF_COND_ = static_cast<bool>( Condition ); \
		if( not DAW_FAIL_IF_COND_ ) {                                  \
			::daw::basically::impl::do_error( Message );                 \
		}                                                              \
	} while( false )

#define not_implemented( ) ::daw::basically::impl::do_error( "Not implemented" )
