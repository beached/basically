// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_value.h"

#include <daw/daw_cxmath.h>
#include <daw/daw_unique_ptr.h>

#include <cstdint>

namespace daw::basically::ast {
	struct ASTNodeValueInteger : ASTNodeValue {

		explicit ASTNodeValueInteger( ) = default;

		[[nodiscard]] constexpr virtual unsigned size( ) const noexcept = 0;
		[[nodiscard]] constexpr virtual bool is_signed( ) const noexcept = 0;
	};

	using ASTNodeValueIntegerPtr = daw::unique_ptr<ASTNodeValueInteger>;

	struct ASTNodeValueInt1 : ASTNodeValueInteger {
		std::int8_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt1( std::int8_t v ) noexcept
		  : value( v ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		explicit constexpr ASTNodeValueInt1( std::int8_t v,
		                                     IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {
			if( value != 0 and value != -1 ) {
				impl::do_error( "Int1 values can only be 0 or -1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int1 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 1;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt1Ptr = daw::unique_ptr<ASTNodeValueInt1>;

	struct ASTNodeValueUInt1 : ASTNodeValueInteger {
		std::uint8_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt1( std::uint8_t v ) noexcept
		  : value( v ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		explicit constexpr ASTNodeValueUInt1( std::uint8_t v,
		                                      IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {
			if( value > 1 ) {
				impl::do_error( "UInt1 values can only be 0 or 1" );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt1 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 1;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt1Ptr = daw::unique_ptr<ASTNodeValueUInt1>;

	struct ASTNodeValueInt8 : ASTNodeValueInteger {
		std::int8_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt8( std::int8_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueInt8( std::int8_t v,
		                                     IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int8 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 8;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt8Ptr = daw::unique_ptr<ASTNodeValueInt8>;

	struct ASTNodeValueUInt8 : ASTNodeValueInteger {
		std::uint8_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt8( std::uint8_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueUInt8( std::uint8_t v,
		                                      IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt8 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 8;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt8Ptr = daw::unique_ptr<ASTNodeValueUInt8>;

	struct ASTNodeValueInt16 : ASTNodeValueInteger {
		std::int16_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt16( std::int16_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueInt16( std::int16_t v,
		                                      IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int16 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 16;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt16Ptr = daw::unique_ptr<ASTNodeValueInt16>;

	struct ASTNodeValueUInt16 : ASTNodeValueInteger {
		std::uint16_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt16( std::uint16_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueUInt16( std::uint16_t v,
		                                       IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt16 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 16;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt16Ptr = daw::unique_ptr<ASTNodeValueUInt16>;

	struct ASTNodeValueInt32 : ASTNodeValueInteger {
		std::int32_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt32( std::int32_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueInt32( std::int32_t v,
		                                      IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int32 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 32;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt32Ptr = daw::unique_ptr<ASTNodeValueInt32>;

	struct ASTNodeValueUInt32 : ASTNodeValueInteger {
		std::uint32_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt32( std::uint32_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueUInt32( std::uint32_t v,
		                                       IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt32 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 32;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt32Ptr = daw::unique_ptr<ASTNodeValueUInt32>;

	struct ASTNodeValueInt64 : ASTNodeValueInteger {
		std::int64_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt64( std::int64_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueInt64( std::int64_t v,
		                                      IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int64 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 64;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt64Ptr = daw::unique_ptr<ASTNodeValueInt64>;

	struct ASTNodeValueUInt64 : ASTNodeValueInteger {
		std::uint64_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt64( std::uint64_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueUInt64( std::uint64_t v,
		                                       IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt64 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 64;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt64Ptr = daw::unique_ptr<ASTNodeValueUInt64>;

	struct ASTNodeValueInt128 : ASTNodeValueInteger {
		daw::int128_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueInt128( daw::int128_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueInt128( daw::int128_t v,
		                                       IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"Int128 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 128;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return true;
		}
	};
	using ASTNodeValueInt128Ptr = daw::unique_ptr<ASTNodeValueInt128>;

	struct ASTNodeValueUInt128 : ASTNodeValueInteger {
		daw::uint128_t value;
		IsConstant is_constant = IsConstant::No;

		explicit constexpr ASTNodeValueUInt128( daw::uint128_t v ) noexcept
		  : value( v ) {}

		explicit constexpr ASTNodeValueUInt128( daw::uint128_t v,
		                                        IsConstant constant ) noexcept
		  : value( v )
		  , is_constant( constant ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"UInt128 value""is_constant":{},"value":{}}})",
			  static_cast<bool>( is_constant ), value );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;

		[[nodiscard]] constexpr unsigned size( ) const noexcept override {
			return 128;
		}

		[[nodiscard]] constexpr bool is_signed( ) const noexcept override {
			return false;
		}
	};
	using ASTNodeValueUInt128Ptr = daw::unique_ptr<ASTNodeValueUInt128>;
} // namespace daw::basically::ast
