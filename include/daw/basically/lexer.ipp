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

		constexpr LexValue get_next_token( daw::string_view &source ) {
			constexpr auto default_case = []( auto &src ) {
				constexpr auto is_stop_char = []( char c ) {
					daw_fail_if( is_char_control( c ) );
					if( is_char_symbol( c ) ) {
						return true;
					}
					return any_of<' ', '\t', '\n', '\\'>( c );
				};
				auto result = LexValue{
				  LexTypes::CharRange, src.pop_front_until( is_stop_char, nodiscard ) };
				return result;
			};

			while( not source.empty( ) ) {
				switch( to_upper( source[0] ) ) {
				case '\\':
				case '#':
				case '\'':
					source.remove_prefix_until( '\n' );
					break;
				case '\n':
					return LexValue{ LexTypes::EndOfLine, source.pop_front( 1 ) };
				case '(':
					return LexValue( LexTypes::LeftBracket, source.pop_front( 1 ) );
				case ')':
					return LexValue( LexTypes::RightBracket, source.pop_front( 1 ) );
				case '[':
					return LexValue( LexTypes::LeftSquareBracket, source.pop_front( 1 ) );
				case ']':
					return LexValue( LexTypes::RightSquareBracket,
					                 source.pop_front( 1 ) );
				case '{':
					return LexValue( LexTypes::LeftCurlyBracket, source.pop_front( 1 ) );
				case '}':
					return LexValue( LexTypes::RightCurlyBracket, source.pop_front( 1 ) );
				case '=':
					return LexValue( LexTypes::Equal, source.pop_front( 1 ) );
				case ',':
					return LexValue( LexTypes::Comma, source.pop_front( 1 ) );
				case '"':
					return LexValue( LexTypes::String, skip_string( source ) );
				case '.':
					return LexValue( LexTypes::Dot, source.pop_front( 1 ) );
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
					return LexValue( LexTypes::Number, skip_number( source ) );
				case 'A':
					if( peek<"ALIAS">( source ) ) {
						return LexValue( LexTypes::Alias, source.pop_front( 5 ) );
					} else if( peek<"AS">( source ) ) {
						return LexValue( LexTypes::As, source.pop_front( 2 ) );
					}
					return default_case( source );
				case 'C':
					if( peek<"CATCH">( source ) ) {
						return LexValue( LexTypes::Catch, source.pop_front( 5 ) );
					} else if( peek<"CLASS">( source ) ) {
						return LexValue( LexTypes::Class, source.pop_front( 5 ) );
					}
					return default_case( source );
				case 'D':
					if( peek<"DO", IsTerm::Yes>( source ) ) {
						return LexValue( LexTypes::Do, source.pop_front( 2 ) );
					}
					return default_case( source );
				case 'E':
					if( peek<"ENDFUNCTION", IsTerm::Yes>( source ) ) {
						auto result =
						  LexValue( LexTypes::EndFunction, source.pop_front( 11 ) );
						source.trim_prefix( );
						daw_fail_if( not source.empty( ) );
						return result;
					} else if( peek<"ENDCLASS", IsTerm::Yes>( source ) ) {
						auto result = LexValue( LexTypes::EndClass, source.pop_front( 7 ) );
						source.trim_prefix( );
						daw_fail_if( not source.empty( ) );
						return result;
					} else if( peek<"ENDIF", IsTerm::Yes>( source ) ) {
						auto result = LexValue( LexTypes::EndIf, source.pop_front( 5 ) );
						source.trim_prefix( );
						daw_fail_if( not source.empty( ) );
						return result;
					} else if( peek<"ENDOPERATOR", IsTerm::Yes>( source ) ) {
						auto result =
						  LexValue( LexTypes::EndOperator, source.pop_front( 11 ) );
						source.trim_prefix( );
						daw_fail_if( not source.empty( ) );
						return result;
					} else if( peek<"ENDTRY", IsTerm::Yes>( source ) ) {
						auto result = LexValue( LexTypes::EndTry, source.pop_front( 6 ) );
						source.trim_prefix( );
						return result;
					}
					return default_case( source );
				case 'F':
					if( peek<"FOR">( source ) ) {
						return LexValue( LexTypes::For, source.pop_front( 3 ) );
					} else if( peek<"FOREACH">( source ) ) {
						return LexValue( LexTypes::ForEach, source.pop_front( 7 ) );
					} else if( peek<"FINALLY", IsTerm::Yes>( source ) ) {
						return LexValue( LexTypes::Finally, source.pop_front( 7 ) );
					} else if( peek<"FUNCTION">( source ) ) {
						return LexValue( LexTypes::Function, source.pop_front( 8 ) );
					}
					return default_case( source );
				case 'I':
					if( peek<"IF">( source ) ) {
						return LexValue( LexTypes::If, source.pop_front( 2 ) );
					}
					return default_case( source );
				case 'L':
					if( peek<"LET">( source ) ) {
						return LexValue( LexTypes::Let, source.pop_front( 3 ) );
					}
					return default_case( source );
				case 'N':
					if( peek<"NEXT", IsTerm::Yes>( source ) ) {
						return LexValue( LexTypes::Next, source.pop_front( 4 ) );
					}
					return default_case( source );
				case 'O':
					if( peek<"OPERATOR">( source ) ) {
						return LexValue( LexTypes::Operator, source.pop_front( 8 ) );
					}
					return default_case( source );
				case 'R':
					if( peek<"REM">( source ) ) {
						source.remove_prefix_until( '\n' );
						break;
					} else if( peek<"RETURN">( source ) ) {
						return LexValue( LexTypes::Return, source.pop_front( 6 ) );
					}
					return default_case( source );
				case 'T':
					if( peek<"TRY", IsTerm::Yes>( source ) ) {
						return LexValue( LexTypes::Try, source.pop_front( 3 ) );
					} else if( peek<"THEN", IsTerm::Yes>( source ) ) {
						return LexValue( LexTypes::Then, source.pop_front( 4 ) );
					}
					return default_case( source );
				case 'W':
					if( peek<"WHILE">( source ) ) {
						return LexValue( LexTypes::While, source.pop_front( 5 ) );
					}
					return default_case( source );
				default:
					daw_fail_if( is_char_control( source.front( ) ) );
					return default_case( source );
				}
				source.remove_prefix_while( match_ws );
			}
			return LexValue{ LexTypes::EndOfFile, source };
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
			value_type m_current_value{ LexTypes::Unknown, daw::string_view{} };

		public:
			lex_iter( ) = default;

			constexpr lex_iter( daw::string_view source )
			  : m_source( source ) {
				m_source.trim_prefix();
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
				assert( not( m_current_value.type == LexTypes::Unknown and
				             m_source.data( ) == nullptr ) );
				m_source.remove_prefix_while( match_ws );
				if( m_source.empty( ) and
				    m_current_value.type == LexTypes::EndOfFile ) {
					m_current_value.type = LexTypes::Unknown;
					m_source = daw::string_view{ };
					return *this;
				}
				m_current_value = get_next_token( m_source );
				return *this;
			}

			constexpr lex_iter operator++( int ) {
				auto result = *this;
				this->operator++( );
				return result;
			}

			constexpr bool operator==( lex_iter const &rhs ) const {
				return m_source.data( ) == rhs.m_source.data( ) and
				       m_current_value == rhs.m_current_value;
			}

			constexpr bool operator!=( lex_iter const &rhs ) const {
				return m_source.data( ) != rhs.m_source.data( ) or
				       m_current_value != rhs.m_current_value;
			}
		};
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