// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <cstdint>
#include <string>
#include <vector>

namespace daw::basically::ast {
	struct ASTNodeStatementClass;
	struct ASTNodeStatementEnum;
	struct ASTNodeStatementConst;

	struct ASTNodeExpressionTypeId : ASTNodeExpression {

		explicit constexpr ASTNodeExpressionTypeId( NodeKind k ) noexcept
		  : ASTNodeExpression( k ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind >= NodeKind::TypeName and n->kind <= NodeKind::TypeOf;
		}

		[[nodiscard]] virtual constexpr daw::string_view
		type_identifier( ) const noexcept = 0;

		constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::Yes;
		}
	};
	using ASTNodeExpressionTypeIdPtr = daw::unique_ptr<ASTNodeExpressionTypeId>;

	struct ASTNodeExpressionTypeName : ASTNodeExpressionTypeId {
		std::string identifier;
		/// The number of array dimensions: 0 for a single value, 1 for Type[],
		/// 2 for Type[,]
		unsigned rank = 0;
		/// For the checking pass's interned type of a class, the class
		ASTNodeStatementClass const *class_decl = nullptr;
		/// For the checking pass's interned type of an ENUM, the ENUM
		ASTNodeStatementEnum const *enum_decl = nullptr;
		/// For the checking pass's interned stand-in for a number given to a
		/// generic class, N AS Int64 CONST: a CONST with its value.  The identifier
		/// is its text.  It is only ever what such a name stands for, never a type
		ASTNodeStatementConst const *number = nullptr;
		/// For a type the checking pass writes itself, the interned type it is.
		/// The name is not looked up again, as it can mean something else where
		/// it is written, such as a ( of O ) there when the type is a class O
		ASTNodeExpressionTypeName const *known = nullptr;
		/// For an argument in ( of ... ) that can only be a number, its value
		ASTNodeExpressionPtr value{ };
		/// A type that a reflection query gives, std.refl.typeof( x ) or
		/// std.refl.elementtype( T ), or null for a named type
		ASTNodeExpressionPtr computed{ };
		/// For a type made from a generic class, Name( of Type, ... ), the types.
		/// The checking pass's interned type of one has the whole text as its
		/// identifier instead
		daw::vector<daw::unique_ptr<ASTNodeExpressionTypeName>> type_args{ };
		/// For an array of arrays as written, such as Int32[][], the type of its
		/// elements, Int32[], and then the identifier is empty.  The checking
		/// pass's interned type of one has the element type's whole name as its
		/// identifier instead
		daw::unique_ptr<ASTNodeExpressionTypeName> element{ };
		/// For a type named through a type that is more than a name, such as
		/// Stack( of Int64 ).Element, the type before the dot.  The identifier is
		/// what is after it
		daw::unique_ptr<ASTNodeExpressionTypeName> outer{ };
		/// For a fixed array, Type[const 3, 4], the size of each dimension as
		/// written, which the checking pass works out
		daw::vector<ASTNodeExpressionPtr> extent_exprs{ };
		/// For a fixed array, the size of each dimension.  The checking pass's
		/// interned type of a fixed array has these, and a rank of 0
		std::vector<std::int64_t> extents{ };

		/// For function( Type, ... ) as Type, which is given to std.Function:
		/// its parameters' types, which of them are MUTABLE, and its result's
		bool is_signature = false;
		daw::vector<daw::unique_ptr<ASTNodeExpressionTypeName>> signature_params{ };
		std::vector<bool> signature_mutable{ };
		daw::unique_ptr<ASTNodeExpressionTypeName> signature_result{ };

		/// Cached element type for interned array / fixed-array types
		mutable ASTNodeExpressionTypeName const *cached_element_type = nullptr;
		/// Cached check::type_info fields (populated lazily by get_type_info)
		mutable std::uint8_t cached_info_valid = 0;
		mutable std::uint8_t cached_info_kind = 0;
		mutable std::uint8_t cached_info_element = 0;
		mutable std::uint16_t cached_info_bits = 0;
		mutable std::uint16_t cached_info_lanes = 0;

		/// Where one is used as a value, Stack( of Int64 ).limit, the CONST of
		/// the class that it names, set by the checking pass
		ASTNodeExpressionPtr constant{ };

		explicit constexpr ASTNodeExpressionTypeName( daw::string_view ident,
		                                              unsigned array_rank = 0 )
		  : ASTNodeExpressionTypeId( NodeKind::TypeName )
		  , identifier( ident )
		  , rank( array_rank ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::TypeName;
		}

		[[nodiscard]] constexpr daw::string_view
		type_identifier( ) const noexcept override {
			return identifier;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"type name","name":"{}","rank":{}}})", identifier, rank );
		}

		/// In pack_expansion.cpp, as a FOREACH over std.refl.members replaces
		/// std.refl.typeof( m )
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		/// In generate_code/identifier.cpp.  Only one that names a CONST has code
		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// The name as written in source, e.g. Int32[,] or Int32[const 3, 4]
		[[nodiscard]] std::string display_name( ) const {
			if( is_signature ) {
				auto signature = std::string( "function(" );
				for( std::size_t n = 0; n < signature_params.size( ); ++n ) {
					signature +=
					  ( n == 0 ? " " : ", " ) + signature_params[n]->display_name( );
					signature += signature_mutable[n] ? " mutable" : "";
				}
				signature += " )";
				if( signature_result ) {
					signature += " as " + signature_result->display_name( );
				}
				return signature;
			}
			auto result = value     ? std::string( "..." )
			              : element ? element->display_name( )
			              : outer   ? outer->display_name( ) + "." + identifier
			                        : identifier;
			if( not type_args.empty( ) ) {
				result += "( of ";
				for( std::size_t n = 0; n < type_args.size( ); ++n ) {
					result += ( n == 0 ? "" : ", " ) + type_args[n]->display_name( );
				}
				result += " )";
			}
			if( not extents.empty( ) ) {
				result += "[const ";
				for( std::size_t n = 0; n < extents.size( ); ++n ) {
					result += ( n == 0 ? "" : ", " ) + std::to_string( extents[n] );
				}
				result += ']';
			} else if( not extent_exprs.empty( ) ) {
				result += "[const ...]";
			} else if( rank > 0 ) {
				result += '[';
				result.append( rank - 1, ',' );
				result += ']';
			}
			return result;
		}
	};
	using ASTNodeExpressionTypeNamePtr =
	  daw::unique_ptr<ASTNodeExpressionTypeName>;

	/// An argument for a Type CONST parameter, which is a type, not a value.
	/// The checking pass takes them out of a call's arguments, as only the
	/// function chosen depends on them.  position is where it was among them
	struct TypeArgument {
		std::size_t position = 0;
		ASTNodeExpressionTypeNamePtr type{ };
		ASTNodeExpressionTypeName const *checked = nullptr;
	};

	[[nodiscard]] inline daw::vector<TypeArgument>
	clone_type_arguments( daw::vector<TypeArgument> const &args ) {
		auto result = daw::vector<TypeArgument>( );
		for( auto const &a : args ) {
			result.push_back(
			  TypeArgument{ a.position, clone_node( a.type ), a.checked } );
		}
		return result;
	}
} // namespace daw::basically::ast
