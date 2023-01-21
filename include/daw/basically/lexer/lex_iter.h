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
	[[nodiscard]] DAW_IMPL_CX LexValue get_next_token( daw::string_view &source );
	inline constexpr auto match_ws = any_of<' ', '\t'>;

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
		LexValue m_current_value = { LexTypes::Unknown, daw::string_view{ } };

	public:
		explicit lex_iter( ) = default;

		explicit constexpr lex_iter( daw::string_view source )
		  : m_source( source.trim_prefix( ) )
		  , m_current_value{ LexTypes::StartOfFile, m_source } {}

		constexpr void trim_spaces( ) {
			m_source.remove_prefix_while( match_ws );
		}

		[[nodiscard]] constexpr const_reference operator*( ) const {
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
			trim_spaces( );
			if( m_source.empty( ) and m_current_value.type == LexTypes::EndOfFile ) {
				m_current_value.type = LexTypes::Unknown;
				m_source = daw::string_view{ };
				return *this;
			}
			m_current_value = get_next_token( m_source );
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

		[[nodiscard]] constexpr bool operator!=( lex_iter const &rhs ) const {
			return m_source.data( ) != rhs.m_source.data( ) or
			       m_current_value != rhs.m_current_value;
		}
	};
} // namespace daw::basically::lexer