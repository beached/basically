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

#include <optional>
#include <utility>
#include <vector>

namespace daw::basically::ast {
	struct ASTNodeStatementFunctionUser;

	struct ASTNodeExpressionFunctionCall : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::FunctionCall;
		}

		std::string identifier;
		daw::vector<ASTNodeExpressionPtr> params{ };
		/// The arguments that are types, once checked
		daw::vector<TypeArgument> type_args{ };
		/// For Name( of Type, ... )( args ), which constructs an object of a
		/// generic class made for those types, the type
		ASTNodeExpressionTypeNamePtr constructed{ };
		/// The function this calls, set by the checking pass.  Null when the name
		/// is a type, which makes this a construction of checked_type
		ASTNodeStatementFunctionUser const *target = nullptr;
		/// Set by the checking pass when the name is a class, so the call
		/// constructs one.  target is then the constructor, or null for the
		/// implicit default constructor or, with one argument, the implicit copy
		bool constructs = false;
		/// For std.simd.shuffle: the lane of the vectors each lane of the result
		/// takes, counting the second vector's lanes after the first's
		std::vector<int> lane_order{ };
		/// For std.target.has: whether the CPU has the feature, known when
		/// compiling
		std::optional<bool> constant_result{ };
		/// constant_result is a predicate's answer about types, so an IF on it is
		/// decided by types, as one on IS is
		bool known_from_types = false;
		bool shuffles_two = false;
		/// Set by the checking pass for old( expr ) inside a Post contract.
		bool is_contract_old = false;
		/// For std.compile.read_file: index into check::program::embedded_files
		std::optional<std::size_t> embedded_file{ };
		/// True for std.make_dispatch_table( ... )
		bool is_dispatch_table_create = false;
		/// True for an implicit memberwise constructor call on a class with no
		/// declared constructors and all-public members
		bool is_memberwise = false;
		/// When constructing a VARIANT alternative: its 0-based tag index
		std::optional<std::size_t> variant_index{ };
		/// Resolved VARIANT type identifier that owns a reflected alternative from
		/// std.refl.make_alternative
		std::string variant_owner{ };
		/// For std.assert and std.ensure: the source text of the condition
		std::string condition_text{ };
		/// Set by the checking pass when the name is a variable whose class has
		/// an OPERATOR (): the call as a method call named () on it, which has
		/// the arguments.  Everything after checking uses it in place of this
		ASTNodeExpressionPtr object_call{ };

		explicit constexpr ASTNodeExpressionFunctionCall(
		  daw::string_view func_name )
		  : ASTNodeExpression( NodeKind::FunctionCall )
		  , identifier( func_name ) {}

		explicit constexpr ASTNodeExpressionFunctionCall(
		  daw::string_view func_name,
		  daw::vector<ASTNodeExpressionPtr> func_params )
		  : ASTNodeExpression( NodeKind::FunctionCall )
		  , identifier( func_name )
		  , params( std::move( func_params ) ) {}

		constexpr void add_param( ASTNodeExpressionPtr param ) {
			params.emplace_back( std::move( param ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"function call","identifier":"{}","params":{}}})",
			  identifier,
			  ast::to_json( params ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			auto result = IsConstant::Yes;
			for( auto const &p : params ) {
				result = result and p->is_constant( );
			}
			return result;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		/// In src/daw/basically/ast/pack_expansion.cpp, as passing a pack on
		/// expands it
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;
	};

	using ASTNodeExpressionFunctionCallPtr =
	  daw::unique_ptr<ASTNodeExpressionFunctionCall>;
} // namespace daw::basically::ast
