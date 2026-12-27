// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_access.h"
#include "ast_node.h"
#include "ast_node_expression.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	/// CONST name = expression
	struct ASTNodeStatementConst : ASTNode {
		std::string name;
		ASTNodeExpressionPtr value;
		/// For a CONST declared in a CLASS: the class's name, and whether it is
		/// PRIVATE to it.  Its name is then Class.name
		std::string owner{ };
		Access access = Access::Default;
		/// EXPORT: explicitly exported in generated C headers
		bool is_exported = false;
		/// Optional ALIGN(N) on a CONST declaration
		ASTNodeExpressionPtr alignment{ };
		std::uint64_t requested_alignment = 0;

		explicit constexpr ASTNodeStatementConst( daw::string_view const_name,
		                                          ASTNodeExpressionPtr expr )
		  : name( const_name )
		  , value( std::move( expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"const","name":"{}","value":{}}})", name,
			                    ast::to_json( value ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementConst>( name, clone_node( value ) );
			result->owner = owner;
			result->access = access;
			result->is_exported = is_exported;
			result->alignment = clone_node( alignment );
			return result;
		}

		/// A CONST has no code of its own: its value is made where it is used
		[[nodiscard]] llvm::Value *generate_code( compile::generate_code_state & ) const override {
			return nullptr;
		}
	};
	using ASTNodeStatementConstPtr = daw::unique_ptr<ASTNodeStatementConst>;
} // namespace daw::basically::ast
