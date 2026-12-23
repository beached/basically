// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// What Unicode source code can have in it
namespace daw::basically::unicode {
	/// Something wrong in text: how many bytes into it, and what it is
	struct problem {
		std::size_t offset = 0;
		std::string message{ };
	};

	struct code_point {
		std::uint32_t value = 0;
		/// The bytes it has, or 0 when they are not valid UTF-8
		std::size_t length = 0;
	};

	/// The code point that text, which is not empty, starts with.  Encodings that
	/// are too long and surrogates are not valid
	[[nodiscard]] code_point first_code_point( std::string_view text );

	/// Whether it changes the direction of the text after it, which can show
	/// source as something other than what it is
	[[nodiscard]] bool is_direction_control( std::uint32_t cp );

	/// Whether a name can start with it: Unicode's XID_Start, or _
	[[nodiscard]] bool is_name_start( std::uint32_t cp );

	/// Whether a name can have it after the start: Unicode's XID_Continue, other
	/// than what is invisible
	[[nodiscard]] bool is_name_continue( std::uint32_t cp );

	/// What is wrong with a file, wherever it is: bytes that are not UTF-8, or
	/// direction controls
	[[nodiscard]] std::optional<problem> check_text( std::string_view text );

	/// What is wrong with a name: a character it cannot have, or not being in
	/// normalization form C, so that names that look the same are the same
	[[nodiscard]] std::optional<problem> check_name( std::string_view name );

	/// A line of source to show in an error, with what cannot be seen, or would
	/// change how the rest looks, as <U+202E>, or <FF> for a byte that is not
	/// UTF-8
	[[nodiscard]] std::string shown( std::string_view line );
} // namespace daw::basically::unicode
