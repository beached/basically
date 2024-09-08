// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_operator_builtin.h"
#include "ast_node_identifier.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::ast {
	struct ASTNodeExpressionOperatorBuiltinAssignment
	  : ASTNodeExpressionOperatorBuiltin {

		explicit constexpr ASTNodeExpressionOperatorBuiltinAssignment(
		  ASTNodeIdentifierPtr lhs, ASTNodeExpressionPtr rhs )
		  : ASTNodeExpressionOperatorBuiltin( "=", parser::operator_type::Infix,
		                                      std::numeric_limits<unsigned>::max( ),
		                                      std::move( lhs ), std::move( rhs ) ) {
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"assignment","identifier":{},"expression":{}}})",
			  ast::to_json( left ), ast::to_json( right ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};
	using ASTNodeExpressionOperatorBuiltinAssignmentPtr =
	  daw::unique_ptr<ASTNodeExpressionOperatorBuiltinAssignment>;
} // namespace daw::basically::ast
