// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast/ast_node_statement_if_else_endif.h"
#include "daw/basically/ast/ast_node_statement_switch.h"

namespace daw::basically::ast {
	/// The name that CASE V.Alt( x ) or IF v IS V.Alt( x ) gives a VARIANT's
	/// payload.  It is another name for part of source, not a variable of its own
	struct payload_binding {
		ASTNodeExpression const *source = nullptr;
		bool is_mutable = false;
		std::string const *name = nullptr;
	};

	/// The binding a declaration is, with a null source when it is not one
	[[nodiscard]] inline payload_binding
	as_payload_binding( ASTNode const *decl ) {
		if( auto const *c = dynamic_cast<ASTNodeSwitchCase const *>( decl );
		    c and c->binding_source ) {
			return { c->binding_source, c->binding_mutable, &c->binding_name };
		}
		if( auto const *i =
		      dynamic_cast<ASTNodeStatementIfElseEndIf const *>( decl );
		    i and i->variant_binding_expr ) {
			return { i->variant_binding_expr,
			         i->variant_binding_mutable,
			         &i->variant_binding_name };
		}
		return { };
	}
} // namespace daw::basically::ast
