// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast.h"
#include "daw/basically/check/types.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

namespace daw::basically::check {
	/// The result of checking a program: the types, the typed copies of generic
	/// functions, and what to generate code for
	struct program {
		type_registry types{ };
		/// Typed copies of generic functions and operators, one per set of
		/// argument types they are used with
		daw::vector<ast::ASTNodeStatementFunctionUserPtr> instances{ };
		/// A function for each DECLAREd INTRINSIC, whose body is the intrinsic
		daw::vector<ast::ASTNodeStatementFunctionUserPtr> intrinsics{ };
		/// Every function to generate code for: the non-generic functions and
		/// operators, and the instances
		daw::vector<ast::ASTNodeStatementFunctionUser const *> functions{ };
		/// Warnings found while checking, each once
		daw::vector<std::string> warnings{ };
		/// The entry point.  Null when the source has no Main and is a library
		ast::ASTNodeStatementFunctionUser const *main = nullptr;
	};

	/// Resolves names, works out the type of every expression, makes typed
	/// copies of the generic functions that are used, and checks the rules for
	/// Main.  The results are recorded in the AST nodes
	[[nodiscard]] daw::unique_ptr<program> check_program( ast::ASTNodeBlock &root );
} // namespace daw::basically::check
