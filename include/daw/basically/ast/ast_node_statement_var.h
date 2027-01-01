// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_access.h"
#include "ast_node_expression.h"
#include "ast_node_expression_typeid.h"
#include "ast_node_identifier.h"

#include <daw/daw_formatters.h>
#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <cstdint>
#include <format>

namespace daw::basically::ast {
	/// VAR ident = expression, or VAR ident AS Type
	struct ASTNodeStatementVar : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementVar;
		}

		ASTNodeIdentifierPtr identifier;
		ASTNodeExpressionPtr rhs{ };
		ASTNodeExpressionTypeNamePtr type{ };
		ASTNodeExpressionPtr alignment{ };
		std::uint64_t requested_alignment = 0;
		Access access = Access::Default;
		/// A CACHE VAR member: a function that does not otherwise change its
		/// object may change it, as it only remembers what can be worked out again
		bool is_cache = false;
		/// A READONLY VAR: cannot be mutated after initialization (for class
		/// members, constructors of the class may still assign to it on self)
		bool is_readonly = false;
		/// A FOR loop counter: may be mutated by the loop's own step assignment
		/// even when is_readonly is true
		bool is_loop_counter = false;
		/// True for a unit alternative (no payload type) in a VARIANT declaration
		bool is_unit_alternative = false;
		/// VAR x AS ...Ts, a member for each type of the class's pack
		bool is_pack = false;
		/// For a member line in a CUSTOMIZE block, MEMBER x, the member
		/// that it names, set by the checking pass
		ASTNodeStatementVar const *refers_to = nullptr;
		/// The variable's type, set by the checking pass
		ASTNodeExpressionTypeName const *checked_type = nullptr;
		/// Compile-time @expr annotations on this member variable
		daw::vector<ASTNodeExpressionPtr> annotations{ };

		explicit constexpr ASTNodeStatementVar(
		  ASTNodeIdentifierPtr ident, ASTNodeExpressionPtr rhs_expression )
		  : ASTNode( NodeKind::StatementVar )
		  , identifier( std::move( ident ) )
		  , rhs( std::move( rhs_expression ) ) {}

		explicit constexpr ASTNodeStatementVar( ASTNodeIdentifierPtr ident,
		                                        ASTNodeExpressionTypeNamePtr t )
		  : ASTNode( NodeKind::StatementVar )
		  , identifier( std::move( ident ) )
		  , type( std::move( t ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( alignment ) {
				return std::format(
				  R"({{"type":"var statement","identifier":{},"access":"{}","cache":{},"readonly":{},"as":{},"rhs":{},"alignment":{}}})",
				  ast::to_json( identifier ),
				  to_string( access ),
				  is_cache,
				  is_readonly,
				  ast::to_json( type ),
				  ast::to_json( rhs ),
				  ast::to_json( alignment ) );
			}
			return std::format(
			  R"({{"type":"var statement","identifier":{},"access":"{}","cache":{},"readonly":{},"as":{},"rhs":{}}})",
			  ast::to_json( identifier ),
			  to_string( access ),
			  is_cache,
			  is_readonly,
			  ast::to_json( type ),
			  ast::to_json( rhs ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			if( collecting_names ) {
				collecting_names->declared.insert( identifier->identifier_name );
			}
			auto result = daw::make_unique<ASTNodeStatementVar>(
			  clone_node( identifier ), clone_node( rhs ) );
			result->type = clone_node( type );
			result->alignment = clone_node( alignment );
			result->access = access;
			result->is_cache = is_cache;
			result->is_readonly = is_readonly;
			result->is_loop_counter = is_loop_counter;
			result->is_unit_alternative = is_unit_alternative;
			result->is_pack = is_pack;
			for( auto const &a : annotations ) {
				result->annotations.push_back( clone_node( a ) );
			}
			return result;
		}
	};

	using ASTNodeStatementVarPtr = daw::unique_ptr<ASTNodeStatementVar>;
} // namespace daw::basically::ast
