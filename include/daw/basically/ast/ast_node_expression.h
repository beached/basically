// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"

#include <daw/daw_unique_ptr.h>

#include <variant>

namespace daw::basically::ast {
	struct ASTNodeExpressionTypeName;

	enum class ASTNodeExpressionType { Value, Operator };
	enum class IsConstant : bool { No = false, Yes = true };
	constexpr IsConstant operator and( IsConstant const &l,
	                                   IsConstant const &r ) noexcept {
		return IsConstant{ static_cast<bool>( l ) and static_cast<bool>( r ) };
	}

	constexpr IsConstant operator not( IsConstant const &l ) noexcept {
		return IsConstant{ not static_cast<bool>( l ) };
	}

	struct ASTNodeExpression : ASTNode {
		/// The type of the expression, set by the checking pass.  Types are
		/// interned, so two expressions have the same type when these are equal
		ASTNodeExpressionTypeName const *checked_type = nullptr;

		explicit constexpr ASTNodeExpression( NodeKind k ) noexcept
		  : ASTNode( k ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind >= NodeKind::ValueInt1 and n->kind <= NodeKind::ValueEnum;
		}

		[[nodiscard]] virtual constexpr ASTNodeExpressionType
		expression_type( ) const noexcept {
			return ASTNodeExpressionType::Value;
		}

		[[nodiscard]] virtual constexpr unsigned precedence( ) const noexcept {
			return std::numeric_limits<unsigned>::max( );
		}

		[[nodiscard]] virtual constexpr IsConstant
		is_constant( ) const noexcept = 0;
	};
	using ASTNodeExpressionPtr = daw::unique_ptr<ASTNodeExpression>;

	struct ASTNodeExpressionBracketed : ASTNodeExpression {
		ASTNodeExpressionPtr expression;

		explicit constexpr ASTNodeExpressionBracketed( ASTNodeExpressionPtr expr )
		  : ASTNodeExpression( NodeKind::Bracketed )
		  , expression( std::move( expr ) ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Bracketed;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"Bracketed expression","expression":{}}})",
			  ast::to_json( expression ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionBracketed>(
			  clone_node( expression ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			if( not expression ) {
				return IsConstant::Yes;
			}
			return expression->is_constant( );
		}
	};

} // namespace daw::basically::ast
