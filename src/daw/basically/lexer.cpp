// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/lexer.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer/lexer_types.h"

#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>
#include <daw/vector.h>

#include <ctre.hpp>

namespace daw::basically::lexer {
	namespace {
		inline constexpr auto match_ws = any_of<' ', '\t'>;
		inline constexpr auto match_not_ws = not_fn( match_ws );

		constexpr void skip_ws( daw::string_view &source ) {
			source.remove_prefix_while( match_ws );
		}

		constexpr daw::string_view get_line( daw::string_view &source ) {
			source.trim_prefix( ); // skip all leading whitespace blank lines
			auto cur_line = source.pop_front_until( '\n' ).trim_suffix( );
			// If the line ends in a \ character we are continuing the line to the
			// next
			while( cur_line.ends_with( '\\' ) ) {
				auto tmp = source.pop_front_until( '\n' ).trim_suffix( );
				cur_line.resize( daw::data_end( tmp ) - std::data( cur_line ) );
			}
			return cur_line;
		}

		constexpr char to_upper( char c ) {
			if( c >= 'a' and c <= 'z' ) {
				return c + ( 'a' - 'A' );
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

#define DAW_BASICALLY_MAKE_MATCH( keyword )                           \
	constexpr bool match_##keyword( daw::string_view sv ) {             \
		constexpr daw::string_view kw = "" #keyword;                      \
		if( sv.size( ) < kw.size( ) + 1 ) {                               \
			return false;                                                   \
		}                                                                 \
		bool const m0 = match_ascii_nc( kw, sv.substr( 0, kw.size( ) ) ); \
		bool const m1 = sv[kw.size( )] == ' ' or sv[kw.size( )] == '\t';  \
		return m0 and m1;                                                 \
	}

#define DAW_BASICALLY_MAKE_MATCH_END( keyword )           \
	constexpr bool match_##keyword( daw::string_view sv ) { \
		return match_ascii_nc( "" #keyword, sv );             \
	}

		DAW_BASICALLY_MAKE_MATCH( ALIAS );
		DAW_BASICALLY_MAKE_MATCH( AS );
		DAW_BASICALLY_MAKE_MATCH( CATCH );
		DAW_BASICALLY_MAKE_MATCH( CLASS );
		DAW_BASICALLY_MAKE_MATCH( FOR );
		DAW_BASICALLY_MAKE_MATCH( FOREACH );
		DAW_BASICALLY_MAKE_MATCH( FUNCTION );
		DAW_BASICALLY_MAKE_MATCH( IF );
		DAW_BASICALLY_MAKE_MATCH( LET );
		DAW_BASICALLY_MAKE_MATCH( OPERATOR );
		DAW_BASICALLY_MAKE_MATCH( UNTIL );
		DAW_BASICALLY_MAKE_MATCH( WHILE );
		DAW_BASICALLY_MAKE_MATCH( REM );
		DAW_BASICALLY_MAKE_MATCH( RETURN );
		DAW_BASICALLY_MAKE_MATCH_END( DO );
		DAW_BASICALLY_MAKE_MATCH_END( ENDCLASS );
		DAW_BASICALLY_MAKE_MATCH_END( ENDFUNCTION );
		DAW_BASICALLY_MAKE_MATCH_END( ENDIF );
		DAW_BASICALLY_MAKE_MATCH_END( ENDOPERATOR );
		DAW_BASICALLY_MAKE_MATCH_END( FINALLY );
		DAW_BASICALLY_MAKE_MATCH_END( LOOP );
		DAW_BASICALLY_MAKE_MATCH_END( NEXT );
		DAW_BASICALLY_MAKE_MATCH_END( THEN );
		DAW_BASICALLY_MAKE_MATCH_END( TRY );

#undef DAW_BASICALLY_MAKE_MATCH
#undef DAW_BASICALLY_MAKE_MATCH_END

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
						return daw::string_view( first, std::data( source ) );
					}
					slash_count = 0;
					break;
				default:
					slash_count = 0;
					break;
				}
				source.remove_prefix( );
			}
			// Unclosed string
			std::terminate( );
		}

		constexpr daw::string_view skip_number( daw::string_view &source ) {
			assert( not source.empty( ) );
			char const *first = std::data( source.pop_front( 1 ) );
			source.remove_prefix_while( any_of<'0', '1', '2', '3', '4', '5', '6', '7',
			                                   '8', '9', 'e', '+', '-', '.', '_'> );
			return daw::string_view( first, std::data( source ) );
		}

		constexpr bool has_more( daw::vector<LexValue> const &lex_parts ) {
			assert( not lex_parts.empty( ) );
			return lex_parts[0].type == LexTypes::EndOfFile;
		}

		daw::vector<LexValue>
		lex_line( daw::string_view &source,
		          daw::vector<LexValue> result = daw::vector<LexValue>{ } ) {
			auto cur_line = get_line( source );
			while( not source.empty( ) and cur_line.empty( ) ) {
				cur_line = get_line( source );
			}

			auto const default_case = [&] {
				result.emplace_back( LexTypes::CharRange,
				                     cur_line.pop_front_until(
				                       any_of<' ', '\n', '\t', '(', ')', '[', ']', '\\',
				                              '"', '{', '}', '.', '=', '\'', '#'>,
				                       nodiscard ) );
			};
			while( not cur_line.empty( ) ) {
				switch( to_upper( cur_line[0] ) ) {
				case '(':
					result.emplace_back( LexTypes::LeftBracket, cur_line.pop_front( 1 ) );
					break;
				case ')':
					result.emplace_back( LexTypes::RightBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '[':
					result.emplace_back( LexTypes::LeftSquareBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case ']':
					result.emplace_back( LexTypes::RightSquareBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '{':
					result.emplace_back( LexTypes::LeftCurlyBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '}':
					result.emplace_back( LexTypes::RightCurlyBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '=':
					result.emplace_back( LexTypes::Equal, cur_line.pop_front( 1 ) );
					break;
				case ',':
					result.emplace_back( LexTypes::Comma, cur_line.pop_front( 1 ) );
					break;
				case '"':
					result.emplace_back( LexTypes::String, skip_string( cur_line ) );
					break;
				case '.':
					result.emplace_back( LexTypes::Dot, cur_line.pop_front( 1 ) );
					break;
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
				case '+':
				case '-':
					result.emplace_back( LexTypes::Number, skip_number( cur_line ) );
					break;
				case 'A':
					if( match_ALIAS( cur_line ) ) {
						result.emplace_back( LexTypes::Alias, cur_line.pop_front( 5 ) );
					} else if( match_AS( cur_line ) ) {
						result.emplace_back( LexTypes::As, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'C':
					if( match_CATCH( cur_line ) ) {
						result.emplace_back( LexTypes::Catch, cur_line.pop_front( 5 ) );
					} else if( match_CLASS( cur_line ) ) {
						result.emplace_back( LexTypes::Class, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				case 'D':
					if( match_DO( cur_line ) ) {
						result.emplace_back( LexTypes::Do, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'E':
					if( match_ENDFUNCTION( cur_line ) ) {
						result.emplace_back( LexTypes::EndFunction,
						                     cur_line.pop_front( 11 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDCLASS( cur_line ) ) {
						result.emplace_back( LexTypes::EndClass, cur_line.pop_front( 7 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDIF( cur_line ) ) {
						result.emplace_back( LexTypes::EndIf, cur_line.pop_front( 5 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDOPERATOR( cur_line ) ) {
						result.emplace_back( LexTypes::EndOperator,
						                     cur_line.pop_front( 11 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else {
						default_case( );
					}
					break;
				case 'F':
					if( match_FOR( cur_line ) ) {
						result.emplace_back( LexTypes::For, cur_line.pop_front( 3 ) );
					} else if( match_FOREACH( cur_line ) ) {
						result.emplace_back( LexTypes::ForEach, cur_line.pop_front( 7 ) );
					} else if( match_FINALLY( cur_line ) ) {
						result.emplace_back( LexTypes::Finally, cur_line.pop_front( 7 ) );
					} else if( match_FUNCTION( cur_line ) ) {
						result.emplace_back( LexTypes::Function, cur_line.pop_front( 8 ) );
					} else {
						default_case( );
					}
					break;
				case 'I':
					if( match_IF( cur_line ) ) {
						result.emplace_back( LexTypes::If, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'L':
					if( match_LET( cur_line ) ) {
						result.emplace_back( LexTypes::Let, cur_line.pop_front( 3 ) );
					} else if( match_LOOP( cur_line ) ) {
						result.emplace_back( LexTypes::Loop, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'N':
					if( match_NEXT( cur_line ) ) {
						result.emplace_back( LexTypes::Next, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'O':
					if( match_OPERATOR( cur_line ) ) {
						result.emplace_back( LexTypes::Operator, cur_line.pop_front( 8 ) );
					} else {
						default_case( );
					}
					break;
				case '#':
				case '\'':
					return result;
				case 'R':
					if( match_REM( cur_line ) ) {
						return result;
					} else if( match_RETURN( cur_line ) ) {
						result.emplace_back( LexTypes::Return, cur_line.pop_front( 6 ) );
					} else {
						default_case( );
					}
					break;
				case 'T':
					if( match_TRY( cur_line ) ) {
						result.emplace_back( LexTypes::Try, cur_line.pop_front( 3 ) );
					} else if( match_THEN( cur_line ) ) {
						result.emplace_back( LexTypes::Then, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'U':
					if( match_UNTIL( cur_line ) ) {
						result.emplace_back( LexTypes::Until, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				case 'W':
					if( match_WHILE( cur_line ) ) {
						result.emplace_back( LexTypes::While, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				case '/':
				case ':':
				case ';':
				case '\\':
				case '`':
					// Unusable
					std::terminate( );
				default:
					default_case( );
					break;
				}
				cur_line.remove_prefix_while( match_ws );
			}
			result.emplace_back( LexTypes::EndOfLine, daw::string_view{ } );
			return result;
		}

	} // namespace

	daw::vector<LexValue> lexer( daw::string_view source ) {
		auto result = daw::vector<LexValue>( );
		while( not source.empty( ) ) {
			result = lex_line( source, daw::move( result ) );
		}
		result.emplace_back( LexTypes::EndOfFile, daw::string_view{ } );
		return result;
	}
} // namespace daw::basically::lexer