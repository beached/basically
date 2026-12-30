// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <daw/daw_string_view.h>

#include <cstdint>
#include <string_view>

namespace daw::basically {
	/// The suffix a number's literal was written with.  U makes it unsigned,
	/// with the width its context gives it.  The others are the literal's type
	enum class NumericSuffix : std::uint8_t {
		None,
		U,
		I8,
		I16,
		I32,
		I64,
		I128,
		U8,
		U16,
		U32,
		U64,
		U128,
		F32,
		F64
	};

	struct numeric_suffix_spelling {
		daw::string_view text;
		NumericSuffix suffix;
		std::string_view type_name;
	};

	/// The suffixes, as the lexer leaves them.  They can be written in either
	/// case
	inline constexpr numeric_suffix_spelling numeric_suffixes[] = {
	  { "u", NumericSuffix::U, "" },
	  { "i8", NumericSuffix::I8, "Int8" },
	  { "i16", NumericSuffix::I16, "Int16" },
	  { "i32", NumericSuffix::I32, "Int32" },
	  { "i64", NumericSuffix::I64, "Int64" },
	  { "i128", NumericSuffix::I128, "Int128" },
	  { "u8", NumericSuffix::U8, "UInt8" },
	  { "u16", NumericSuffix::U16, "UInt16" },
	  { "u32", NumericSuffix::U32, "UInt32" },
	  { "u64", NumericSuffix::U64, "UInt64" },
	  { "u128", NumericSuffix::U128, "UInt128" },
	  { "fp32", NumericSuffix::F32, "Float32" },
	  { "fp64", NumericSuffix::F64, "Float64" } };

	/// The name of the type a suffix gives a literal, or empty when its context
	/// does
	[[nodiscard]] constexpr std::string_view
	suffix_type_name( NumericSuffix suffix ) {
		for( auto const &s : numeric_suffixes ) {
			if( s.suffix == suffix ) {
				return s.type_name;
			}
		}
		return { };
	}

	/// Removes the suffix from the end of a number's token and gives which it
	/// was.  A &H number's digits can be f, but its suffix cannot be fp32
	[[nodiscard]] constexpr NumericSuffix
	split_numeric_suffix( daw::string_view &number ) {
		for( auto const &s : numeric_suffixes ) {
			if( number.ends_with( s.text ) ) {
				number.remove_suffix( s.text.size( ) );
				return s.suffix;
			}
		}
		return NumericSuffix::None;
	}
} // namespace daw::basically
