// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <utility>
#include <vector>

namespace daw::basically::ast {
	/// One of the values of an ENUM
	struct enumerator {
		std::string name;
		/// The number given to it with =, or null for one more than the last
		ASTNodeExpressionPtr value{ };
		std::uint32_t line = 0;
		/// Its number, set by the checking pass
		__int128 number = 0;
		/// Compile-time @expr annotations on this enumerator
		daw::vector<ASTNodeExpressionPtr> annotations{ };
	};

	/// ENUM name {AS Type}, a name for each value, ENDENUM.  Each name is also a
	/// CONST at the top level, called Enum.name
	struct ASTNodeStatementEnum : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementEnum;
		}

		std::string name;
		/// The integer type that holds it
		std::string underlying = "Int32";
		std::vector<enumerator> values{ };
		/// Whether the checking pass has set the numbers, or is setting them
		bool is_numbered = false;
		bool is_numbering = false;
		/// EXPORT: explicitly exported in generated C headers
		bool is_exported = false;
		/// Compile-time @expr annotations on this enum
		daw::vector<ASTNodeExpressionPtr> annotations{ };

		explicit ASTNodeStatementEnum( daw::string_view enum_name )
		  : ASTNode( NodeKind::StatementEnum )
		  , name( enum_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			auto names = std::string( );
			for( auto const &v : values ) {
				names += std::format( R"({}{{"name":"{}","value":{}}})",
				                      names.empty( ) ? "" : ",",
				                      v.name,
				                      v.value ? ast::to_json( v.value )
				                              : std::string( "null" ) );
			}
			return std::format(
			  R"({{"type":"enum","identifier":"{}","underlying":"{}","values":[{}]}})",
			  name,
			  underlying,
			  names );
		}

		/// An ENUM has no code of its own
		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state & ) const override {
			return nullptr;
		}
	};
	using ASTNodeStatementEnumPtr = daw::unique_ptr<ASTNodeStatementEnum>;

	/// A value of an ENUM: what the CONST Enum.name is
	struct ASTNodeExpressionValueEnum : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ValueEnum;
		}

		std::string enum_name;
		/// Which of the ENUM's values it is, in the order they are declared
		std::size_t index;
		/// Set by the checking pass
		ASTNodeStatementEnum const *decl = nullptr;

		explicit ASTNodeExpressionValueEnum( std::string name, std::size_t which )
		  : ASTNodeExpression( NodeKind::ValueEnum )
		  , enum_name( std::move( name ) )
		  , index( which ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"enum value","enum":"{}","index":{}}})", enum_name, index );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionValueEnum>( enum_name, index );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::Yes;
		}
	};
} // namespace daw::basically::ast
