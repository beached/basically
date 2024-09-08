// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_attributes.h>
#include <daw/daw_consteval.h>
#include <daw/daw_string_view.h>

#include <cstddef>
#include <utility>

namespace daw::basically::utility {
	template<std::size_t N>
	struct static_string {
		char const value[N];

	private:
		template<std::size_t... Is>
		DAW_ATTRIB_INLINE DAW_CONSTEVAL static_string( char const *s,
		                                               std::index_sequence<Is...> )
		  : value{ s[Is]... } {}

	public:
		DAW_ATTRIB_INLINE DAW_CONSTEVAL static_string( char const ( &s )[N] )
		  : static_string( s, std::make_index_sequence<N>{ } ) {}

		DAW_ATTRIB_INLINE DAW_CONSTEVAL static std::size_t size( ) noexcept {
			return N - 1;
		}

		DAW_ATTRIB_INLINE constexpr char const *data( ) const noexcept {
			return value;
		}

		DAW_ATTRIB_INLINE explicit constexpr operator daw::string_view( ) const {
			return daw::string_view( data( ), size( ) );
		}

		constexpr auto operator<=>( static_string const & ) const = default;
	};
	template<std::size_t N>
	static_string( char const ( & )[N] ) -> static_string<N>;
} // namespace daw::basically::utility
