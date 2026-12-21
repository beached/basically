// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast/ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>

namespace daw::basically::check {
	using TypePtr = ast::ASTNodeExpressionTypeName const *;

	/// What the compiler knows about a type.  Classes, Char and the reflection
	/// types come later
	enum class TypeKind {
		Boolean,
		SignedInteger,
		UnsignedInteger,
		Float,
		String,
		Byte,
		CodePoint,
		Array
	};

	struct type_info {
		TypeKind kind;
		/// Width in bits of a numeric, Byte or CodePoint type, otherwise 0
		unsigned bits = 0;
	};

	/// The builtin types, by name.  Returns false for any other name
	[[nodiscard]] inline bool builtin_type_info( daw::string_view name,
	                                             type_info &result ) {
		struct entry {
			daw::string_view name;
			type_info info;
		};
		static constexpr entry entries[] = {
		  { "Boolean", { TypeKind::Boolean, 1 } },
		  { "Int8", { TypeKind::SignedInteger, 8 } },
		  { "Int16", { TypeKind::SignedInteger, 16 } },
		  { "Int32", { TypeKind::SignedInteger, 32 } },
		  { "Int64", { TypeKind::SignedInteger, 64 } },
		  { "Int128", { TypeKind::SignedInteger, 128 } },
		  { "UInt8", { TypeKind::UnsignedInteger, 8 } },
		  { "UInt16", { TypeKind::UnsignedInteger, 16 } },
		  { "UInt32", { TypeKind::UnsignedInteger, 32 } },
		  { "UInt64", { TypeKind::UnsignedInteger, 64 } },
		  { "UInt128", { TypeKind::UnsignedInteger, 128 } },
		  { "Float32", { TypeKind::Float, 32 } },
		  { "Float64", { TypeKind::Float, 64 } },
		  { "String", { TypeKind::String, 0 } },
		  { "Byte", { TypeKind::Byte, 8 } },
		  { "CodePoint", { TypeKind::CodePoint, 32 } } };
		for( auto const &e : entries ) {
			if( e.name == name ) {
				result = e.info;
				return true;
			}
		}
		return false;
	}

	/// Information about an interned type
	[[nodiscard]] inline type_info get_type_info( TypePtr t ) {
		daw_fail_if( not t, "Unexpected null type" );
		if( t->rank > 0 ) {
			return { TypeKind::Array, 0 };
		}
		auto result = type_info{ TypeKind::Boolean, 0 };
		daw_fail_if( not builtin_type_info( t->identifier, result ),
		             "Unknown type " + t->identifier );
		return result;
	}

	[[nodiscard]] inline bool is_integer( TypePtr t ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
			return true;
		case TypeKind::Boolean:
		case TypeKind::Float:
		case TypeKind::String:
		case TypeKind::Byte:
		case TypeKind::CodePoint:
		case TypeKind::Array:
			return false;
		}
		return false;
	}

	[[nodiscard]] inline bool is_signed_integer( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::SignedInteger;
	}

	[[nodiscard]] inline bool is_float( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Float;
	}

	[[nodiscard]] inline bool is_numeric( TypePtr t ) {
		return is_integer( t ) or is_float( t );
	}

	[[nodiscard]] inline bool is_boolean( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Boolean;
	}

	/// Types whose values are held in memory and passed by pointer
	[[nodiscard]] inline bool is_aggregate( TypePtr t ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::String:
		case TypeKind::Array:
			return true;
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::CodePoint:
			return false;
		}
		return false;
	}

	/// The implicit conversions: the identity, and widening that keeps the
	/// signedness, e.g. Int8 to Int32 or Float32 to Float64
	[[nodiscard]] inline bool implicitly_convertible( TypePtr from, TypePtr to ) {
		if( from == to ) {
			return true;
		}
		auto const f = get_type_info( from );
		auto const t = get_type_info( to );
		if( f.kind != t.kind ) {
			return false;
		}
		switch( f.kind ) {
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
			return f.bits <= t.bits;
		case TypeKind::Boolean:
		case TypeKind::String:
		case TypeKind::Byte:
		case TypeKind::CodePoint:
		case TypeKind::Array:
			return false;
		}
		return false;
	}

	/// The type two numeric operands are combined in: the wider of the two when
	/// one converts implicitly to the other, otherwise null
	[[nodiscard]] inline TypePtr common_type( TypePtr a, TypePtr b ) {
		if( implicitly_convertible( a, b ) ) {
			return b;
		}
		if( implicitly_convertible( b, a ) ) {
			return a;
		}
		return nullptr;
	}

	/// Owns one type node for each distinct type, so that types can be compared
	/// by address
	struct type_registry {
		daw::vector<ast::ASTNodeExpressionTypeNamePtr> types{ };

		[[nodiscard]] TypePtr get( daw::string_view name, unsigned rank = 0 ) {
			for( auto const &t : types ) {
				if( t->identifier == name and t->rank == rank ) {
					return t.get( );
				}
			}
			types.push_back(
			  daw::make_unique<ast::ASTNodeExpressionTypeName>( name, rank ) );
			return types.back( ).get( );
		}
	};
} // namespace daw::basically::check
