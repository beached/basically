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

#include <map>
#include <set>
#include <string>
#include <vector>

namespace daw::basically::check {
	/// What the checking pass knows about a class
	struct class_info {
		ast::ASTNodeStatementClass const *decl = nullptr;
		TypePtr type = nullptr;
		/// The member variables, in declaration order
		std::vector<ast::ASTNodeStatementVar *> members{ };
		std::vector<ast::ASTNodeStatementFunctionUser *> constructors{ };
		std::vector<ast::ASTNodeStatementFunctionUser *> methods{ };
		/// OPERATOR AS Type, each converting to a different type
		std::vector<ast::ASTNodeStatementFunctionUser *> conversions{ };
		/// OPERATOR [] and OPERATOR []=
		std::vector<ast::ASTNodeStatementFunctionUser *> getters{ };
		std::vector<ast::ASTNodeStatementFunctionUser *> setters{ };
		ast::ASTNodeStatementFunctionUser *destructor = nullptr;
		/// The constructor that runs when no arguments are given.  Null with
		/// has_default_constructor for the implicit one of a class that declares
		/// no constructors
		ast::ASTNodeStatementFunctionUser const *default_constructor = nullptr;
		bool has_default_constructor = false;
		/// Whether destroying it runs any code: it or a member has a destructor
		bool needs_destroy = false;
	};

	/// The result of checking a program: the types, the typed copies of generic
	/// functions, and what to generate code for
	struct program {
		type_registry types{ };
		/// Typed copies of generic functions and operators, one per set of
		/// argument types they are used with
		daw::vector<ast::ASTNodeStatementFunctionUserPtr> instances{ };
		/// A function for each DECLAREd function, whose body is the intrinsic or
		/// the call of the C function
		daw::vector<ast::ASTNodeStatementFunctionUserPtr> intrinsics{ };
		/// Every function to generate code for: the non-generic functions and
		/// operators, and the instances
		daw::vector<ast::ASTNodeStatementFunctionUser const *> functions{ };
		/// Warnings found while checking, each once
		daw::vector<std::string> warnings{ };
		/// Every class, by its type
		std::map<TypePtr, class_info> classes{ };
		/// The member variables of every class, so that a declaration can be
		/// recognized as one
		std::map<ast::ASTNode const *, class_info const *> member_of{ };
		/// The elements that are changed in place: indexes, and uses of FOREACH
		/// elements.  For a class that is a call of OPERATOR [], the change, then
		/// a call of OPERATOR []=.  An array that borrows its elements first
		/// makes them its own
		std::set<ast::ASTNode const *> changed_elements{ };
		/// The prelude's String, the function that makes one from the units of a
		/// command line parameter, and the constructor that literals use, which
		/// trusts its units and is told if they are all ASCII
		TypePtr string_type = nullptr;
		ast::ASTNodeStatementFunctionUser const *string_from_argument = nullptr;
		ast::ASTNodeStatementFunctionUser const *string_from_literal = nullptr;
		/// The prelude's function that makes the 0 terminated units of a CString
		ast::ASTNodeStatementFunctionUser const *c_string_units = nullptr;
		/// The entry point.  Null when the source has no Main and is a library
		ast::ASTNodeStatementFunctionUser const *main = nullptr;
	};

	/// Resolves names, works out the type of every expression, makes typed
	/// copies of the generic functions that are used, and checks the rules for
	/// Main.  The results are recorded in the AST nodes
	[[nodiscard]] daw::unique_ptr<program> check_program( ast::ASTNodeBlock &root );
} // namespace daw::basically::check
