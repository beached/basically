// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_literal.h"

#include <daw/daw_cxmath.h>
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
				impl::do_error( "Int1 literals can only be 0 or -1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int1 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt1Ptr = daw::unique_ptr<ASTNodeLiteralInt1>;

	struct ASTNodeLiteralUInt1 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralUInt1( std::int8_t v ) noexcept
		  : value( v ) {
			if( value != 0 and value != 1 ) {
				impl::do_error( "UInt1 literals can only be 0 or 1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt1 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt1Ptr = daw::unique_ptr<ASTNodeLiteralUInt1>;

	struct ASTNodeLiteralInt8 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralInt8( std::int8_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int8 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt8Ptr = daw::unique_ptr<ASTNodeLiteralInt8>;

	struct ASTNodeLiteralUInt8 : ASTNodeLiteralInteger {
		std::int8_t value;

		explicit constexpr ASTNodeLiteralUInt8( std::uint8_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt8 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt8Ptr = daw::unique_ptr<ASTNodeLiteralUInt8>;

	struct ASTNodeLiteralInt16 : ASTNodeLiteralInteger {
		std::int16_t value;

		explicit constexpr ASTNodeLiteralInt16( std::int16_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int16 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt16Ptr = daw::unique_ptr<ASTNodeLiteralInt16>;

	struct ASTNodeLiteralUInt16 : ASTNodeLiteralInteger {
		std::int16_t value;

		explicit constexpr ASTNodeLiteralUInt16( std::uint16_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt16 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt16Ptr = daw::unique_ptr<ASTNodeLiteralUInt16>;

	struct ASTNodeLiteralInt32 : ASTNodeLiteralInteger {
		std::int32_t value;

		explicit constexpr ASTNodeLiteralInt32( std::int32_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int32 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt32Ptr = daw::unique_ptr<ASTNodeLiteralInt32>;

	struct ASTNodeLiteralUInt32 : ASTNodeLiteralInteger {
		std::int32_t value;

		explicit constexpr ASTNodeLiteralUInt32( std::uint32_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt32 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt32Ptr = daw::unique_ptr<ASTNodeLiteralUInt32>;

	struct ASTNodeLiteralInt64 : ASTNodeLiteralInteger {
		std::int64_t value;

		explicit constexpr ASTNodeLiteralInt64( std::int64_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int64 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt64Ptr = daw::unique_ptr<ASTNodeLiteralInt64>;

	struct ASTNodeLiteralUInt64 : ASTNodeLiteralInteger {
		std::int64_t value;

		explicit constexpr ASTNodeLiteralUInt64( std::uint64_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt64 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt64Ptr = daw::unique_ptr<ASTNodeLiteralUInt64>;

	struct ASTNodeLiteralInt128 : ASTNodeLiteralInteger {
		daw::int128_t value;

		explicit constexpr ASTNodeLiteralInt128( daw::int128_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"Int128 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralInt128Ptr = daw::unique_ptr<ASTNodeLiteralInt128>;

	struct ASTNodeLiteralUInt128 : ASTNodeLiteralInteger {
		daw::int128_t value;

		explicit constexpr ASTNodeLiteralUInt128( daw::uint128_t v ) noexcept
		  : value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format( R"({{"type":"UInt128 literal","value":{}}})", value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};
	using ASTNodeLiteralUInt128Ptr = daw::unique_ptr<ASTNodeLiteralUInt128>;
} // namespace daw::basically::ast
