// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <optional>

#include "ast_node.h"
#include "ast_node_block.h"
#include "ast_node_expression.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeStatementIfElseEndIf : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementIfElseEndIf;
		}

		ASTNodeExpressionPtr condition;
		ASTNodeBlockPtr true_block;
		ASTNodeBlockPtr false_block{ };
		/// Set by the checking pass when the condition depends only on types, such
		/// as x IS Int32.  Only the branch taken is checked and has code
		std::optional<bool> static_condition{ };
		/// For IF e IS T, where e is an Any: the CATCH that declares e, and T,
		/// which e has in the true branch
		ASTNode const *any_variable = nullptr;
		ASTNodeExpressionTypeName const *narrowed = nullptr;
		/// For IF v IS V.Alt( x {mutable} ): payload binding in the true branch
		std::string variant_binding_name{ };
		bool variant_binding_mutable = false;
		ASTNodeExpression const *variant_binding_expr = nullptr;
		std::size_t variant_binding_index = 0;
		/// The bound value is an element of a class, so a copy of it is kept
		bool keeps_copy = false;

		explicit constexpr ASTNodeStatementIfElseEndIf(
		  ASTNodeExpressionPtr if_cond, ASTNodeBlockPtr if_true ) noexcept
		  : ASTNode( NodeKind::StatementIfElseEndIf )
		  , condition( std::move( if_cond ) )
		  , true_block( std::move( if_true ) ) {}

		explicit constexpr ASTNodeStatementIfElseEndIf(
		  ASTNodeExpressionPtr if_cond, ASTNodeBlockPtr if_true,
		  ASTNodeBlockPtr if_false ) noexcept
		  : ASTNode( NodeKind::StatementIfElseEndIf )
		  , condition( std::move( if_cond ) )
		  , true_block( std::move( if_true ) )
		  , false_block( std::move( if_false ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( false_block ) {
				return std::format(
				  R"({{"type":"if statement","condition":{},"if_true":{},"else":{}}})",
				  ast::to_json( condition ),
				  ast::to_json( true_block ),
				  ast::to_json( false_block ) );
			}
			return std::format(
			  R"({{"type":"if statement","condition":{},"if_true":{}}})",
			  ast::to_json( condition ),
			  ast::to_json( true_block ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeStatementIfElseEndIf>(
			  clone_node( condition ),
			  clone_node( true_block ),
			  clone_node( false_block ) );
		}
	};
	using ASTNodeStatementIfElseEndIfPtr =
	  daw::unique_ptr<ASTNodeStatementIfElseEndIf>;
} // namespace daw::basically::ast
