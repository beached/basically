// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <fmt/format.h>

#include <daw/daw_string_view.h>

#include <string_view>

#if defined( DAW_BASICALLY_CX_IMPL )
#define DAW_IMPL_CX constexpr
#else
#define DAW_IMPL_CX
#endif

template<>
struct fmt::formatter<daw::string_view> {
	template<typename ParseContext>
	constexpr auto parse( ParseContext &ctx ) {
		return ctx.begin( );
	}

	template<typename FormatContext>
	constexpr auto format( daw::string_view sv, FormatContext &ctx ) {
		return fmt::format_to( ctx.out( ), "{}",
		                       static_cast<std::string_view>( sv ) );
	}
};
