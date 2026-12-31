// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_block.h"
#include "ast_node_expression.h"
#include "ast_node_statement_loop.h"

#include <daw/daw_string_view.h>

#include <exception>
#include <string>

namespace daw::basically::ast {
	struct ASTNodeExpressionTypeName;
	struct ASTNodeStatementFunctionUser;

	/// FOREACH element IN group ... NEXT
	struct ASTNodeStatementLoopForEach : ASTNodeStatementLoop {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementLoopForEach;
		}

		std::string element;
		ASTNodeExpressionPtr group;
		ASTNodeBlockPtr loop_body;
		/// FOREACH READONLY element IN group: element cannot be mutated in the body
		bool is_readonly = false;
		/// Whether the group is a variable, or a member or element of one, that
		/// the loop refers to.  Otherwise it is a value, such as a call's result,
		/// that the loop keeps until it ends.  Set by the checking pass
		bool group_is_variable = false;
		/// The type of element, set by the checking pass
		ASTNodeExpressionTypeName const *element_type = nullptr;
		/// For a group that is a class: its Size(), and the OPERATOR [] and
		/// OPERATOR []= that taking an Int64 give and change its elements.
		/// setter is null when it has none, and the element is then read-only
		ASTNodeStatementFunctionUser const *size_function = nullptr;
		ASTNodeStatementFunctionUser const *getter = nullptr;
		/// For a prelude class whose elements are not all next to each other:
		/// whether index has one.  Those that do not are skipped
		ASTNodeStatementFunctionUser const *has_function = nullptr;
		ASTNodeStatementFunctionUser const *setter = nullptr;

		explicit constexpr ASTNodeStatementLoopForEach(
		  daw::string_view element_name, ASTNodeExpressionPtr group_expr,
		  ASTNodeBlockPtr body )
		  : ASTNodeStatementLoop( NodeKind::StatementLoopForEach )
		  , element( element_name )
		  , group( std::move( group_expr ) )
		  , loop_body( std::move( body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Loop ForEach","element":"{}","group":{},"body":{}}})",
			  element,
			  ast::to_json( group ),
			  ast::to_json( loop_body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// In src/daw/basically/ast/pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;
	};

	using ASTNodeStatementLoopForEachPtr =
	  daw::unique_ptr<ASTNodeStatementLoopForEach>;
} // namespace daw::basically::ast
