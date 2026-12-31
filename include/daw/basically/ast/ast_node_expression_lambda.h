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
#include "ast_node_statement_function_user.h"

#include <daw/daw_unique_ptr.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	struct ASTNodeStatementClass;

	/// FUNCTION( params ) {AS Type} expression, or the same with a body ending
	/// in ENDFUNCTION.  It makes an object of a class of its own, whose OPERATOR
	/// () is the function, and which refers to the variables it captures
	struct ASTNodeExpressionLambda : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Lambda;
		}

		/// The function, named (), as the parser made it
		ASTNodeStatementFunctionUserPtr function;
		/// Its class, made by the checking pass
		ASTNodeStatementClass const *lambda_class = nullptr;

		explicit ASTNodeExpressionLambda( ASTNodeStatementFunctionUserPtr func )
		  : ASTNodeExpression( NodeKind::Lambda )
		  , function( std::move( func ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"lambda","function":{}}})",
			                    function->to_json( ) );
		}

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionLambda>(
			  clone_node( function ) );
		}
	};
	using ASTNodeExpressionLambdaPtr = daw::unique_ptr<ASTNodeExpressionLambda>;
} // namespace daw::basically::ast
