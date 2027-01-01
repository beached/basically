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

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	struct ASTNodeExpressionTypeName;
	struct ASTNodeStatementFunctionUser;

	/// A value, or a range with TO, in a CASE.  In a SWITCH on types, a type
	struct ASTNodeSwitchCaseValue : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::SwitchCaseValue;
		}

		ASTNodeExpressionPtr first;
		ASTNodeExpressionPtr last{ };
		/// Set by the checking pass.  When the SWITCH's value is not a number or
		/// a Boolean, the OPERATOR = that compares it with first, and for a range
		/// the OPERATOR <= calls that check first <= value and value <= last
		ASTNodeStatementFunctionUser const *equals = nullptr;
		ASTNodeStatementFunctionUser const *at_least = nullptr;
		ASTNodeStatementFunctionUser const *at_most = nullptr;
		/// In a SWITCH on types, the type
		ASTNodeExpressionTypeName const *type = nullptr;
		/// In a SWITCH on a VARIANT, the matched alternative's 0-based tag index
		std::size_t variant_index = 0;

		explicit constexpr ASTNodeSwitchCaseValue( ASTNodeExpressionPtr value )
		  : ASTNode( NodeKind::SwitchCaseValue )
		  , first( std::move( value ) ) {}

		explicit constexpr ASTNodeSwitchCaseValue( ASTNodeExpressionPtr from,
		                                           ASTNodeExpressionPtr to )
		  : ASTNode( NodeKind::SwitchCaseValue )
		  , first( std::move( from ) )
		  , last( std::move( to ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( last ) {
				return std::format( R"({{"type":"case range","first":{},"last":{}}})",
				                    ast::to_json( first ),
				                    ast::to_json( last ) );
			}
			return std::format( R"({{"type":"case value","value":{}}})",
			                    ast::to_json( first ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeSwitchCaseValue>( clone_node( first ),
			                                                 clone_node( last ) );
		}
	};
	using ASTNodeSwitchCaseValuePtr = daw::unique_ptr<ASTNodeSwitchCaseValue>;

	struct ASTNodeSwitchCase : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::SwitchCase;
		}

		daw::vector<ASTNodeSwitchCaseValuePtr> values;
		ASTNodeBlockPtr body;
		/// In a SWITCH on an Any with one type, the type its variable has in the
		/// body, where the CASE is its declaration.  Set by the checking pass
		ASTNodeExpressionTypeName const *narrowed = nullptr;
		/// In a SWITCH on a VARIANT with payload binding, e.g. CASE V.Text( s
		/// {mutable} )
		std::string binding_name{ };
		bool binding_mutable = false;
		ASTNodeExpressionTypeName const *binding_type = nullptr;
		std::size_t variant_index = 0;
		/// What a payload binding is part of: the SWITCH's expression.  Set by
		/// the checking pass
		ASTNodeExpression const *binding_source = nullptr;

		explicit constexpr ASTNodeSwitchCase(
		  daw::vector<ASTNodeSwitchCaseValuePtr> case_values,
		  ASTNodeBlockPtr case_body )
		  : ASTNode( NodeKind::SwitchCase )
		  , values( std::move( case_values ) )
		  , body( std::move( case_body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"case","values":{},"body":{}}})",
			                    ast::to_json( values ),
			                    ast::to_json( body ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto copies = daw::vector<ASTNodeSwitchCaseValuePtr>( );
			for( auto const &v : values ) {
				copies.push_back( clone_node( v ) );
			}
			auto copy = daw::make_unique<ASTNodeSwitchCase>( std::move( copies ),
			                                                 clone_node( body ) );
			copy->binding_name = binding_name;
			copy->binding_mutable = binding_mutable;
			return copy;
		}
	};
	using ASTNodeSwitchCasePtr = daw::unique_ptr<ASTNodeSwitchCase>;

	/// SWITCH expression ... CASE ... DEFAULT ... ENDSWITCH
	struct ASTNodeStatementSwitch : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementSwitch;
		}

		ASTNodeExpressionPtr expression;
		daw::vector<ASTNodeSwitchCasePtr> cases{ };
		ASTNodeBlockPtr default_body{ };
		/// Set by the checking pass when every CASE value is a constant integer,
		/// so the SWITCH can be a jump table.  Otherwise it is a chain of
		/// comparisons
		bool constant_cases = false;
		/// Set by the checking pass when the CASEs of a SWITCH on an ENUM have all
		/// of its values, so that one of them always runs
		bool exhaustive = false;
		/// SWITCH TYPEOF( expression ): the CASEs are types, and the one for the
		/// expression's type is chosen when compiling.  The expression is not
		/// evaluated
		bool on_type = false;
		/// For SWITCH TYPEOF, the CASE chosen, or cases.size( ) for the DEFAULT or
		/// nothing.  Set by the checking pass
		std::size_t chosen = 0;
		/// A SWITCH on an Any, the CATCH that declares it: the CASEs are types,
		/// chosen by the type of the error.  Set by the checking pass
		ASTNode const *any_variable = nullptr;
		/// True when switching on a VARIANT value
		bool on_variant = false;
		/// A SWITCH on a VARIANT that binds a payload of an element of a class,
		/// which it has to keep a copy of
		bool keeps_copy = false;

		explicit constexpr ASTNodeStatementSwitch( ASTNodeExpressionPtr expr )
		  : ASTNode( NodeKind::StatementSwitch )
		  , expression( std::move( expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"switch","expression":{},"cases":{},"default":{}}})",
			  ast::to_json( expression ),
			  ast::to_json( cases ),
			  ast::to_json( default_body ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result =
			  daw::make_unique<ASTNodeStatementSwitch>( clone_node( expression ) );
			result->on_type = on_type;
			for( auto const &c : cases ) {
				result->cases.push_back( clone_node( c ) );
			}
			result->default_body = clone_node( default_body );
			return result;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeStatementSwitchPtr = daw::unique_ptr<ASTNodeStatementSwitch>;
} // namespace daw::basically::ast
