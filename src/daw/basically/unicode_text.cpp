// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/unicode_text.h"

#include <utf8proc.h>

#include <algorithm>
#include <cstdlib>
#include <format>
#include <memory>

namespace daw::basically::unicode {
	namespace {
		struct range {
			std::uint32_t first;
			std::uint32_t last;
		};

		template<std::size_t N>
		[[nodiscard]] bool in( range const ( &ranges )[N], std::uint32_t cp ) {
			return std::any_of(
			  std::begin( ranges ), std::end( ranges ), [cp]( range r ) {
				  return r.first <= cp and cp <= r.last;
			  } );
		}

		// XID_Start and XID_Continue are general categories, apart from these.
		// They were found by comparing every code point with Unicode 18's
		// DerivedCoreProperties.txt
		constexpr range also_start[] = {
		  { 0x1885, 0x1886 }, { 0x2118, 0x2118 }, { 0x212E, 0x212E } };
		constexpr range not_start[] = {
		  { 0x0E33, 0x0E33 }, { 0x0EB3, 0x0EB3 }, { 0xFF9E, 0xFF9F } };
		constexpr range also_continue[] = { { 0x00B7, 0x00B7 },
		                                    { 0x0387, 0x0387 },
		                                    { 0x1369, 0x1371 },
		                                    { 0x19DA, 0x19DA },
		                                    { 0x2118, 0x2118 },
		                                    { 0x212E, 0x212E },
		                                    { 0x30FB, 0x30FB },
		                                    { 0xFF65, 0xFF65 } };
		// In neither, though they are letters
		constexpr range not_in_names[] = { { 0x037A, 0x037A },
		                                   { 0x2E2F, 0x2E2F },
		                                   { 0xFC5E, 0xFC63 },
		                                   { 0xFDFA, 0xFDFB },
		                                   { 0xFE70, 0xFE70 },
		                                   { 0xFE72, 0xFE72 },
		                                   { 0xFE74, 0xFE74 },
		                                   { 0xFE76, 0xFE76 },
		                                   { 0xFE78, 0xFE78 },
		                                   { 0xFE7A, 0xFE7A },
		                                   { 0xFE7C, 0xFE7C },
		                                   { 0xFE7E, 0xFE7E } };
		// The Default_Ignorable_Code_Points that are letters or marks.  They are
		// not seen, so names with and without one would look the same
		constexpr range invisible[] = { { 0x034F, 0x034F },
		                                { 0x115F, 0x1160 },
		                                { 0x17B4, 0x17B5 },
		                                { 0x180B, 0x180D },
		                                { 0x180F, 0x180F },
		                                { 0x3164, 0x3164 },
		                                { 0xFE00, 0xFE0F },
		                                { 0xFFA0, 0xFFA0 },
		                                { 0xE0100, 0xE01EF } };

		/// What a general category means for names and for showing source
		enum class Kind { Letter, Mark, DigitOrConnector, Space, Control, Other };

		[[nodiscard]] Kind kind_of( std::uint32_t cp ) {
			switch( utf8proc_category( static_cast<utf8proc_int32_t>( cp ) ) ) {
			case UTF8PROC_CATEGORY_LU:
			case UTF8PROC_CATEGORY_LL:
			case UTF8PROC_CATEGORY_LT:
			case UTF8PROC_CATEGORY_LM:
			case UTF8PROC_CATEGORY_LO:
			case UTF8PROC_CATEGORY_NL:
				return Kind::Letter;
			case UTF8PROC_CATEGORY_MN:
			case UTF8PROC_CATEGORY_MC:
				return Kind::Mark;
			case UTF8PROC_CATEGORY_ND:
			case UTF8PROC_CATEGORY_PC:
				return Kind::DigitOrConnector;
			case UTF8PROC_CATEGORY_ZS:
				return Kind::Space;
			case UTF8PROC_CATEGORY_ZL:
			case UTF8PROC_CATEGORY_ZP:
			case UTF8PROC_CATEGORY_CC:
			case UTF8PROC_CATEGORY_CF:
				return Kind::Control;
			case UTF8PROC_CATEGORY_CN:
			case UTF8PROC_CATEGORY_ME:
			case UTF8PROC_CATEGORY_NO:
			case UTF8PROC_CATEGORY_PD:
			case UTF8PROC_CATEGORY_PS:
			case UTF8PROC_CATEGORY_PE:
			case UTF8PROC_CATEGORY_PI:
			case UTF8PROC_CATEGORY_PF:
			case UTF8PROC_CATEGORY_PO:
			case UTF8PROC_CATEGORY_SM:
			case UTF8PROC_CATEGORY_SC:
			case UTF8PROC_CATEGORY_SK:
			case UTF8PROC_CATEGORY_SO:
			case UTF8PROC_CATEGORY_CS:
			case UTF8PROC_CATEGORY_CO:
				break;
			}
			return Kind::Other;
		}

		[[nodiscard]] bool is_letter( std::uint32_t cp ) {
			return kind_of( cp ) == Kind::Letter and not in( not_in_names, cp ) and
			       not in( invisible, cp );
		}

		/// Whether showing it as it is would not show that it is there
		[[nodiscard]] bool is_unseen( std::uint32_t cp ) {
			auto const kind = kind_of( cp );
			return in( invisible, cp ) or ( kind == Kind::Control and cp != '\t' ) or
			       ( kind == Kind::Space and cp != ' ' );
		}

		/// The character, when it can be seen, and its number
		[[nodiscard]] std::string described( std::uint32_t cp,
		                                     std::string_view bytes ) {
			auto const number = std::format( "U+{:04X}", cp );
			// A mark would go on whatever is before it
			bool const is_mark = kind_of( cp ) == Kind::Mark;
			return is_unseen( cp ) or is_mark
			         ? number
			         : std::format( "{} ({})", bytes, number );
		}

		[[nodiscard]] std::string normalized( std::string_view text ) {
			utf8proc_uint8_t *result = nullptr;
			auto const size = utf8proc_map(
			  reinterpret_cast<utf8proc_uint8_t const *>( text.data( ) ),
			  static_cast<utf8proc_ssize_t>( text.size( ) ),
			  &result,
			  static_cast<utf8proc_option_t>( UTF8PROC_STABLE | UTF8PROC_COMPOSE ) );
			auto const owner =
			  std::unique_ptr<utf8proc_uint8_t, decltype( &std::free )>( result,
			                                                             &std::free );
			return size < 0 ? std::string( text )
			                : std::string( reinterpret_cast<char const *>( result ),
			                               static_cast<std::size_t>( size ) );
		}

		/// How the code points are written as escapes, e.g. U+0065 U+0301
		[[nodiscard]] std::string numbers( std::string_view text ) {
			auto result = std::string( );
			while( not text.empty( ) ) {
				auto const cp = first_code_point( text );
				if( cp.length == 0 ) {
					break;
				}
				result +=
				  std::format( "{}U+{:04X}", result.empty( ) ? "" : " ", cp.value );
				text.remove_prefix( cp.length );
			}
			return result;
		}
	} // namespace

	code_point first_code_point( std::string_view text ) {
		if( static_cast<unsigned char>( text.front( ) ) < 0x80U ) {
			return { static_cast<unsigned char>( text.front( ) ), 1 };
		}
		auto cp = utf8proc_int32_t{ };
		auto const length = utf8proc_iterate(
		  reinterpret_cast<utf8proc_uint8_t const *>( text.data( ) ),
		  static_cast<utf8proc_ssize_t>( text.size( ) ),
		  &cp );
		if( length < 1 ) {
			return { };
		}
		return { static_cast<std::uint32_t>( cp ),
		         static_cast<std::size_t>( length ) };
	}

	bool is_direction_control( std::uint32_t cp ) {
		return ( cp >= 0x202AU and cp <= 0x202EU ) or
		       ( cp >= 0x2066U and cp <= 0x2069U );
	}

	bool is_name_start( std::uint32_t cp ) {
		return cp == '_' or in( also_start, cp ) or
		       ( is_letter( cp ) and not in( not_start, cp ) );
	}

	bool is_name_continue( std::uint32_t cp ) {
		auto const kind = kind_of( cp );
		return is_letter( cp ) or in( also_continue, cp ) or
		       ( ( kind == Kind::Mark or kind == Kind::DigitOrConnector ) and
		         not in( invisible, cp ) );
	}

	std::optional<problem> check_text( std::string_view text ) {
		for( std::size_t n = 0; n < text.size( ); ) {
			if( static_cast<unsigned char>( text[n] ) < 0x80U ) {
				++n;
				continue;
			}
			auto const cp = first_code_point( text.substr( n ) );
			if( cp.length == 0 ) {
				return problem{
				  n,
				  std::format(
				    "Source must be UTF-8, which the byte {:02X} here is not part of",
				    static_cast<unsigned>( static_cast<unsigned char>( text[n] ) ) ) };
			}
			if( is_direction_control( cp.value ) ) {
				return problem{
				  n,
				  std::format(
				    "U+{0:04X} changes the direction of the text after it, so source "
				    "can look like "
				    "something it is not.  In a string, write it as \\u{0:04X}",
				    cp.value ) };
			}
			n += cp.length;
		}
		return std::nullopt;
	}

	std::optional<problem> check_name( std::string_view name ) {
		if( std::all_of( name.begin( ), name.end( ), []( char c ) {
			    return static_cast<unsigned char>( c ) < 0x80U;
		    } ) ) {
			return std::nullopt;
		}
		for( std::size_t n = 0; n < name.size( ); ) {
			auto const cp = first_code_point( name.substr( n ) );
			if( cp.length == 0 ) {
				return problem{ n, "A name must be UTF-8" };
			}
			auto const what = [&] {
				return described( cp.value, name.substr( n, cp.length ) );
			};
			if( not is_name_continue( cp.value ) ) {
				return problem{ n,
				                std::format( "{} cannot be in a name.  Names have "
				                             "letters, digits, combining marks and _",
				                             what( ) ) };
			}
			if( n == 0 and not is_name_start( cp.value ) ) {
				return problem{
				  n,
				  std::format( "A name cannot start with {}, only with a letter or _",
				               what( ) ) };
			}
			n += cp.length;
		}
		auto const composed = normalized( name );
		if( composed == name ) {
			return std::nullopt;
		}
		// Where they first differ, at the start of a code point
		auto at = static_cast<std::size_t>(
		  std::mismatch(
		    name.begin( ), name.end( ), composed.begin( ), composed.end( ) )
		    .first -
		  name.begin( ) );
		while( at > 0 and at < name.size( ) and
		       ( static_cast<unsigned char>( name[at] ) & 0xC0U ) == 0x80U ) {
			--at;
		}
		return problem{
		  at,
		  std::format( "The name {} is not in Unicode's normalization form C, so "
		               "it could look the same as "
		               "a different name.  It is {}, and must be {}",
		               name,
		               numbers( name ),
		               numbers( composed ) ) };
	}

	std::string shown( std::string_view line ) {
		auto result = std::string( );
		while( not line.empty( ) ) {
			auto const cp = first_code_point( line );
			if( cp.length == 0 ) {
				result +=
				  std::format( "<{:02X}>",
				               static_cast<unsigned>(
				                 static_cast<unsigned char>( line.front( ) ) ) );
				line.remove_prefix( 1 );
				continue;
			}
			if( is_unseen( cp.value ) ) {
				result += std::format( "<U+{:04X}>", cp.value );
			} else {
				result += line.substr( 0, cp.length );
			}
			line.remove_prefix( cp.length );
		}
		return result;
	}
} // namespace daw::basically::unicode
