// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_value.h"
#include "daw/basically/numeric_suffix.h"

#include <daw/daw_cxmath.h>
#include <daw/daw_unique_ptr.h>

#include <cstdint>

namespace daw::basically::ast {
	struct ASTNodeExpressionValueInteger : ASTNodeExpressionValue {
		NumericSuffix suffix = NumericSuffix::None;

		explicit constexpr ASTNodeExpressionValueInteger( NodeKind k ) noexcept
		  : ASTNodeExpressionValue( k ) {}
		explicit constexpr ASTNodeExpressionValueInteger(
		  NodeKind k, IsConstant constant ) noexcept
		  : ASTNodeExpressionValue( k, constant ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind >= NodeKind::ValueInt1 and
			       n->kind <= NodeKind::ValueUInt128;
		}

		[[nodiscard]] constexpr virtual unsigned size( ) const noexcept = 0;
		[[nodiscard]] constexpr virtual bool is_signed( ) const noexcept = 0;
		/// The value's bits, sign extended to 128 bits
		[[nodiscard]] constexpr virtual daw::uint128_t
		raw_value( ) const noexcept = 0;

		[[nodiscard]] constexpr ValueType value_type( ) const noexcept override {
			return ValueType::Integer;
		}

	protected:
		/// A copy of this literal keeps its suffix
		template<typename Node>
		[[nodiscard]] daw::unique_ptr<ASTNode>
		with_suffix( daw::unique_ptr<Node> copy ) const {
			copy->suffix = suffix;
			return copy;
		}
	};

	using ASTNodeExpressionValueIntegerPtr =
	  daw::unique_ptr<ASTNodeExpressionValueInteger>;

	struct ASTNodeExpressionValueInt1 : ASTNodeExpressionValueInteger {
		std::int8_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueInt1>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt1( std::int8_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt1 )
		  , value( v ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		explicit constexpr ASTNodeExpressionValueInt1(
		  std::int8_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt1, constant )
		  , value( v ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int1 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueUInt1>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt1( std::uint8_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt1 )
		  , value( v ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		explicit constexpr ASTNodeExpressionValueUInt1(
		  std::uint8_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt1, constant )
		  , value( v ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt1 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueInt8;
		}

		std::int8_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueInt8>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt8( std::int8_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt8 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt8(
		  std::int8_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt8, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int8 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueUInt8;
		}

		std::uint8_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueUInt8>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt8( std::uint8_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt8 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt8(
		  std::uint8_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt8, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt8 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueInt16;
		}

		std::int16_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueInt16>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt16( std::int16_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt16 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt16(
		  std::int16_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt16, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int16 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueUInt16;
		}

		std::uint16_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix( daw::make_unique<ASTNodeExpressionValueUInt16>(
			  value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt16( std::uint16_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt16 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt16(
		  std::uint16_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt16, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt16 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueInt32;
		}

		std::int32_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueInt32>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt32( std::int32_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt32 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt32(
		  std::int32_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt32, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int32 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueUInt32;
		}

		std::uint32_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix( daw::make_unique<ASTNodeExpressionValueUInt32>(
			  value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt32( std::uint32_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt32 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt32(
		  std::uint32_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt32, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt32 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueInt64;
		}

		std::int64_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix(
			  daw::make_unique<ASTNodeExpressionValueInt64>( value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt64( std::int64_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt64 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt64(
		  std::int64_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt64, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int64 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueUInt64;
		}

		std::uint64_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix( daw::make_unique<ASTNodeExpressionValueUInt64>(
			  value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt64( std::uint64_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt64 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt64(
		  std::uint64_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt64, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt64 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueInt128;
		}

		daw::int128_t value;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix( daw::make_unique<ASTNodeExpressionValueInt128>(
			  value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueInt128( daw::int128_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt128 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueInt128(
		  daw::int128_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueInt128, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Int128 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return with_suffix( daw::make_unique<ASTNodeExpressionValueUInt128>(
			  value, m_is_constant ) );
		}

		[[nodiscard]] constexpr daw::uint128_t
		raw_value( ) const noexcept override {
			return static_cast<daw::uint128_t>( value );
		}

		explicit constexpr ASTNodeExpressionValueUInt128(
		  daw::uint128_t v ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt128 )
		  , value( v ) {}

		explicit constexpr ASTNodeExpressionValueUInt128(
		  daw::uint128_t v, IsConstant constant ) noexcept
		  : ASTNodeExpressionValueInteger( NodeKind::ValueUInt128, constant )
		  , value( v ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"UInt128 value","is_constant":{},"value":{}}})",
			  static_cast<bool>( m_is_constant ),
			  value );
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
