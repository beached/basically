// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast/ast_node_expression_typeid.h"
#include "daw/basically/ast/ast_node_statement_enum.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <iterator>
#include <string>
#include <string_view>
#include <unordered_map>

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
		/// One of an ENUM's values, held as an integer
		Enum,
		/// An opaque pointer to something foreign code owns, such as a FILE*.
		/// It is unsafe: only UNSAFE functions can use it
		Handle,
		Array,
		/// An array whose size is part of its type, Type[const 3, 4].  Its
		/// elements are held in place, with no heap storage
		FixedArray,
		Class,
		/// Any type: the error a CATCH without a type catches.  It is the error
		/// with its type, and is only the type of a CATCH variable
		Any,
		/// A SIMD vector: lanes of a number type, or of Booleans for a mask, such
		/// as Float32x4 or Booleanx4
		Vector
	};

	struct type_info {
		TypeKind kind;
		/// Width in bits of a numeric, Byte, Char8 or CodePoint type, or of a
		/// vector's element, otherwise 0
		unsigned bits = 0;
		/// For a vector: how many lanes it has, and the kind of its element.  For
		/// an ENUM, the element is the kind of the integer that holds it
		unsigned lanes = 0;
		TypeKind element = TypeKind::Boolean;
	};

	/// Where the vector types are: std.simd.Float32x4
	inline constexpr std::string_view vector_namespace = "std.simd.";

	/// A vector type's name: its element's name and its number of lanes, such
	/// as Float32 and 4 for std.simd.Float32x4.  The element is a number type up
	/// to 64 bits, or Boolean for a mask.  The lanes are a power of two, at least
	/// 2, and a number vector is at most 512 bits
	[[nodiscard]] inline bool vector_parts( std::string_view name,
	                                        std::string_view &element,
	                                        unsigned &lanes ) {
		if( not name.starts_with( vector_namespace ) ) {
			return false;
		}
		name.remove_prefix( vector_namespace.size( ) );
		auto const x = name.rfind( 'x' );
		if( x == std::string_view::npos or x == 0 or x + 1 == name.size( ) ) {
			return false;
		}
		element = name.substr( 0, x );
		lanes = 0;
		for( auto c : name.substr( x + 1 ) ) {
			if( c < '0' or c > '9' or lanes > 1000 ) {
				return false;
			}
			lanes = lanes * 10U + static_cast<unsigned>( c - '0' );
		}
		if( lanes < 2 or ( lanes & ( lanes - 1U ) ) != 0 ) {
			return false;
		}
		static constexpr std::string_view numbers[] = { "Int8",
		                                                "Int16",
		                                                "Int32",
		                                                "Int64",
		                                                "UInt8",
		                                                "UInt16",
		                                                "UInt32",
		                                                "UInt64",
		                                                "Float32",
		                                                "Float64" };
		static constexpr unsigned widths[] = {
		  8, 16, 32, 64, 8, 16, 32, 64, 32, 64 };
		if( element == "Boolean" ) {
			return lanes <= 64;
		}
		for( std::size_t n = 0; n < std::size( numbers ); ++n ) {
			if( element == numbers[n] ) {
				return widths[n] * lanes <= 512;
			}
		}
		return false;
	}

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
		  { "std.Any", { TypeKind::Any, 0 } } };
		for( auto const &e : entries ) {
			if( e.name == name ) {
				result = e.info;
				return true;
			}
		}
		auto element = std::string_view( );
		auto lanes = 0U;
		if( vector_parts(
		      std::string_view( name.data( ), name.size( ) ), element, lanes ) ) {
			auto lane = type_info{ TypeKind::Boolean, 0 };
			(void)builtin_type_info(
			  daw::string_view( element.data( ), element.size( ) ), lane );
			result = type_info{ TypeKind::Vector, lane.bits, lanes, lane.kind };
			return true;
		}
		return false;
	}

	/// Information about an interned type
	[[nodiscard]] inline type_info get_type_info( TypePtr t ) {
		daw_fail_if( not t, "Unexpected null type" );
		if( t->cached_info_valid ) {
			return { static_cast<TypeKind>( t->cached_info_kind ),
			         t->cached_info_bits,
			         t->cached_info_lanes,
			         static_cast<TypeKind>( t->cached_info_element ) };
		}
		auto store = [&]( type_info info ) {
			t->cached_info_kind = static_cast<std::uint8_t>( info.kind );
			t->cached_info_bits = static_cast<std::uint16_t>( info.bits );
			t->cached_info_lanes = static_cast<std::uint16_t>( info.lanes );
			t->cached_info_element = static_cast<std::uint8_t>( info.element );
			t->cached_info_valid = 1;
			return info;
		};
		if( not t->extents.empty( ) ) {
			return store( { TypeKind::FixedArray, 0 } );
		}
		if( t->rank > 0 ) {
			return store( { TypeKind::Array, 0 } );
		}
		if( t->class_decl ) {
			return store( { TypeKind::Class, 0 } );
		}
		if( t->enum_decl ) {
			auto held = type_info{ TypeKind::SignedInteger, 0 };
			daw_fail_if( not builtin_type_info( t->enum_decl->underlying, held ),
			             "Unknown type " + t->enum_decl->underlying );
			return store( { TypeKind::Enum, held.bits, 0, held.kind } );
		}
		if( t->is_signature ) {
			// What std.Function is given, which no value has
			return store( { TypeKind::Boolean, 1 } );
		}
		auto result = type_info{ TypeKind::Boolean, 0 };
		daw_fail_if( not builtin_type_info( t->identifier, result ),
		             "Unknown type " + t->identifier );
		return store( result );
	}

	[[nodiscard]] inline bool is_vector( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Vector;
	}

	/// The kind of a value, or of each lane of a vector
	[[nodiscard]] inline TypeKind lane_kind( TypePtr t ) {
		auto const info = get_type_info( t );
		return info.kind == TypeKind::Vector ? info.element : info.kind;
	}

	/// Whether a value, or each lane of a vector, is a floating point number
	[[nodiscard]] inline bool lane_is_float( TypePtr t ) {
		return lane_kind( t ) == TypeKind::Float;
	}

	/// Whether a value, each lane of a vector, or the integer that holds an
	/// ENUM, is a signed integer
	[[nodiscard]] inline bool lane_is_signed( TypePtr t ) {
		auto const info = get_type_info( t );
		return ( info.kind == TypeKind::Enum ? info.element : lane_kind( t ) ) ==
		       TypeKind::SignedInteger;
	}

	[[nodiscard]] inline bool lane_is_integer( TypePtr t ) {
		return lane_kind( t ) == TypeKind::SignedInteger or
		       lane_kind( t ) == TypeKind::UnsignedInteger;
	}

	/// The name of a vector's element type, such as Float32 for Float32x4
	[[nodiscard]] inline std::string vector_element_name( TypePtr t ) {
		auto element = std::string_view( );
		auto lanes = 0U;
		(void)vector_parts( std::string_view( t->identifier ), element, lanes );
		return std::string( element );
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
		case TypeKind::Enum:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::FixedArray:
		case TypeKind::Class:
		case TypeKind::Any:
		case TypeKind::Vector:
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

	[[nodiscard]] inline bool is_enum( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::Enum;
	}

	/// The text units: Char8, a UTF-8 code unit, and CodePoint, a Unicode
	/// scalar value.  They compare, but have no arithmetic
	[[nodiscard]] inline bool is_text_unit( TypePtr t ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::Char8:
		case TypeKind::CodePoint:
			return true;
		case TypeKind::Enum:
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::FixedArray:
		case TypeKind::Class:
		case TypeKind::Any:
		case TypeKind::Vector:
			return false;
		}
		return false;
	}

	/// The conversions AS makes without a declaration: between numeric types,
	/// between a text unit or an ENUM and an integer, and between Byte and the
	/// other 8 bit types.  Each is checked: a value that does not fit is a
	/// precondition violation
	[[nodiscard]] inline bool builtin_conversion( TypePtr from, TypePtr to ) {
		if( from == to ) {
			return true;
		}
		if( is_numeric( from ) and is_numeric( to ) ) {
			return true;
		}
		if( is_vector( from ) and is_vector( to ) ) {
			// Lane by lane, between number vectors with the same number of lanes
			auto const f = get_type_info( from );
			auto const t = get_type_info( to );
			return f.lanes == t.lanes and f.element != TypeKind::Boolean and
			       t.element != TypeKind::Boolean;
		}
		if( ( is_text_unit( from ) and is_integer( to ) ) or
		    ( is_integer( from ) and is_text_unit( to ) ) ) {
			return true;
		}
		if( ( is_enum( from ) and is_integer( to ) ) or
		    ( is_integer( from ) and is_enum( to ) ) ) {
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
		case TypeKind::FixedArray:
			return true;
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Char8:
		case TypeKind::CodePoint:
		case TypeKind::Enum:
		case TypeKind::Handle:
		case TypeKind::Class:
		case TypeKind::Any:
		case TypeKind::Vector:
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

	/// An array whose size is part of its type, Type[const 3, 4]
	[[nodiscard]] inline bool is_fixed_array( TypePtr t ) {
		return get_type_info( t ).kind == TypeKind::FixedArray;
	}

	/// The number of elements of a fixed array: its sizes multiplied
	[[nodiscard]] inline std::int64_t fixed_count( TypePtr t ) {
		auto result = std::int64_t{ 1 };
		for( auto const e : t->extents ) {
			result *= e;
		}
		return result;
	}

	/// Types whose values are objects in memory, made, copied and destroyed by
	/// functions the compiler generates: classes and arrays.  They are built in
	/// place, passed by pointer and returned in storage the caller passes
	[[nodiscard]] inline bool is_object( TypePtr t ) {
		return is_class( t ) or is_array( t ) or is_fixed_array( t );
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
		if( t.kind == TypeKind::Vector and f.kind != TypeKind::Vector ) {
			// A value is copied into every lane of a vector its type widens to
			bool const numeric = f.kind == TypeKind::SignedInteger or
			                     f.kind == TypeKind::UnsignedInteger or
			                     f.kind == TypeKind::Float;
			return f.kind == t.element and ( not numeric or f.bits <= t.bits );
		}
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
		case TypeKind::Enum:
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::FixedArray:
		case TypeKind::Class:
		case TypeKind::Any:
			// Different classes do not convert; the same class is the identity
			return false;
		case TypeKind::Vector:
			// Only a vector's own type, which is the identity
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
		struct key_type {
			std::string_view name;
			unsigned rank;
			bool operator==( key_type const & ) const = default;
		};
		struct key_hash {
			std::size_t operator( )( key_type const &k ) const noexcept {
				auto h = std::hash<std::string_view>{ }( k.name );
				h ^= static_cast<std::size_t>( k.rank ) + 0x9e3779b97f4a7c15ULL +
				     ( h << 6U ) + ( h >> 2U );
				return h;
			}
		};
		struct sv_hash {
			using is_transparent = void;
			std::size_t operator( )( std::string_view s ) const noexcept {
				return std::hash<std::string_view>{ }( s );
			}
		};
		struct sv_eq {
			using is_transparent = void;
			bool operator( )( std::string_view a,
			                  std::string_view b ) const noexcept {
				return a == b;
			}
		};

		daw::vector<ast::ASTNodeExpressionTypeNamePtr> types{ };
		/// (identifier, rank) -> TypePtr for non-fixed-array types
		std::unordered_map<key_type, TypePtr, key_hash> by_name_rank{ };
		/// display_name() -> TypePtr for array and fixed-array types
		std::unordered_map<std::string, TypePtr, sv_hash, sv_eq> by_array_name{ };

		void index_node( ast::ASTNodeExpressionTypeName const *t ) {
			if( t->extents.empty( ) ) {
				by_name_rank.try_emplace(
				  key_type{ std::string_view( t->identifier ), t->rank }, t );
			}
			if( t->rank > 0 or not t->extents.empty( ) ) {
				by_array_name.try_emplace( t->display_name( ), t );
			}
		}

		TypePtr add( ast::ASTNodeExpressionTypeNamePtr node ) {
			types.push_back( std::move( node ) );
			auto *ptr = types.back( ).get( );
			index_node( ptr );
			return ptr;
		}

		template<typename Dropped>
		void drop_by_identifier( std::string_view name, Dropped &dropped ) {
			auto kept = daw::vector<ast::ASTNodeExpressionTypeNamePtr>( );
			kept.reserve( types.size( ) );
			by_name_rank.clear( );
			by_array_name.clear( );
			for( auto &x : types ) {
				if( x->identifier == name ) {
					dropped.push_back( std::move( x ) );
				} else {
					index_node( x.get( ) );
					kept.push_back( std::move( x ) );
				}
			}
			types = std::move( kept );
		}

		/// The type an array of arrays has as its identifier, such as Int32[] or
		/// Int32[const 3], when it has been interned, or null
		[[nodiscard]] TypePtr find_array( daw::string_view name ) const {
			if( name.empty( ) or name.back( ) != ']' ) {
				return nullptr;
			}
			auto const sv = std::string_view( name.data( ), name.size( ) );
			if( auto const it = by_array_name.find( sv );
			    it != by_array_name.end( ) ) {
				return it->second;
			}
			impl::do_error( "Unknown type " + static_cast<std::string>( name ) );
		}

		/// name can be that of an array type which was interned before
		[[nodiscard]] TypePtr get( daw::string_view name, unsigned rank = 0 ) {
			if( auto const array = rank == 0 ? find_array( name ) : nullptr; array ) {
				return array;
			}
			TypePtr elem = nullptr;
			if( rank > 0 ) {
				// The element type is interned too, so element_of can find it
				elem = get( name, 0 );
			}
			auto const sv = std::string_view( name.data( ), name.size( ) );
			if( auto const it = by_name_rank.find( key_type{ sv, rank } );
			    it != by_name_rank.end( ) ) {
				return it->second;
			}
			auto node =
			  daw::make_unique<ast::ASTNodeExpressionTypeName>( name, rank );
			node->cached_element_type = elem;
			return add( std::move( node ) );
		}

		/// A type that has been interned
		[[nodiscard]] TypePtr find( daw::string_view name,
		                            unsigned rank = 0 ) const {
			if( auto const array = rank == 0 ? find_array( name ) : nullptr; array ) {
				return array;
			}
			auto const sv = std::string_view( name.data( ), name.size( ) );
			if( auto const it = by_name_rank.find( key_type{ sv, rank } );
			    it != by_name_rank.end( ) ) {
				return it->second;
			}
			impl::do_error( "Unknown type " + static_cast<std::string>( name ) );
		}

		/// The fixed array type name[const extents...].  Its element type has
		/// to be interned already
		[[nodiscard]] TypePtr
		get_fixed( daw::string_view name,
		           std::vector<std::int64_t> const &extents ) {
			auto key = std::string( name.data( ), name.size( ) );
			key += "[const ";
			for( std::size_t n = 0; n < extents.size( ); ++n ) {
				if( n > 0 ) {
					key += ", ";
				}
				key += std::to_string( extents[n] );
			}
			key += ']';
			if( auto const it = by_array_name.find( key );
			    it != by_array_name.end( ) ) {
				return it->second;
			}
			auto result =
			  daw::make_unique<ast::ASTNodeExpressionTypeName>( name, 0U );
			result->extents = extents;
			auto *ptr = result.get( );
			types.push_back( std::move( result ) );
			by_array_name.try_emplace( std::move( key ), ptr );
			return ptr;
		}

		/// Type[] for any type
		[[nodiscard]] TypePtr array_of( TypePtr element ) {
			return get( element->display_name( ), 1 );
		}

		/// What is left of an array type without all of its dimensions
		[[nodiscard]] TypePtr innermost( TypePtr t ) const {
			while( t->rank > 0 or not t->extents.empty( ) ) {
				t = element_of( t );
			}
			return t;
		}

		/// What a type has in place: of a fixed array, its elements
		[[nodiscard]] TypePtr in_place( TypePtr t ) const {
			while( not t->extents.empty( ) ) {
				t = element_of( t );
			}
			return t;
		}

		/// The array of a fixed array's elements: Type[] for Type[const n], and
		/// Type[,] for Type[const n, m]
		[[nodiscard]] TypePtr dynamic_of( TypePtr fixed ) {
			return get( fixed->identifier,
			            static_cast<unsigned>( fixed->extents.size( ) ) );
		}

		/// The element type of an array type
		[[nodiscard]] TypePtr element_of( TypePtr array ) const {
			daw_fail_if( array->rank == 0 and array->extents.empty( ),
			             "Expected an array type" );
			if( array->cached_element_type ) {
				return array->cached_element_type;
			}
			auto const elem = find( array->identifier );
			array->cached_element_type = elem;
			return elem;
		}

		/// Interns the type of a class
		[[nodiscard]] TypePtr get_class( ast::ASTNodeStatementClass const &decl,
		                                 daw::string_view name ) {
			auto node = daw::make_unique<ast::ASTNodeExpressionTypeName>( name );
			node->class_decl = &decl;
			return add( std::move( node ) );
		}

		/// Interns the type of an ENUM
		[[nodiscard]] TypePtr get_enum( ast::ASTNodeStatementEnum const &decl ) {
			auto node = daw::make_unique<ast::ASTNodeExpressionTypeName>( decl.name );
			node->enum_decl = &decl;
			return add( std::move( node ) );
		}
	};
} // namespace daw::basically::check
