// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/defines.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/numeric_suffix.h"

#include <daw/daw_attributes.h>
#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>
#include <daw/vector.h>

#include <iterator>
#include <string>
#include <vector>

namespace daw::basically::lexer {
	namespace {
		constexpr bool is_char_control( char c ) {
			auto const uc = static_cast<unsigned char>( c );
			if( uc < 0x20U ) {
				return not( c == '\t' or c == '\n' or c == '\r' );
			}
			return uc == 127U;
		}

		constexpr bool is_digit( char c ) {
			return c >= '0' and c <= '9';
		}

		constexpr bool is_hex_digit( char c ) {
			return is_digit( c ) or ( c >= 'A' and c <= 'F' ) or
			       ( c >= 'a' and c <= 'f' );
		}

		constexpr bool is_binary_digit( char c ) {
			return c == '0' or c == '1';
		}

		constexpr char to_upper( char c ) {
			if( c >= 'a' and c <= 'z' ) {
				return static_cast<char>( c - ( 'a' - 'A' ) );
			}
			return c;
		}

		constexpr bool match_ascii_nc( daw::string_view upper_lhs,
		                               daw::string_view rhs ) noexcept {
			if( upper_lhs.size( ) != rhs.size( ) ) {
				return false;
			}
			for( std::size_t n = 0; n < upper_lhs.size( ); ++n ) {
				if( upper_lhs[n] != to_upper( rhs[n] ) ) {
					return false;
				}
			}
			return true;
		}

		struct Keyword {
			daw::string_view name;
			LexTypes type;
		};

		// Keywords are matched as whole words, ignoring case.  The logical
		// operators, AND, OR, XOR, NOT, AND_NSS and OR_NSS, are identifiers that
		// the parser resolves as operators
		inline constexpr Keyword keywords[] = {
		  { "ALIAS", LexTypes::Alias },
		  { "AS", LexTypes::As },
		  { "BREAK", LexTypes::Break },
		  { "CACHE", LexTypes::Cache },
		  { "CASE", LexTypes::Case },
		  { "CATCH", LexTypes::Catch },
		  { "CLASS", LexTypes::Class },
		  { "CONST", LexTypes::Const },
		  { "CONTINUE", LexTypes::Continue },
		  { "DECLARE", LexTypes::Declare },
		  { "DEFAULT", LexTypes::Default },
		  { "ELSE", LexTypes::Else },
		  { "ELSEIF", LexTypes::ElseIf },
		  { "ENDCLASS", LexTypes::EndClass },
		  { "ENDENUM", LexTypes::EndEnum },
		  { "ENDFUNCTION", LexTypes::EndFunction },
		  { "ENDIF", LexTypes::EndIf },
		  { "ENDMACRO", LexTypes::EndFunction },
		  { "ENDLOOP", LexTypes::EndLoop },
		  { "ENDOPERATOR", LexTypes::EndOperator },
		  { "ENDSCOPE", LexTypes::EndScope },
		  { "ENDSWITCH", LexTypes::EndSwitch },
		  { "ENDVARIANT", LexTypes::EndVariant },
		  { "ENDTRY", LexTypes::EndTry },
		  { "ENDNAMESPACE", LexTypes::EndNamespace },
		  { "NAMESPACE", LexTypes::Namespace },
		  { "ENUM", LexTypes::Enum },
		  { "FALSE", LexTypes::False },
		  { "FINALLY", LexTypes::Finally },
		  { "FOR", LexTypes::For },
		  { "FOREACH", LexTypes::ForEach },
		  { "FUNCTION", LexTypes::Function },
		  { "IF", LexTypes::If },
		  { "IN", LexTypes::In },
		  { "INF", LexTypes::Inf },
		  { "INTRINSIC", LexTypes::Intrinsic },
		  { "IS", LexTypes::Is },
		  { "LET", LexTypes::Let }, // Reserved; VAR declares variables
		  { "LIB", LexTypes::Lib },
		  { "LOOP", LexTypes::Loop },
		  // Share function tokens so declaration scans also handle nested macros.
		  { "MACRO", LexTypes::Function },
		  { "MUTABLE", LexTypes::Mutable },
		  { "NAN", LexTypes::NaN },
		  { "NEXT", LexTypes::Next },
		  { "OPERATOR", LexTypes::Operator },
		  { "PRECEDENCE", LexTypes::OperatorPrecedence },
		  { "PRIVATE", LexTypes::Private },
		  { "PUBLIC", LexTypes::Public },
		  { "READONLY", LexTypes::ReadOnly },
		  { "REPEAT", LexTypes::Repeat },
		  { "RETURN", LexTypes::Return },
		  { "STEP", LexTypes::Step },
		  { "SWITCH", LexTypes::Switch },
		  { "TAIL_RETURN", LexTypes::TailReturn },
		  { "THEN", LexTypes::Then },
		  { "THROW", LexTypes::Throw },
		  { "TO", LexTypes::To },
		  { "TRUE", LexTypes::True },
		  { "TRY", LexTypes::Try },
		  { "UNSAFE", LexTypes::Unsafe },
		  { "UNTIL", LexTypes::Until },
		  { "VAR", LexTypes::Var },
		  { "VARIANT", LexTypes::Variant },
		  { "WEND", LexTypes::WEnd },
		  { "WHILE", LexTypes::While },
		};

		constexpr LexTypes find_keyword( daw::string_view word ) noexcept {
			for( auto const &kw : keywords ) {
				if( match_ascii_nc( kw.name, word ) ) {
					return kw.type;
				}
			}
			return LexTypes::Identifier;
		}

		constexpr void skip_to_end_of_line( daw::string_view &source ) {
			// Leaves the \n so that it ends the line
			while( not source.empty( ) and source.front( ) != '\n' ) {
				source.remove_prefix( );
			}
		}

		constexpr bool is_rem( daw::string_view source ) {
			if( source.size( ) < 3 or
			    not match_ascii_nc( "REM", source.substr( 0, 3 ) ) ) {
				return false;
			}
			return source.size( ) == 3 or not is_identifier_char( source[3] );
		}

		constexpr bool is_block_comment_start( daw::string_view source ) noexcept {
			return source.size( ) >= 2 and source[0] == '/' and source[1] == '\'';
		}

		constexpr bool is_block_comment_end( daw::string_view source ) noexcept {
			return source.size( ) >= 2 and source[0] == '\'' and source[1] == '/';
		}

		/// Skips a FreeBASIC /' ... '/ block comment, which can be nested
		constexpr void skip_block_comment( daw::string_view &source ) {
			assert( is_block_comment_start( source ) );
			source.remove_prefix( 2 );
			std::size_t depth = 1;
			while( not source.empty( ) ) {
				if( is_block_comment_start( source ) ) {
					++depth;
					source.remove_prefix( 2 );
				} else if( is_block_comment_end( source ) ) {
					source.remove_prefix( 2 );
					--depth;
					if( depth == 0 ) {
						return;
					}
				} else {
					source.remove_prefix( );
				}
			}
			impl::do_error( "Unclosed block comment" );
		}

		constexpr bool is_comment_start( daw::string_view source ) {
			return ( not source.empty( ) and source.front( ) == '\'' ) or
			       is_rem( source );
		}

		/// After a line ends, skip whitespace, blank lines and comment lines so
		/// that there is one EndOfLine for each line break
		constexpr void skip_blank_lines( char const *&token_start,
		                                 daw::string_view &source ) {
			while( true ) {
				source.remove_prefix_while( []( char c ) {
					return c == ' ' or c == '\t' or c == '\r' or c == '\n';
				} );
				if( is_block_comment_start( source ) ) {
					auto const saved_start = token_start;
					token_start = source.data( );
					skip_block_comment( source );
					token_start = saved_start;
					continue;
				}
				if( not is_comment_start( source ) ) {
					return;
				}
				skip_to_end_of_line( source );
			}
		}

		/// A \ with only whitespace after it, before the end of the line, joins
		/// the line to the next
		constexpr bool try_line_continuation( daw::string_view &source ) {
			auto rest = source.substr( 1 );
			rest.remove_prefix_while( []( char c ) {
				return c == ' ' or c == '\t' or c == '\r';
			} );
			if( rest.empty( ) ) {
				source = rest;
				return true;
			}
			if( rest.front( ) == '\n' ) {
				rest.remove_prefix( );
				source = rest;
				return true;
			}
			return false;
		}

		constexpr daw::string_view skip_string( daw::string_view &source ) {
			assert( not source.empty( ) );
			std::size_t slash_count = 0;
			char const *const first = std::data( source.pop_front( 1 ) );
			while( not source.empty( ) ) {
				switch( source.front( ) ) {
				case '\\':
					++slash_count;
					break;
				case '"':
					if( slash_count % 2 == 0 ) {
						source.remove_prefix( );
						return { first, std::data( source ) };
					}
					slash_count = 0;
					break;
				default:
					slash_count = 0;
					break;
				}
				source.remove_prefix( );
			}
			impl::do_error( "Unclosed string literal" );
		}

		constexpr bool is_raw_string_start( daw::string_view source ) noexcept {
			return source.size( ) >= 2 and source[0] == 'R' and source[1] == '"';
		}

		/// As C++ has it, a tag is printable ASCII without spaces, brackets or
		/// backslashes
		constexpr bool is_raw_tag_char( char c ) noexcept {
			return c > ' ' and c < '\x7F' and not any_of<'(', ')', '\\'>( c );
		}

		/// R"tag(text)tag", which ends at the first )tag" and has no escapes.
		/// The token is all of it
		constexpr daw::string_view skip_raw_string( daw::string_view &source ) {
			assert( is_raw_string_start( source ) );
			char const *const first = source.data( );
			source.remove_prefix( 2 );
			auto const tag = source.pop_front_while( is_raw_tag_char );
			daw_fail_if( source.empty( ) or source.front( ) != '(',
			             "A raw string literal starts with R\"tag(, where the tag "
			             "has no spaces, ), "
			             "\\ or characters that are not ASCII" );
			daw_fail_if(
			  tag.size( ) > 16,
			  "The tag of a raw string literal has at most 16 characters" );
			source.remove_prefix( );
			while( not source.empty( ) ) {
				if( source.front( ) == ')' and source.size( ) >= tag.size( ) + 2 and
				    source.substr( 1, tag.size( ) ) == tag and
				    source[tag.size( ) + 1] == '"' ) {
					source.remove_prefix( tag.size( ) + 2 );
					return { first, std::data( source ) };
				}
				source.remove_prefix( );
			}
			impl::do_error( "Unclosed raw string literal" );
		}

		constexpr bool is_interpolation_start( daw::string_view source ) noexcept {
			return source.size( ) >= 2 and source[0] == '$' and source[1] == '"';
		}

		/// The parts of a $"..." token
		struct interpolation {
			/// Where the expression of a {...} is in the token
			struct hole {
				std::size_t first;
				std::size_t size;
			};
			/// The literal with each expression taken out, in its quotes
			std::string format{ };
			std::vector<hole> holes{ };
		};

		constexpr daw::string_view
		skip_interpolated_string( daw::string_view &source, interpolation *parts );

		/// The expression of a {...}, up to the : of its spec or its }
		constexpr void skip_hole_expression( daw::string_view &source ) {
			std::size_t depth = 0;
			while( true ) {
				daw_fail_if( source.empty( ) or source.front( ) == '\n',
				             "A { in $\"...\" must have its } on the same line.  A { "
				             "on its own is written {{" );
				char const c = source.front( );
				if( is_raw_string_start( source ) ) {
					(void)skip_raw_string( source );
				} else if( is_interpolation_start( source ) ) {
					(void)skip_interpolated_string( source, nullptr );
				} else if( c == '"' ) {
					(void)skip_string( source );
				} else if( is_identifier_start( c ) ) {
					daw_fail_if( is_rem( source ),
					             "A {...} in $\"...\" cannot have a comment" );
					(void)source.pop_front_while( is_identifier_char );
				} else {
					daw_fail_if( c == '\'' or is_block_comment_start( source ),
					             "A {...} in $\"...\" cannot have a comment" );
					if( depth == 0 and ( c == '}' or c == ':' ) ) {
						return;
					}
					if( any_of<'(', '[', '{'>( c ) ) {
						++depth;
					} else if( any_of<')', ']', '}'>( c ) ) {
						daw_fail_if(
						  depth == 0,
						  "A {...} in $\"...\" has a bracket that was not opened" );
						--depth;
					}
					source.remove_prefix( );
				}
			}
		}

		/// $"text {expression:spec} text".  The token is all of it, and its parts
		/// are added to parts when it is not null
		constexpr daw::string_view
		skip_interpolated_string( daw::string_view &source, interpolation *parts ) {
			assert( is_interpolation_start( source ) );
			char const *const first = source.data( );
			source.remove_prefix( 2 );
			auto format = std::string( "\"" );
			auto const take = [&]( std::size_t count ) {
				for( std::size_t n = 0; n < count and not source.empty( ); ++n ) {
					format += source.front( );
					source.remove_prefix( );
				}
			};
			while( not source.empty( ) ) {
				char const c = source.front( );
				if( c == '\\' ) {
					take( 2 );
					continue;
				}
				if( c == '"' ) {
					take( 1 );
					if( parts ) {
						parts->format = std::move( format );
					}
					return { first, std::data( source ) };
				}
				bool const is_doubled = source.size( ) >= 2 and source[1] == c;
				if( ( c == '{' or c == '}' ) and is_doubled ) {
					take( 2 );
					continue;
				}
				daw_fail_if( c == '}', "A } on its own in $\"...\" is written }}" );
				if( c != '{' ) {
					take( 1 );
					continue;
				}
				take( 1 );
				char const *const expression = source.data( );
				skip_hole_expression( source );
				auto text = daw::string_view( expression, std::data( source ) );
				auto const size = text.size( );
				text.remove_prefix_while( []( char ws ) {
					return ws == ' ' or ws == '\t' or ws == '\r';
				} );
				daw_fail_if( text.empty( ),
				             "A {...} in $\"...\" needs an expression.  A { on its own "
				             "is written {{" );
				if( parts ) {
					parts->holes.push_back(
					  { static_cast<std::size_t>( expression - first ), size } );
				}
				// The spec
				while( not source.empty( ) and source.front( ) != '}' ) {
					daw_fail_if( ( any_of<'\n', '{', '"'>( source.front( ) ) ),
					             "A spec in $\"...\" ends with }, and cannot have a {, "
					             "\" or new line in it" );
					take( source.front( ) == '\\' ? 2 : 1 );
				}
				daw_fail_if( source.empty( ), "A { in $\"...\" does not end with }" );
				take( 1 );
			}
			impl::do_error( "Unclosed string literal" );
		}

		/// Appends the digits matching is_valid, skipping _ digit separators
		template<typename Predicate>
		constexpr void append_digits( daw::string_view &source, std::string &out,
		                              Predicate is_valid ) {
			while( not source.empty( ) and
			       ( is_valid( source.front( ) ) or source.front( ) == '_' ) ) {
				if( source.front( ) != '_' ) {
					out.push_back( source.front( ) );
				}
				source.remove_prefix( );
			}
		}

		/// &H1F and &B1010
		constexpr bool is_prefixed_number( daw::string_view source ) {
			if( source.size( ) < 3 or source[0] != '&' ) {
				return false;
			}
			switch( to_upper( source[1] ) ) {
			case 'H':
				return is_hex_digit( source[2] );
			case 'B':
				return is_binary_digit( source[2] );
			default:
				return false;
			}
		}

		/// Whether word is a letter and then a width, such as i7 or FP16, so it
		/// was meant to be a suffix
		constexpr bool is_suffix_shaped( daw::string_view word ) {
			if( word.empty( ) ) {
				return false;
			}
			char const first = to_upper( word.front( ) );
			if( first == 'F' ) {
				word.remove_prefix( );
				if( word.empty( ) or to_upper( word.front( ) ) != 'P' ) {
					return false;
				}
			} else if( first != 'I' and first != 'U' ) {
				return false;
			}
			word.remove_prefix( );
			if( word.empty( ) ) {
				return false;
			}
			for( char const c : word ) {
				if( not is_digit( c ) ) {
					return false;
				}
			}
			return true;
		}

		/// The suffix after a number, if it has one, e.g. u, i32 or fp64.  Other
		/// text that follows a number is left for the next token
		constexpr NumericSuffix lex_numeric_suffix( daw::string_view &source,
		                                            std::string &out ) {
			std::size_t length = 0;
			while( length < source.size( ) and
			       is_identifier_char( source[length] ) ) {
				++length;
			}
			auto const word = source.substr( 0, length );
			for( auto const &s : numeric_suffixes ) {
				if( word.size( ) != s.text.size( ) ) {
					continue;
				}
				bool matches = true;
				for( std::size_t n = 0; n < word.size( ); ++n ) {
					matches = matches and to_upper( word[n] ) == to_upper( s.text[n] );
				}
				if( matches ) {
					out.append( s.text.data( ), s.text.size( ) );
					source.remove_prefix( length );
					return s.suffix;
				}
			}
			daw_fail_if( is_suffix_shaped( word ),
			             "Unknown suffix on a number.  The suffixes are u, i8, i16, "
			             "i32, i64, i128, "
			             "u8, u16, u32, u64, u128, fp32 and fp64" );
			return NumericSuffix::None;
		}

		[[nodiscard]] constexpr bool is_float_suffix( NumericSuffix suffix ) {
			return suffix == NumericSuffix::F32 or suffix == NumericSuffix::F64;
		}

		/// The token keeps the prefix, in upper case, without digit separators
		constexpr LexValue lex_prefixed_number( daw::string_view &source ) {
			auto result = std::string{ '&', to_upper( source[1] ) };
			bool const is_hex = result[1] == 'H';
			source.remove_prefix( 2 );
			if( is_hex ) {
				append_digits( source, result, is_hex_digit );
			} else {
				append_digits( source, result, is_binary_digit );
			}
			// The f of fp32 is a hexadecimal digit, which leaves p32
			bool const ends_in_fp =
			  is_hex and to_upper( result.back( ) ) == 'F' and source.size( ) >= 2 and
			  to_upper( source[0] ) == 'P' and is_digit( source[1] );
			daw_fail_if( is_float_suffix( lex_numeric_suffix( source, result ) ) or
			               ends_in_fp,
			             "A &H or &B number cannot have the suffix fp32 or fp64" );
			return LexValue( LexTypes::Integer, std::move( result ) );
		}

		/// Decimal integers and floating point numbers, without digit separators
		constexpr LexValue lex_number( daw::string_view &source ) {
			auto result = std::string{ };
			bool is_float = false;
			append_digits( source, result, is_digit );
			if( source.size( ) >= 2 and source[0] == '.' and is_digit( source[1] ) ) {
				is_float = true;
				result.push_back( '.' );
				source.remove_prefix( );
				append_digits( source, result, is_digit );
			}
			if( not source.empty( ) and to_upper( source[0] ) == 'E' ) {
				auto exponent = source.substr( 1 );
				if( not exponent.empty( ) and
				    ( exponent[0] == '+' or exponent[0] == '-' ) ) {
					exponent.remove_prefix( );
				}
				if( not exponent.empty( ) and is_digit( exponent[0] ) ) {
					is_float = true;
					result.push_back( 'e' );
					source.remove_prefix( );
					if( source[0] == '+' or source[0] == '-' ) {
						result.push_back( source[0] );
						source.remove_prefix( );
					}
					append_digits( source, result, is_digit );
				}
			}
			auto const suffix = lex_numeric_suffix( source, result );
			daw_fail_if( is_float and suffix != NumericSuffix::None and
			               not is_float_suffix( suffix ),
			             "A number with a . or an exponent can only have the suffix "
			             "fp32 or fp64" );
			is_float = is_float or is_float_suffix( suffix );
			return LexValue( is_float ? LexTypes::Number : LexTypes::Integer,
			                 std::move( result ) );
		}
	} // namespace

	[[nodiscard]] DAW_IMPL_CX LexValue get_next_token( char const *&token_start,
	                                                   daw::string_view &source,
	                                                   LexTypes previous ) {
		while( not source.empty( ) ) {
			// Each pass that does not continue gives a token that starts here
			token_start = source.data( );
			char const c = source.front( );
			switch( c ) {
			case '\'':
				skip_to_end_of_line( source );
				continue;
			case '/':
				if( is_block_comment_start( source ) ) {
					skip_block_comment( source );
					continue;
				}
				break;
			case '\n': {
				auto nl = source.pop_front( 1 );
				skip_blank_lines( token_start, source );
				return LexValue{ LexTypes::EndOfLine, nl };
			}
			case '\\':
				daw_fail_if(
				  not try_line_continuation( source ),
				  "A line continuation \\ must be the last thing on a line" );
				continue;
			case '(':
				return LexValue( LexTypes::LeftBracket, source.pop_front( 1 ) );
			case ')':
				return LexValue( LexTypes::RightBracket, source.pop_front( 1 ) );
			case '[':
				return LexValue( LexTypes::LeftSquareBracket, source.pop_front( 1 ) );
			case ']':
				return LexValue( LexTypes::RightSquareBracket, source.pop_front( 1 ) );
			case '{':
				return LexValue( LexTypes::LeftCurlyBracket, source.pop_front( 1 ) );
			case '}':
				return LexValue( LexTypes::RightCurlyBracket, source.pop_front( 1 ) );
			case '=':
				return LexValue( LexTypes::Equal, source.pop_front( 1 ) );
			case ',':
				return LexValue( LexTypes::Comma, source.pop_front( 1 ) );
			case '.':
				return LexValue( LexTypes::Dot, source.pop_front( 1 ) );
			case '@':
				return LexValue( LexTypes::At, source.pop_front( 1 ) );
			case '"':
				return LexValue( LexTypes::String, skip_string( source ) );
			case '$':
				if( is_interpolation_start( source ) ) {
					return LexValue( LexTypes::InterpolatedString,
					                 skip_interpolated_string( source, nullptr ) );
				}
				break;
			case '~': {
				// A destructor name, e.g. ~Point
				char const *const first = std::data( source.pop_front( 1 ) );
				source.remove_prefix_while( is_identifier_char );
				return LexValue( LexTypes::Identifier,
				                 daw::string_view( first, std::data( source ) ) );
			}
			case '&':
				if( is_prefixed_number( source ) ) {
					return lex_prefixed_number( source );
				}
				break;
			default:
				break;
			}
			if( is_digit( c ) ) {
				return lex_number( source );
			}
			if( is_identifier_start( c ) ) {
				if( is_rem( source ) ) {
					skip_to_end_of_line( source );
					continue;
				}
				if( is_raw_string_start( source ) ) {
					return LexValue( LexTypes::String, skip_raw_string( source ) );
				}
				auto const word = source.pop_front_while( is_identifier_char );
				if( previous == LexTypes::Dot ) {
					// Member names, such as a.rank(), are never keywords
					return LexValue( LexTypes::Identifier, word );
				}
				return LexValue( find_keyword( word ), word );
			}
			daw_fail_if( is_char_control( c ), "Unexpected control character" );
			if( c == ' ' or c == '\t' or c == '\r' ) {
				source.remove_prefix_while( []( char ws ) {
					return ws == ' ' or ws == '\t' or ws == '\r';
				} );
				continue;
			}
			daw_fail_if( not is_operator_char( c ), "Unexpected character" );
			// An operator ends before a &H or &B number (so -&H80 is - and &H80),
			// before a $"..." (so +$"x" is + and a string) and before a /' block
			// comment (so +/'...'/ is + and a comment)
			auto length = std::size_t{ 1 };
			while( length < source.size( ) and is_operator_char( source[length] ) and
			       not is_prefixed_number( source.substr( length ) ) and
			       not is_interpolation_start( source.substr( length ) ) and
			       not is_block_comment_start( source.substr( length ) ) ) {
				++length;
			}
			return LexValue( LexTypes::Identifier, source.pop_front( length ) );
		}
		token_start = source.data( );
		return LexValue{ LexTypes::EndOfFile, source };
	}

	namespace {
		/// Sets where token, found at offset in the text of outer, is in the file
		void place_within( LexValue &token, LexValue const &outer,
		                   std::size_t offset ) {
			token.line = outer.line;
			token.column = outer.column + static_cast<std::uint32_t>( offset );
			for( std::size_t n = 0; n < offset; ++n ) {
				if( outer.part[n] == '\n' ) {
					++token.line;
					token.column = static_cast<std::uint32_t>( offset - n );
				}
			}
		}

		/// Adds token to result.  A $"..." is followed by its format and the
		/// tokens of its expressions, so that they are seen as any other code is
		void append_token( daw::vector<LexValue> &result, LexValue const &token ) {
			result.push_back( token );
			if( token.type != LexTypes::InterpolatedString ) {
				return;
			}
			auto parts = interpolation( );
			auto text = daw::string_view( token.part );
			(void)skip_interpolated_string( text, &parts );
			auto const add_marker =
			  [&]( LexTypes type, std::string part, std::size_t offset ) {
				  auto marker = LexValue( type, std::move( part ) );
				  place_within( marker, token, offset );
				  result.push_back( std::move( marker ) );
			  };
			add_marker( LexTypes::String, std::move( parts.format ), 0 );
			for( auto const &hole : parts.holes ) {
				add_marker( LexTypes::InterpolationHole, std::string( ), hole.first );
				auto start = LexValue( );
				place_within( start, token, hole.first );
				// A position in the expression, as one in the file
				auto const to_file = [&]( auto &line, auto &column ) {
					if( line == 1 ) {
						column += start.column - 1;
					}
					line += start.line - 1;
				};
				try {
					auto const expression =
					  daw::string_view( token.part ).substr( hole.first, hole.size );
					for( auto first = lex_iter( expression ); first != lex_iter( );
					     ++first ) {
						auto part = *first;
						if( part.type == LexTypes::StartOfFile or
						    part.type == LexTypes::EndOfFile ) {
							continue;
						}
						to_file( part.line, part.column );
						append_token( result, part );
					}
				} catch( impl::compile_error &error ) {
					to_file( error.where.line, error.where.column );
					throw;
				}
			}
			add_marker(
			  LexTypes::InterpolationEnd, std::string( ), token.part.size( ) - 1 );
		}
	} // namespace

	DAW_IMPL_CX
	daw::vector<LexValue> lexer( daw::string_view source ) {
		auto result = daw::vector<LexValue>( );
		for( auto first = lex_iter( source ); first != lex_iter( ); ++first ) {
			append_token( result, *first );
		}
		return result;
	}
} // namespace daw::basically::lexer
