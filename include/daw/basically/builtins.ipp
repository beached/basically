// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/utility/daw_static_string.h"

#include <daw/daw_always_false.h>
#include <daw/daw_string_view.h>

namespace daw::basically::builtins {
	namespace {
		template<typename T>
		struct unexpected_builtin_op {
			static_assert( always_false_v<T>, "Unexpected builtin_op_name" );
		};
		template<utility::static_string OpName>
		inline constexpr auto basic_operator_sv =
		  unexpected_builtin_op<decltype( OpName )>{ };

		template<>
		inline constexpr daw::string_view
		  basic_operator_sv<utility::static_string{ "+rhs" }> = R"BASIC(
OPERATOR +( value ) PRECEDENCE 2
	RETURN value
ENDOPERATOR
	)BASIC";

		template<>
		inline constexpr daw::string_view
		  basic_operator_sv<utility::static_string{ "-rhs" }> = R"BASIC(
OPERATOR -( value ) PRECEDENCE 2
	RETURN 0 - value
ENDOPERATOR
	)BASIC";

		template<>
		inline constexpr daw::string_view
		  basic_operator_sv<utility::static_string{ "lhs**rhs" }> =
		    R"BASIC(
OPERATOR **( base, exponent ) PRECEDENCE 1
	ALIAS Arithmetic = TYPEOF( base )
	IF base < 0 THEN
		RETURN Arithmetic()
	ENDIF
	LET y = Arithmetic(1)
	LET p = exponent
	LOOP
		IF (N & 1) = 0 THEN
			y = p * y
		ENDIF
		base = base >> 1
		IF base = 0 THEN
			RETURN y
		ENDIF
		p = p * p
	ENDLOOP
ENDOPERATOR
	)BASIC";

		template<>
		inline constexpr daw::string_view
		  basic_operator_sv<utility::static_string{ "lhs<=>rhs" }> =
		    R"BASIC(
OPERATOR <=>( lhs, rhs ) PRECEDENCE 7 AS Int32
	IF lhs < rhs THEN
		RETURN -1
	ELSEIF rhs < rhs THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDOPERATOR
)BASIC";

		template<>
		inline constexpr daw::string_view
		  basic_operator_sv<utility::static_string{ "lhs cmp rhs" }> =
		    R"BASIC(
OPERATOR cmp( lhs, rhs ) PRECEDENCE 7 AS Int32
	RETURN lhs <=> rhs
ENDOPERATOR
)BASIC";
	} // namespace
} // namespace daw::basically::builtins
