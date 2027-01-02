// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/source_file.h"

#include <daw/daw_assume.h>
#include <daw/daw_string_view.h>

#include <cstdint>
#include <exception>
#include <iostream>
#include <string>
#include <vector>

namespace daw::basically::impl {
	/// Where in the source an error is: a line and column counting from 1, or 0
	/// when not known, and which file it is in
	struct source_location {
		std::uint32_t line = 0;
		std::uint32_t column = 0;
		ast::SourceFile file = ast::SourceFile::Program;

		[[nodiscard]] constexpr bool in_prelude( ) const {
			return ast::is_system( file );
		}
	};

	/// What the compiler is working on.  Each pass keeps it up to date, so that
	/// an error says where it is
	inline thread_local source_location error_location{ };

	/// A line printed after an error: text, and the source line it is about when
	/// where says one
	struct error_note {
		std::string text;
		source_location where{ };
	};

	/// A program that does not compile: what is wrong, and where
	struct compile_error : std::exception {
		std::string message;
		source_location where;
		/// Whether where was set by the part of the compiler that knows it best,
		/// e.g. the parser's token
		bool located = false;
		/// How it came to be wrong, one step to a line
		std::vector<error_note> notes{ };

		compile_error( std::string m, source_location w )
		  : message( std::move( m ) )
		  , where( w ) {}

		[[nodiscard]] char const *what( ) const noexcept override {
			return message.c_str( );
		}
	};

	[[noreturn]] DAW_ATTRIB_NOINLINE inline void
	do_error( daw::string_view error_message ) {
		throw compile_error(
		  std::string( error_message.data( ), error_message.size( ) ),
		  error_location );
	}

	/// Records what is being worked on, and puts back what was before when it
	/// ends
	class location_scope {
		source_location saved = error_location;

	public:
		explicit location_scope( std::uint32_t line, ast::SourceFile file ) {
			if( line != 0 ) {
				error_location = source_location{ line, 0, file };
			}
		}
		explicit location_scope( source_location where ) {
			if( where.line != 0 ) {
				error_location = where;
			}
		}
		location_scope( location_scope const & ) = delete;
		location_scope &operator=( location_scope const & ) = delete;
		~location_scope( ) {
			error_location = saved;
		}
	};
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
