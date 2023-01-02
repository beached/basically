// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "../ast.h"

#include <daw/vector.h>

#include <algorithm>
#include <optional>

namespace daw::basically::parser {
	enum class operator_type { Prefix, Infix };
	struct operator_reg_item {
		std::string name;
		operator_type type;
		unsigned precedence;

		constexpr operator_reg_item( daw::string_view op_name,
		                             operator_type op_type, unsigned op_precedence )
		  : name( static_cast<std::string>( op_name ) )
		  , type( op_type )
		  , precedence( op_precedence ) {}

		constexpr bool operator==( operator_reg_item const & ) const = default;
		constexpr bool operator!=( operator_reg_item const & ) const = default;

		constexpr bool operator<( operator_reg_item const &rhs ) const noexcept {
			return precedence < rhs.precedence;
		}
	};
	struct parser_state {
		daw::vector<operator_reg_item> operators{ };

		parser_state( ) = default;

		constexpr void op_register( daw::string_view name, operator_type op_type,
		                            unsigned precedence ) {
			auto const pos =
			  std::find_if( std::begin( operators ), std::end( operators ),
			                [name, op_type]( auto const &rhs ) {
				                return name == rhs.name and op_type == rhs.type;
			                } );
			daw_fail_if( pos != std::end( operators ),
			             "Attempt to register more than one op with same sequence" );
			operators.emplace_back( static_cast<std::string>( name ), op_type,
			                        precedence );
			std::sort( std::begin( operators ), std::end( operators ) );
		}

		[[nodiscard]] constexpr std::optional<operator_reg_item>
		find_op( daw::string_view name, operator_type op_type ) const {
			for( auto const &op : operators ) {
				if( name == op.name and op.type == op_type ) {
					return op;
				}
			}
			return { };
		}

		[[nodiscard]] constexpr std::optional<operator_reg_item>
		find_op( daw::string_view name ) const {
			for( auto const &op : operators ) {
				if( name == op.name ) {
					return op;
				}
			}
			return { };
		}
	};
} // namespace daw::basically::parser
