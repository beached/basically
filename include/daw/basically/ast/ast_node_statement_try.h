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
		std::string variable{ };
		ASTNodeExpressionTypeNamePtr type{ };
		ASTNodeBlockPtr body{ };

		explicit ASTNodeCatch( ) = default;

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"catch","variable":"{}","catch type":{},"body":{}}})",
			  variable, ast::to_json( type ), ast::to_json( body ) );
		}
	};
	using ASTNodeCatchPtr = daw::unique_ptr<ASTNodeCatch>;

	/// TRY ... CATCH ... FINALLY ... ENDTRY
	struct ASTNodeStatementTry : ASTNode {
		ASTNodeBlockPtr body;
		daw::vector<ASTNodeCatchPtr> catches{ };
		ASTNodeBlockPtr finally_body{ };

		explicit constexpr ASTNodeStatementTry( ASTNodeBlockPtr try_body )
		  : body( std::move( try_body ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"try","body":{},"catches":{},"finally":{}}})",
			  ast::to_json( body ), ast::to_json( catches ),
			  ast::to_json( finally_body ) );
		}
	};
	using ASTNodeStatementTryPtr = daw::unique_ptr<ASTNodeStatementTry>;

	/// THROW value, or THROW alone inside a CATCH to rethrow
	struct ASTNodeStatementThrow : ASTNode {
		ASTNodeExpressionPtr value{ };

		explicit constexpr ASTNodeStatementThrow( ASTNodeExpressionPtr expr )
		  : value( std::move( expr ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"throw","value":{}}})",
			                    ast::to_json( value ) );
		}
	};
	using ASTNodeStatementThrowPtr = daw::unique_ptr<ASTNodeStatementThrow>;
} // namespace daw::basically::ast
