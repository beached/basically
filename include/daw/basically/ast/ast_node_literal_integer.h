// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_literal.h"

#include <daw/daw_unique_ptr.h>

#include <cstdint>

namespace daw::basically::ast {
	struct ASTNodeLiteralInteger : ASTNodeLiteral {

		explicit ASTNodeLiteralInteger( ) = default;
	};

	using ASTNodeLiteralIntegerPtr = daw::unique_ptr<ASTNodeLiteralInteger>;

	struct ASTNodeLiteralInt1 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralInt1( std::int8_t v ) noexcept
		  : value( v ) {
			if( value != 0 and value != -1 ) {
				std::terminate( );
			}
		}
	};

	struct ASTNodeLiteralUInt1 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralUInt1( std::int8_t v ) noexcept
		  : value( v ) {
			if( value != 0 and value != 1 ) {
				std::terminate( );
			}
		}
	};

	struct ASTNodeLiteralInt8 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralInt8( std::int8_t v ) noexcept
		  : value( v ) {}
	};

	struct ASTNodeLiteralUInt8 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralUInt8( std::uint8_t v ) noexcept
		  : value( v ) {}
	};
} // namespace daw::basically::ast
