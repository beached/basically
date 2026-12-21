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
	/// A value, or a range with TO, in a CASE
	struct ASTNodeSwitchCaseValue : ASTNode {
		ASTNodeExpressionPtr first;
		ASTNodeExpressionPtr last{ };

		explicit constexpr ASTNodeSwitchCaseValue( ASTNodeExpressionPtr value )
		  : first( std::move( value ) ) {}

		explicit constexpr ASTNodeSwitchCaseValue( ASTNodeExpressionPtr from,
		                                           ASTNodeExpressionPtr to )
		  : first( std::move( from ) )
		  , last( std::move( to ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( last ) {
				return std::format( R"({{"type":"case range","first":{},"last":{}}})",
				                    ast::to_json( first ), ast::to_json( last ) );
			}
			return std::format( R"({{"type":"case value","value":{}}})",
			                    ast::to_json( first ) );
		}
	};
	using ASTNodeSwitchCaseValuePtr = daw::unique_ptr<ASTNodeSwitchCaseValue>;

	struct ASTNodeSwitchCase : ASTNode {
		daw::vector<ASTNodeSwitchCaseValuePtr> values;
		ASTNodeBlockPtr body;

		explicit constexpr ASTNodeSwitchCase(
		  daw::vector<ASTNodeSwitchCaseValuePtr> case_values,
		  ASTNodeBlockPtr case_body )
		  : values( std::move( case_values ) )
		  , body( std::move( case_body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"case","values":{},"body":{}}})",
			                    ast::to_json( values ), ast::to_json( body ) );
		}
	};
	using ASTNodeSwitchCasePtr = daw::unique_ptr<ASTNodeSwitchCase>;

	/// SWITCH expression ... CASE ... DEFAULT ... ENDSWITCH
	struct ASTNodeStatementSwitch : ASTNode {
		ASTNodeExpressionPtr expression;
		daw::vector<ASTNodeSwitchCasePtr> cases{ };
		ASTNodeBlockPtr default_body{ };

		explicit constexpr ASTNodeStatementSwitch( ASTNodeExpressionPtr expr )
		  : expression( std::move( expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"switch","expression":{},"cases":{},"default":{}}})",
			  ast::to_json( expression ), ast::to_json( cases ),
			  ast::to_json( default_body ) );
		}
	};
	using ASTNodeStatementSwitchPtr = daw::unique_ptr<ASTNodeStatementSwitch>;
} // namespace daw::basically::ast
