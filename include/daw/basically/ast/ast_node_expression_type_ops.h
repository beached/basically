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
#include "ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementClass;
	struct ASTNodeStatementEnum;
	struct ASTNodeStatementFunctionUser;
	struct ASTNodeStatementVar;

	/// A reflected declaration bound during FOREACH unrolling for annotation
	/// queries
	struct annotation_target {
		ASTNodeStatementClass const *owner_class = nullptr;
		ASTNodeStatementVar const *var_decl = nullptr;
		std::vector<ASTNodeStatementFunctionUser const *> func_decls{ };
		ASTNodeStatementEnum const *enum_decl = nullptr;
		std::size_t enum_index = 0;
		bool bound = false;
	};

	/// expression AS Type, a checked conversion
	struct ASTNodeExpressionConvert : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Convert;
		}

		ASTNodeExpressionPtr expression;
		ASTNodeExpressionTypeNamePtr type;
		/// For a conversion that is not built in, set by the checking pass: the
		/// value's OPERATOR AS Type, or else the constructor of Type that takes
		/// the value
		ASTNodeStatementFunctionUser const *target = nullptr;
		ASTNodeStatementFunctionUser const *constructor = nullptr;
		/// Or a FUNCTION that makes the value from it, such as the text of a
		/// vector
		ASTNodeStatementFunctionUser const *function = nullptr;

		explicit constexpr ASTNodeExpressionConvert(
		  ASTNodeExpressionPtr expr, ASTNodeExpressionTypeNamePtr to_type )
		  : ASTNodeExpression( NodeKind::Convert )
		  , expression( std::move( expr ) )
		  , type( std::move( to_type ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"convert","expression":{},"to":{}}})",
			                    ast::to_json( expression ),
			                    ast::to_json( type ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return expression->is_constant( );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionConvert>(
			  clone_node( expression ), clone_node( type ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeExpressionConvertPtr = daw::unique_ptr<ASTNodeExpressionConvert>;

	/// expression IS Type
	struct ASTNodeExpressionIsType : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::IsType;
		}

		ASTNodeExpressionPtr expression;
		ASTNodeExpressionTypeNamePtr type;
		/// Whether the expression has the type, worked out by the checking pass.
		/// Types are known at compile time, so IS is a constant
		bool result = false;
		/// Except for an Any: the CATCH that declares it, whose error's type is
		/// tested when the program runs, and the type it is tested for
		ASTNode const *any_variable = nullptr;
		ASTNodeExpressionTypeName const *tested = nullptr;
		/// For a VARIANT tag test: v IS V.Alt or v IS V.Alt( x {mutable} )
		std::optional<std::size_t> variant_index{ };
		std::string binding_name{ };
		bool binding_mutable = false;
		ASTNodeExpressionTypeName const *binding_type = nullptr;

		explicit constexpr ASTNodeExpressionIsType(
		  ASTNodeExpressionPtr expr, ASTNodeExpressionTypeNamePtr test_type )
		  : ASTNodeExpression( NodeKind::IsType )
		  , expression( std::move( expr ) )
		  , type( std::move( test_type ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"is","expression":{},"is":{}}})",
			                    ast::to_json( expression ),
			                    ast::to_json( type ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::Yes;
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto copy = daw::make_unique<ASTNodeExpressionIsType>(
			  clone_node( expression ), clone_node( type ) );
			copy->binding_name = binding_name;
			copy->binding_mutable = binding_mutable;
			return copy;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeExpressionIsTypePtr = daw::unique_ptr<ASTNodeExpressionIsType>;

	/// A compile time reflection query in std.refl, e.g. std.refl.typename( x )
	/// or std.refl.has_member( x, "name" ).  query is its name without std.refl.
	struct ASTNodeExpressionReflection : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Reflection;
		}

		std::string query;
		daw::vector<ASTNodeExpressionPtr> params;
		/// The checked answer, generated in place of the query
		ASTNodeExpressionPtr value{ };
		/// For std.refl.is_valid when it is FALSE: the error that makes it so
		std::string why{ };
		/// For annotation queries whose first argument was a reflected loop handle
		annotation_target target{ };

		explicit constexpr ASTNodeExpressionReflection(
		  daw::string_view query_name, daw::vector<ASTNodeExpressionPtr> args )
		  : ASTNodeExpression( NodeKind::Reflection )
		  , query( query_name )
		  , params( std::move( args ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"reflection","query":"{}","params":{}}})",
			                    query,
			                    ast::to_json( params ) );
		}

		/// In pack_expansion.cpp, as a FOREACH over std.refl.members replaces
		/// std.refl.member( obj, m )
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			if( query == "alignof" and value ) {
				return value->is_constant( );
			}
			return IsConstant::Yes;
		}
	};
	using ASTNodeExpressionReflectionPtr =
	  daw::unique_ptr<ASTNodeExpressionReflection>;
} // namespace daw::basically::ast
