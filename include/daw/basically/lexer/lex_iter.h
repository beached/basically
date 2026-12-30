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

#include <daw/daw_attributes.h>
#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>
#include <daw/vector.h>

#include <iterator>

namespace daw::basically::lexer {
	/// Get the next token from source.  previous is the type of the token
	/// before it, as a word directly after a . is always a member name
	[[nodiscard]] DAW_IMPL_CX LexValue get_next_token( char const *&token_start,
	                                                   daw::string_view &source,
	                                                   LexTypes previous );
	inline constexpr auto match_ws = any_of<' ', '\t'>;

	struct lex_iter {
		using value_type = LexValue;
		using reference = value_type;
		using const_reference = value_type;
		using difference_type = std::ptrdiff_t;
		using iterator_category = std::forward_iterator_tag;

	private:
		daw::string_view m_source = { };
		LexValue m_current_value =
		  LexValue{ LexTypes::Unknown, daw::string_view{} };
		/// How far lines have been counted, and how many there were before it
		char const *m_counted = nullptr;
		char const *m_line_start = nullptr;
		std::uint32_t m_line = 1;

	public:
		explicit lex_iter( ) = default;

		explicit constexpr lex_iter( daw::string_view source )
		  : m_counted( source.data( ) )
		  , m_line_start( source.data( ) ) {
			m_source = source.trim_prefix( );
			m_current_value = LexValue{ LexTypes::StartOfFile, m_source };
			m_current_value.line = 1;
			m_current_value.column = 1;
		}

		constexpr void trim_spaces( ) {
			m_source.remove_prefix_while( match_ws );
		}

		[[nodiscard]] constexpr const_reference operator*( ) const {
			return m_current_value;
		}

		constexpr void advance_to( char const *pos ) {
			for( ; m_counted != nullptr and m_counted < pos; ++m_counted ) {
				if( *m_counted == '\n' ) {
					++m_line;
					m_line_start = m_counted + 1;
				}
			}
		}

		[[nodiscard]] constexpr std::uint32_t column_at( char const *pos ) const {
			return m_line_start
			         ? static_cast<std::uint32_t>( pos - m_line_start ) + 1U
			         : 0U;
		}

		constexpr lex_iter &operator++( ) {
			assert( not( m_current_value.type == LexTypes::Unknown and
			             m_source.data( ) == nullptr ) );
			trim_spaces( );
			if( m_source.empty( ) and m_current_value.type == LexTypes::EndOfFile ) {
				m_current_value.type = LexTypes::Unknown;
				m_source = daw::string_view{ };
				return *this;
			}
			char const *start = m_source.data( );
			advance_to( start );
			auto const column = column_at( start );
			if !consteval {
				// An error in the token is here
				impl::error_location =
				  impl::source_location{ m_line, column, impl::error_location.file };
				try {
					m_current_value =
					  get_next_token( start, m_source, m_current_value.type );
				} catch( impl::compile_error &error ) {
					advance_to( start );
					error.where.line = m_line;
					error.where.column = column_at( start );
					throw;
				}
			} else {
				m_current_value =
				  get_next_token( start, m_source, m_current_value.type );
			}
			advance_to( start );
			m_current_value.line = m_line;
			m_current_value.column = column_at( start );
			return *this;
		}

		[[nodiscard]] constexpr lex_iter operator++( int ) & {
			auto result = *this;
			this->operator++( );
			return result;
		}

		[[nodiscard]] constexpr bool operator==( lex_iter const &rhs ) const {
			return m_source.data( ) == rhs.m_source.data( ) and
			       m_current_value == rhs.m_current_value;
		}

		[[nodiscard]] constexpr bool
		operator!=( lex_iter const &rhs ) const = default;
	};
} // namespace daw::basically::lexer