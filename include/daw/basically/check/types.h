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

	/// What the compiler knows about a type.  String and Char are classes in the
	/// prelude.  The reflection types come later
	enum class TypeKind {
		Boolean,
		SignedInteger,
		UnsignedInteger,
		Float,
		Byte,
		Char8,
		CodePoint,
		/// An opaque pointer to something foreign code owns, such as a FILE*.
		/// It is unsafe: only UNSAFE functions can use it
		Handle,
		Array,
		Class,
		/// Any type: the error a CATCH without a type catches.  It is the error
		/// with its type, and is only the type of a CATCH variable
		Any
	};

	struct type_info {
		TypeKind kind;
		/// Width in bits of a numeric, Byte, Char8 or CodePoint type, otherwise 0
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
		  { "Byte", { TypeKind::Byte, 8 } },
		  { "Char8", { TypeKind::Char8, 8 } },
		  { "CodePoint", { TypeKind::CodePoint, 32 } },
		  { "Handle", { TypeKind::Handle, 64 } },
		  { "Any", { TypeKind::Any, 0 } } };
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
		if( t->class_decl ) {
			return { TypeKind::Class, 0 };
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
		case TypeKind::Byte:
		case TypeKind::Char8:
		case TypeKind::CodePoint:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::Class:
		case TypeKind::Any:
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

	[[nodiscard]] inline bool is_handle( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Handle;
	}

	[[nodiscard]] inline bool is_boolean( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Boolean;
	}

	/// The text units: Char8, a UTF-8 code unit, and CodePoint, a Unicode
	/// scalar value.  They compare, but have no arithmetic
	[[nodiscard]] inline bool is_text_unit( TypePtr t ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::Char8:
		case TypeKind::CodePoint:
			return true;
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::Class:
		case TypeKind::Any:
			return false;
		}
		return false;
	}

	/// The conversions AS makes without a declaration: between numeric types,
	/// between a text unit and an integer, and between Byte and the other 8 bit
	/// types.  Each is checked: a value that does not fit is a precondition
	/// violation
	[[nodiscard]] inline bool builtin_conversion( TypePtr from, TypePtr to ) {
		if( from == to ) {
			return true;
		}
		if( is_numeric( from ) and is_numeric( to ) ) {
			return true;
		}
		if( ( is_text_unit( from ) and is_integer( to ) ) or
		    ( is_integer( from ) and is_text_unit( to ) ) ) {
			return true;
		}
		auto const f = get_type_info( from );
		auto const t = get_type_info( to );
		auto const byte_partner = []( type_info i ) {
			return i.bits == 8 and ( i.kind == TypeKind::SignedInteger or
			                         i.kind == TypeKind::UnsignedInteger or
			                         i.kind == TypeKind::Char8 );
		};
		return ( f.kind == TypeKind::Byte and byte_partner( t ) ) or
		       ( t.kind == TypeKind::Byte and byte_partner( f ) );
	}

	/// Types whose values are held in memory and passed by pointer
	[[nodiscard]] inline bool is_aggregate( TypePtr t ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::Array:
			return true;
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Char8:
		case TypeKind::CodePoint:
		case TypeKind::Handle:
		case TypeKind::Class:
		case TypeKind::Any:
			return false;
		}
		return false;
	}

	[[nodiscard]] inline bool is_class( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Class;
	}

	[[nodiscard]] inline bool is_array( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Array;
	}

	/// Types whose values are objects in memory, made, copied and destroyed by
	/// functions the compiler generates: classes and arrays.  They are built in
	/// place, passed by pointer and returned in storage the caller passes
	[[nodiscard]] inline bool is_object( TypePtr t ) {
		return is_class( t ) or is_array( t );
	}

	/// Types whose values are passed as a pointer to the value: arrays and
	/// classes
	[[nodiscard]] inline bool passed_by_pointer( TypePtr t ) {
		return is_aggregate( t ) or is_class( t );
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
		case TypeKind::Byte:
		case TypeKind::Char8:
		case TypeKind::CodePoint:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::Class:
		case TypeKind::Any:
			// Different classes do not convert; the same class is the identity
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
			if( rank > 0 ) {
				// The element type is interned too, so element_of can find it
				(void)get( name, 0 );
			}
			for( auto const &t : types ) {
				if( t->identifier == name and t->rank == rank ) {
					return t.get( );
				}
			}
			types.push_back(
			  daw::make_unique<ast::ASTNodeExpressionTypeName>( name, rank ) );
			return types.back( ).get( );
		}

		/// A type that has been interned
		[[nodiscard]] TypePtr find( daw::string_view name, unsigned rank = 0 ) const {
			for( auto const &t : types ) {
				if( t->identifier == name and t->rank == rank ) {
					return t.get( );
				}
			}
			impl::do_error( "Unknown type " + static_cast<std::string>( name ) );
		}

		/// The element type of an array type
		[[nodiscard]] TypePtr element_of( TypePtr array ) const {
			daw_fail_if( array->rank == 0, "Expected an array type" );
			for( auto const &t : types ) {
				if( t->rank == 0 and t->identifier == array->identifier ) {
					return t.get( );
				}
			}
			impl::do_error( "Unknown element type " + array->identifier );
		}

		/// Interns the type of a class
		[[nodiscard]] TypePtr get_class( ast::ASTNodeStatementClass const &decl,
		                                 daw::string_view name ) {
			types.push_back( daw::make_unique<ast::ASTNodeExpressionTypeName>( name ) );
			types.back( )->class_decl = &decl;
			return types.back( ).get( );
		}
	};
} // namespace daw::basically::check
