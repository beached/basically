// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_block.h"
#include "ast_node_expression.h"
#include "ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	/// CATCH{( variable {AS Type} )}.  No type, or AS Any, catches anything
	struct ASTNodeCatch : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Catch;
		}

		std::string variable{ };
		ASTNodeExpressionTypeNamePtr type{ };
		ASTNodeBlockPtr body{ };
		/// The type it catches, or null when it catches anything.  Set by the
		/// checking pass
		ASTNodeExpressionTypeName const *checked_type = nullptr;
		/// The type of its variable: checked_type, or Any when it catches
		/// anything.  Set by the checking pass
		ASTNodeExpressionTypeName const *variable_type = nullptr;

		explicit ASTNodeCatch( )
		  : ASTNode( NodeKind::Catch ) {}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			if( collecting_names ) {
				collecting_names->declared.insert( variable );
			}
			auto result = daw::make_unique<ASTNodeCatch>( );
			result->variable = variable;
			result->type = clone_node( type );
			result->body = clone_node( body );
			return result;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"catch","variable":"{}","catch type":{},"body":{}}})",
			  variable,
			  ast::to_json( type ),
			  ast::to_json( body ) );
		}
	};
	using ASTNodeCatchPtr = daw::unique_ptr<ASTNodeCatch>;

	/// TRY ... CATCH ... FINALLY ... ENDTRY
	struct ASTNodeStatementTry : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementTry;
		}

		ASTNodeBlockPtr body;
		daw::vector<ASTNodeCatchPtr> catches{ };
		ASTNodeBlockPtr finally_body{ };

		explicit constexpr ASTNodeStatementTry( ASTNodeBlockPtr try_body )
		  : ASTNode( NodeKind::StatementTry )
		  , body( std::move( try_body ) ) {}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementTry>( clone_node( body ) );
			for( auto const &c : catches ) {
				result->catches.push_back( clone_node( c ) );
			}
			result->finally_body = clone_node( finally_body );
			return result;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"try","body":{},"catches":{},"finally":{}}})",
			  ast::to_json( body ),
			  ast::to_json( catches ),
			  ast::to_json( finally_body ) );
		}
	};
	using ASTNodeStatementTryPtr = daw::unique_ptr<ASTNodeStatementTry>;

	/// THROW value, or THROW alone inside a CATCH to rethrow
	struct ASTNodeStatementThrow : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementThrow;
		}

		ASTNodeExpressionPtr value{ };
		/// For THROW without a value, the CATCH whose error it throws again.  Set
		/// by the checking pass
		ASTNodeCatch const *rethrows = nullptr;

		explicit constexpr ASTNodeStatementThrow( ASTNodeExpressionPtr expr )
		  : ASTNode( NodeKind::StatementThrow )
		  , value( std::move( expr ) ) {}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementThrow>( clone_node( value ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"throw","value":{}}})",
			                    ast::to_json( value ) );
		}
	};
	using ASTNodeStatementThrowPtr = daw::unique_ptr<ASTNodeStatementThrow>;
} // namespace daw::basically::ast
