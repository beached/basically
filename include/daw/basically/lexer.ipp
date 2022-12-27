// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/errors.h"
#include "daw/basically/lexer.h"
#include "daw/basically/lexer/lexer_types.h"

#include <daw/daw_attributes.h>
#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>
#include <daw/vector.h>

#include <iterator>

namespace daw::basically::lexer {
	namespace {
		constexpr bool is_char_control( char c ) {
			if( c < ' ' ) {
				if( c == '\t' or c == '\n' or c == '\r' ) {
					return false;
				}
				return true;
			}
			return static_cast<unsigned char>( c ) == 127U;
		}

		constexpr bool is_char_symbol( char c ) {
			if( c > ' ' and c < '0' ) {
				return true;
			}
			if( c > '9' and c < 'A' ) {
				return true;
			}
			if( c > 'Z' and c < 'a' ) {
				return true;
			}
			if( c > 'z' and static_cast<unsigned char>( c ) < 127U ) {
				return true;
			}
			return false;
		}

		inline constexpr auto match_ws = any_of<' ', '\t'>;

		inline constexpr auto match_not_ws = not_fn( match_ws );

		constexpr void skip_ws( daw::string_view &source ) {
			source.remove_prefix_while( match_ws );
		}

		constexpr daw::string_view get_line( daw::string_view &source ) {
			if( source.empty( ) ) {
				return daw::string_view{ };
			}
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

		template<std::size_t N>
		struct static_string {
			char const value[N];

			template<std::size_t... Is>
			DAW_ATTRIB_INLINE consteval static_string( char const *s,
			                                           std::index_sequence<Is...> )
			  : value{ s[Is]... } {}

			DAW_ATTRIB_INLINE consteval static_string( char const ( &s )[N] )
			  : static_string( s, std::make_index_sequence<N>{ } ) {}

			DAW_ATTRIB_INLINE consteval static std::size_t size( ) noexcept {
				return N - 1;
			}

			DAW_ATTRIB_INLINE constexpr char const *data( ) const noexcept {
				return value;
			}

			DAW_ATTRIB_INLINE constexpr operator daw::string_view( ) const {
				return daw::string_view( data( ), size( ) );
			}
		};
		template<std::size_t N>
		static_string( char const ( & )[N] ) -> static_string<N>;

		enum class IsTerm : bool { No, Yes };

		template<static_string needle, IsTerm wss = IsTerm::No>
		constexpr bool peek( daw::string_view haystack ) noexcept {
			bool const m0 =
			  match_ascii_nc( needle, haystack.substr( 0, needle.size( ) ) );
			if constexpr( wss == IsTerm::Yes ) {
				// Terminating statements don't always have ws succeeding them and may
				// be the end of input
				if( m0 and haystack.size( ) == needle.size( ) ) {
					return true;
				}
			}
			if( haystack.size( ) < needle.size( ) + 1 ) {
				return false;
			}
			bool const m1 = match_ws( haystack[needle.size( )] );
			return m0 and m1;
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

		constexpr LexValue get_next_token( daw::string_view &cur_line ) {
			constexpr auto end_of_line_val =
			  LexValue{ LexTypes::EndOfLine, daw::string_view{} };
			if( cur_line.empty( ) ) {
				return end_of_line_val;
			}
			auto const default_case = [&] {
				constexpr auto is_stop_char = []( char c ) {
					daw_fail_if( is_char_control( c ) );
					if( is_char_symbol( c ) ) {
						return true;
					}
					return any_of<' ', '\t', '\n'>( c );
				};
				return LexValue{ LexTypes::CharRange,
				                 cur_line.pop_front_until( is_stop_char, nodiscard ) };
			};
			daw_fail_if( is_char_control( cur_line.front( ) ) );
			if( cur_line.empty( ) ) {
				return end_of_line_val;
			}
			switch( to_upper( cur_line[0] ) ) {
			case '#':
			case '\'':
				cur_line = daw::string_view{ };
				return end_of_line_val;
			case '(':
				return LexValue( LexTypes::LeftBracket, cur_line.pop_front( 1 ) );
			case ')':
				return LexValue( LexTypes::RightBracket, cur_line.pop_front( 1 ) );
			case '[':
				return LexValue( LexTypes::LeftSquareBracket, cur_line.pop_front( 1 ) );
			case ']':
				return LexValue( LexTypes::RightSquareBracket,
				                 cur_line.pop_front( 1 ) );
			case '{':
				return LexValue( LexTypes::LeftCurlyBracket, cur_line.pop_front( 1 ) );
			case '}':
				return LexValue( LexTypes::RightCurlyBracket, cur_line.pop_front( 1 ) );
			case '=':
				return LexValue( LexTypes::Equal, cur_line.pop_front( 1 ) );
			case ',':
				return LexValue( LexTypes::Comma, cur_line.pop_front( 1 ) );
			case '"':
				return LexValue( LexTypes::String, skip_string( cur_line ) );
			case '.':
				return LexValue( LexTypes::Dot, cur_line.pop_front( 1 ) );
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
				return LexValue( LexTypes::Number, skip_number( cur_line ) );
			case 'A':
				if( peek<"ALIAS">( cur_line ) ) {
					return LexValue( LexTypes::Alias, cur_line.pop_front( 5 ) );
				} else if( peek<"AS">( cur_line ) ) {
					return LexValue( LexTypes::As, cur_line.pop_front( 2 ) );
				}
				return default_case( );
			case 'C':
				if( peek<"CATCH">( cur_line ) ) {
					return LexValue( LexTypes::Catch, cur_line.pop_front( 5 ) );
				} else if( peek<"CLASS">( cur_line ) ) {
					return LexValue( LexTypes::Class, cur_line.pop_front( 5 ) );
				}
				return default_case( );
			case 'D':
				if( peek<"DO", IsTerm::Yes>( cur_line ) ) {
					return LexValue( LexTypes::Do, cur_line.pop_front( 2 ) );
				}
				return default_case( );
			case 'E':
				if( peek<"ENDFUNCTION", IsTerm::Yes>( cur_line ) ) {
					auto result =
					  LexValue( LexTypes::EndFunction, cur_line.pop_front( 11 ) );
					cur_line.trim_prefix( );
					daw_fail_if( not cur_line.empty( ) );
					return result;
				} else if( peek<"ENDCLASS", IsTerm::Yes>( cur_line ) ) {
					auto result = LexValue( LexTypes::EndClass, cur_line.pop_front( 7 ) );
					cur_line.trim_prefix( );
					daw_fail_if( not cur_line.empty( ) );
					return result;
				} else if( peek<"ENDIF", IsTerm::Yes>( cur_line ) ) {
					auto result = LexValue( LexTypes::EndIf, cur_line.pop_front( 5 ) );
					cur_line.trim_prefix( );
					daw_fail_if( not cur_line.empty( ) );
					return result;
				} else if( peek<"ENDOPERATOR", IsTerm::Yes>( cur_line ) ) {
					auto result =
					  LexValue( LexTypes::EndOperator, cur_line.pop_front( 11 ) );
					cur_line.trim_prefix( );
					daw_fail_if( not cur_line.empty( ) );
					return result;
				} else if( peek<"ENDTRY", IsTerm::Yes>( cur_line ) ) {
					auto result = LexValue( LexTypes::EndTry, cur_line.pop_front( 6 ) );
					cur_line.trim_prefix( );
					return result;
				}
				return default_case( );
			case 'F':
				if( peek<"FOR">( cur_line ) ) {
					return LexValue( LexTypes::For, cur_line.pop_front( 3 ) );
				} else if( peek<"FOREACH">( cur_line ) ) {
					return LexValue( LexTypes::ForEach, cur_line.pop_front( 7 ) );
				} else if( peek<"FINALLY", IsTerm::Yes>( cur_line ) ) {
					return LexValue( LexTypes::Finally, cur_line.pop_front( 7 ) );
				} else if( peek<"FUNCTION">( cur_line ) ) {
					return LexValue( LexTypes::Function, cur_line.pop_front( 8 ) );
				}
				return default_case( );
			case 'I':
				if( peek<"IF">( cur_line ) ) {
					return LexValue( LexTypes::If, cur_line.pop_front( 2 ) );
				}
				return default_case( );
			case 'L':
				if( peek<"LET">( cur_line ) ) {
					return LexValue( LexTypes::Let, cur_line.pop_front( 3 ) );
				}
				return default_case( );
			case 'N':
				if( peek<"NEXT", IsTerm::Yes>( cur_line ) ) {
					return LexValue( LexTypes::Next, cur_line.pop_front( 4 ) );
				}
				return default_case( );
			case 'O':
				if( peek<"OPERATOR">( cur_line ) ) {
					return LexValue( LexTypes::Operator, cur_line.pop_front( 8 ) );
				}
				return default_case( );
			case 'R':
				if( peek<"REM">( cur_line ) ) {
					cur_line = daw::string_view{ };
					return end_of_line_val;
				} else if( peek<"RETURN">( cur_line ) ) {
					return LexValue( LexTypes::Return, cur_line.pop_front( 6 ) );
				}
				return default_case( );
			case 'T':
				if( peek<"TRY", IsTerm::Yes>( cur_line ) ) {
					return LexValue( LexTypes::Try, cur_line.pop_front( 3 ) );
				} else if( peek<"THEN", IsTerm::Yes>( cur_line ) ) {
					return LexValue( LexTypes::Then, cur_line.pop_front( 4 ) );
				}
				return default_case( );
			case 'W':
				if( peek<"WHILE">( cur_line ) ) {
					return LexValue( LexTypes::While, cur_line.pop_front( 5 ) );
				}
				return default_case( );
			default:
				daw_fail_if( is_char_control( cur_line.front( ) ) );
				return default_case( );
			}
			return end_of_line_val;
		}

		struct lex_iter {
			using value_type = LexValue;
			using reference = value_type &;
			using const_reference = value_type const &;
			using pointer = value_type *;
			using const_pointer = value_type const *;
			using difference_type = std::ptrdiff_t;
			using iterator_category = std::input_iterator_tag;

		private:
			daw::string_view m_source = { };
			daw::string_view m_current_line{ };
			value_type m_current_value{ LexTypes::Unknown, daw::string_view{} };

		public:
			lex_iter( ) = default;

			constexpr lex_iter( daw::string_view source )
			  : m_source( source ) {
				operator++( );
			}

			constexpr const_reference operator*( ) const {
				return m_current_value;
			}

			constexpr pointer operator->( ) {
				return &m_current_value;
			}

			constexpr const_pointer operator->( ) const {
				return &m_current_value;
			}

			constexpr lex_iter &operator++( ) {
				m_current_line.trim_prefix( );
				if( m_source.empty( ) and
				    m_current_value.type == LexTypes::EndOfFile ) {
					m_current_value.type = LexTypes::Unknown;
					m_source = daw::string_view{ };
					m_current_line = daw::string_view{ };
					return *this;
				}
				while( not m_source.empty() ) {
					if( m_current_line.empty( ) ) {
						m_current_value.type = LexTypes::Unknown;
						m_current_line = get_line( m_source );
						while( not m_source.empty( ) and m_current_line.empty( ) ) {
							m_current_line = get_line( m_source );
						}
						if( m_current_line.empty( ) ) {
							m_current_value.type = LexTypes::EndOfFile;
							m_current_value.part = daw::string_view{ };
							return *this;
						}
					}
					LexValue tmp = get_next_token( m_current_line );
					if( m_current_value.type == LexTypes::Unknown and tmp.type == LexTypes::EndOfLine ) {
						continue;
					}
					m_current_value = tmp;
					return *this;
				}
				m_current_value.type = LexTypes::EndOfFile;
				m_current_value.part = daw::string_view {};
				m_source = daw::string_view {};
				m_current_line = daw::string_view {};
				return *this;
			}

			constexpr lex_iter operator++( int ) {
				auto result = *this;
				operator++( );
				return result;
			}

			constexpr bool operator==( lex_iter const &rhs ) const {
				return m_current_line.data( ) == rhs.m_current_line.data( ) and
				       m_current_value == rhs.m_current_value;
			}

			constexpr bool operator!=( lex_iter const &rhs ) const {
				return m_current_line.data( ) != rhs.m_current_line.data( ) or
				       m_current_value != rhs.m_current_value;
			}
		};
		static_assert( std::input_iterator<lex_iter> );

		constexpr void lex_line( daw::string_view &source, auto &result ) {
			auto cur_line = get_line( source );
			while( not source.empty( ) and cur_line.empty( ) ) {
				cur_line = get_line( source );
			}

			auto const default_case = [&] {
				constexpr auto is_stop_char = []( char c ) {
					daw_fail_if( is_char_control( c ) );
					if( is_char_symbol( c ) ) {
						return true;
					}
					return any_of<' ', '\t', '\n'>( c );
				};
				result.emplace_back( LexTypes::CharRange, cur_line.pop_front_until(
				                                            is_stop_char, nodiscard ) );
			};
			while( not cur_line.empty( ) ) {
				daw_fail_if( is_char_control( cur_line.front( ) ) );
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
					if( peek<"ALIAS">( cur_line ) ) {
						result.emplace_back( LexTypes::Alias, cur_line.pop_front( 5 ) );
					} else if( peek<"AS">( cur_line ) ) {
						result.emplace_back( LexTypes::As, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'C':
					if( peek<"CATCH">( cur_line ) ) {
						result.emplace_back( LexTypes::Catch, cur_line.pop_front( 5 ) );
					} else if( peek<"CLASS">( cur_line ) ) {
						result.emplace_back( LexTypes::Class, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				case 'D':
					if( peek<"DO", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::Do, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'E':
					if( peek<"ENDFUNCTION", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::EndFunction,
						                     cur_line.pop_front( 11 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( peek<"ENDCLASS", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::EndClass, cur_line.pop_front( 7 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( peek<"ENDIF", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::EndIf, cur_line.pop_front( 5 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( peek<"ENDOPERATOR", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::EndOperator,
						                     cur_line.pop_front( 11 ) );
						cur_line.trim_prefix( );
						daw_fail_if( not cur_line.empty( ) );
					} else if( peek<"ENDTRY", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::EndTry, cur_line.pop_front( 6 ) );
						cur_line.trim_prefix( );
					} else {
						default_case( );
					}
					break;
				case 'F':
					if( peek<"FOR">( cur_line ) ) {
						result.emplace_back( LexTypes::For, cur_line.pop_front( 3 ) );
					} else if( peek<"FOREACH">( cur_line ) ) {
						result.emplace_back( LexTypes::ForEach, cur_line.pop_front( 7 ) );
					} else if( peek<"FINALLY", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::Finally, cur_line.pop_front( 7 ) );
					} else if( peek<"FUNCTION">( cur_line ) ) {
						result.emplace_back( LexTypes::Function, cur_line.pop_front( 8 ) );
					} else {
						default_case( );
					}
					break;
				case 'I':
					if( peek<"IF">( cur_line ) ) {
						result.emplace_back( LexTypes::If, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'L':
					if( peek<"LET">( cur_line ) ) {
						result.emplace_back( LexTypes::Let, cur_line.pop_front( 3 ) );
					} else {
						default_case( );
					}
					break;
				case 'N':
					if( peek<"NEXT", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::Next, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'O':
					if( peek<"OPERATOR">( cur_line ) ) {
						result.emplace_back( LexTypes::Operator, cur_line.pop_front( 8 ) );
					} else {
						default_case( );
					}
					break;
				case '#':
				case '\'':
					return;
				case 'R':
					if( peek<"REM">( cur_line ) ) {
						return;
					} else if( peek<"RETURN">( cur_line ) ) {
						result.emplace_back( LexTypes::Return, cur_line.pop_front( 6 ) );
					} else {
						default_case( );
					}
					break;
				case 'T':
					if( peek<"TRY", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::Try, cur_line.pop_front( 3 ) );
					} else if( peek<"THEN", IsTerm::Yes>( cur_line ) ) {
						result.emplace_back( LexTypes::Then, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'W':
					if( peek<"WHILE">( cur_line ) ) {
						result.emplace_back( LexTypes::While, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				default:
					daw_fail_if( is_char_control( cur_line.front( ) ) );
					default_case( );
					break;
				}
				cur_line.trim_prefix( );
				//				cur_line.remove_prefix_while( match_ws );
			}
			result.emplace_back( LexTypes::EndOfLine, daw::string_view{ } );
		}

	} // namespace
#if defined( DAW_BASICALLY_CX_IMPL )
	constexpr
#endif
	  daw::vector<LexValue>
	  lexer( daw::string_view source ) {
		auto first = lex_iter( source );
		auto last = lex_iter( );
		return daw::vector<LexValue>( first, last );
	}
} // namespace daw::basically::lexer