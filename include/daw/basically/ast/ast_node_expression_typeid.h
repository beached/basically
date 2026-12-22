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

	struct ASTNodeExpressionTypeId : ASTNodeExpression {

		explicit constexpr ASTNodeExpressionTypeId( ) = default;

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
		/// A type that a reflection query gives, std.refl.typeof( x ) or
		/// std.refl.elementtype( T ), or null for a named type
		ASTNodeExpressionPtr computed{ };
		/// For a fixed array, Type[const 3, 4], the size of each dimension as
		/// written, which the checking pass works out
		daw::vector<ASTNodeExpressionPtr> extent_exprs{ };
		/// For a fixed array, the size of each dimension.  The checking pass's
		/// interned type of a fixed array has these, and a rank of 0
		std::vector<std::int64_t> extents{ };

		explicit constexpr ASTNodeExpressionTypeName( daw::string_view ident,
		                                              unsigned array_rank = 0 )
		  : identifier( ident )
		  , rank( array_rank ) {}

		[[nodiscard]] constexpr daw::string_view
		type_identifier( ) const noexcept override {
			return identifier;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"type name","name":"{}","rank":{}}})",
			                    identifier, rank );
		}

		/// In pack_expansion.cpp, as a FOREACH over std.refl.members replaces
		/// std.refl.typeof( m )
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		/// The name as written in source, e.g. Int32[,] or Int32[const 3, 4]
		[[nodiscard]] std::string display_name( ) const {
			auto result = identifier;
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
} // namespace daw::basically::ast
