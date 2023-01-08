// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_value.h"

#include <daw/daw_cxmath.h>
#include <daw/daw_unique_ptr.h>

#include <cstdint>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueInteger : ASTNodeExpressionValue {

		explicit ASTNodeExpressionValueInteger( ) = default;

		[[nodiscard]] constexpr virtual unsigned size( ) const noexcept = 0;
		[[nodiscard]] constexpr virtual bool is_signed( ) const noexcept = 0;

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::Integer;
		}
	};

	using ASTNodeExpressionValueIntegerPtr =
	  daw::unique_ptr<ASTNodeExpressionValueInteger>;

	struct ASTNodeExpressionValueInt1 : ASTNodeExpressionValueInteger {
		std::int8_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt1( std::int8_t v ) noexcept
		  : value( v ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		explicit constexpr ASTNodeExpressionValueInt1(
		  std::int8_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int1 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 1;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeExpressionValueInt1Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt1>;

	struct ASTNodeExpressionValueUInt1 : ASTNodeExpressionValueInteger {
		std::uint8_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt1( std::uint8_t v ) noexcept
		  : value( v ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		explicit constexpr ASTNodeExpressionValueUInt1(
		  std::uint8_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt1 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 1;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeExpressionValueUInt1Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt1>;

	struct ASTNodeExpressionValueInt8 : ASTNodeExpressionValueInteger {
		std::int8_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt8( std::int8_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt8(
		  std::int8_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int8 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 8;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeExpressionValueInt8Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt8>;

	struct ASTNodeExpressionValueUInt8 : ASTNodeExpressionValueInteger {
		std::uint8_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt8( std::uint8_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt8(
		  std::uint8_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt8 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 8;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeExpressionValueUInt8Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt8>;

	struct ASTNodeExpressionValueInt16 : ASTNodeExpressionValueInteger {
		std::int16_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt16( std::int16_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt16(
		  std::int16_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int16 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 16;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeExpressionValueInt16Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt16>;

	struct ASTNodeExpressionValueUInt16 : ASTNodeExpressionValueInteger {
		std::uint16_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt16( std::uint16_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt16(
		  std::uint16_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt16 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 16;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeExpressionValueUInt16Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt16>;

	struct ASTNodeExpressionValueInt32 : ASTNodeExpressionValueInteger {
		std::int32_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt32( std::int32_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt32(
		  std::int32_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int32 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 32;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeExpressionValueInt32Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt32>;

	struct ASTNodeExpressionValueUInt32 : ASTNodeExpressionValueInteger {
		std::uint32_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt32( std::uint32_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt32(
		  std::uint32_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt32 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 32;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};

	using ASTNodeExpressionValueUInt32Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt32>;

	struct ASTNodeExpressionValueInt64 : ASTNodeExpressionValueInteger {
		std::int64_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt64( std::int64_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt64(
		  std::int64_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int64 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 64;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};

	using ASTNodeExpressionValueInt64Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt64>;

	struct ASTNodeExpressionValueUInt64 : ASTNodeExpressionValueInteger {
		std::uint64_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt64( std::uint64_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt64(
		  std::uint64_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt64 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 64;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};

	using ASTNodeExpressionValueUInt64Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt64>;

	struct ASTNodeExpressionValueInt128 : ASTNodeExpressionValueInteger {
		daw::int128_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueInt128( daw::int128_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt128(
		  daw::int128_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int128 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 128;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};

	using ASTNodeExpressionValueInt128Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueInt128>;

	struct ASTNodeExpressionValueUInt128 : ASTNodeExpressionValueInteger {
		daw::uint128_t value;
		IsConstant m_is_constant = IsConstant::No;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return m_is_constant;
		}

		explicit constexpr ASTNodeExpressionValueUInt128(
		  daw::uint128_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt128(
		  daw::uint128_t v, IsConstant constant ) noexcept
		  : value( v )
		  , m_is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt128 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 128;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeExpressionValueUInt128Ptr =
	  daw::unique_ptr<ASTNodeExpressionValueUInt128>;
} // namespace daw::basically::ast
