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
#include <daw/vector.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementVar;
	struct ASTNodeStatementFunctionUser;

	/// expression[index{, index...}].  Also creates arrays, e.g. Int32[10];
	/// which one it is is decided by name resolution
	struct ASTNodeExpressionIndex : ASTNodeExpression {
		ASTNodeExpressionPtr target;
		daw::vector<ASTNodeExpressionPtr> indices;

		explicit constexpr ASTNodeExpressionIndex(
		  ASTNodeExpressionPtr target_expr,
		  daw::vector<ASTNodeExpressionPtr> index_exprs )
		  : target( std::move( target_expr ) )
		  , indices( std::move( index_exprs ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"index","target":{},"indices":{}}})",
			                    ast::to_json( target ), ast::to_json( indices ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionIndexPtr = daw::unique_ptr<ASTNodeExpressionIndex>;

	/// object.member
	struct ASTNodeExpressionMemberAccess : ASTNodeExpression {
		ASTNodeExpressionPtr object;
		std::string member;
		/// The member variable, set by the checking pass
		ASTNodeStatementVar const *declaration = nullptr;

		explicit constexpr ASTNodeExpressionMemberAccess(
		  ASTNodeExpressionPtr obj, daw::string_view member_name )
		  : object( std::move( obj ) )
		  , member( member_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"member access","object":{},"member":"{}"}})",
			  ast::to_json( object ), member );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionMemberAccess>( clone_node( object ),
			                                                        member );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionMemberAccessPtr =
	  daw::unique_ptr<ASTNodeExpressionMemberAccess>;

	/// object.method( params )
	struct ASTNodeExpressionMethodCall : ASTNodeExpression {
		ASTNodeExpressionPtr object;
		std::string method;
		daw::vector<ASTNodeExpressionPtr> params;
		/// The member function this calls, set by the checking pass
		ASTNodeStatementFunctionUser const *target = nullptr;

		explicit constexpr ASTNodeExpressionMethodCall(
		  ASTNodeExpressionPtr obj, daw::string_view method_name,
		  daw::vector<ASTNodeExpressionPtr> args )
		  : object( std::move( obj ) )
		  , method( method_name )
		  , params( std::move( args ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"method call","object":{},"method":"{}","params":{}}})",
			  ast::to_json( object ), method, ast::to_json( params ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto args = daw::vector<ASTNodeExpressionPtr>( );
			for( auto const &p : params ) {
				args.push_back( clone_node( p ) );
			}
			return daw::make_unique<ASTNodeExpressionMethodCall>( clone_node( object ),
			                                                      method, std::move( args ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionMethodCallPtr =
	  daw::unique_ptr<ASTNodeExpressionMethodCall>;

	/// A call of an expression that is not a plain name, e.g. Int32[10](7)
	struct ASTNodeExpressionCall : ASTNodeExpression {
		ASTNodeExpressionPtr callee;
		daw::vector<ASTNodeExpressionPtr> params;

		explicit constexpr ASTNodeExpressionCall(
		  ASTNodeExpressionPtr callee_expr, daw::vector<ASTNodeExpressionPtr> args )
		  : callee( std::move( callee_expr ) )
		  , params( std::move( args ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"call","callee":{},"params":{}}})",
			                    ast::to_json( callee ), ast::to_json( params ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionCallPtr = daw::unique_ptr<ASTNodeExpressionCall>;

	/// {element, element...}
	struct ASTNodeExpressionArrayLiteral : ASTNodeExpression {
		daw::vector<ASTNodeExpressionPtr> elements;

		explicit constexpr ASTNodeExpressionArrayLiteral(
		  daw::vector<ASTNodeExpressionPtr> elems )
		  : elements( std::move( elems ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"array literal","elements":{}}})",
			                    ast::to_json( elements ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			auto result = IsConstant::Yes;
			for( auto const &e : elements ) {
				result = result and e->is_constant( );
			}
			return result;
		}
	};
	using ASTNodeExpressionArrayLiteralPtr =
	  daw::unique_ptr<ASTNodeExpressionArrayLiteral>;
} // namespace daw::basically::ast
