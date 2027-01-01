// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node_expression_type_ops.h"

#include <cstddef>
#include <cstdint>
#include <daw/daw_unique_ptr.h>
#include <format>
#include <optional>
#include <string>
#include <vector>

namespace daw::basically::ast {
	struct ASTNodeExpression;
	struct ASTNodeBlock;
	struct ASTNodeStatementLoopForEach;

	enum class member_loop_kind {
		variables,
		functions,
		enumerators,
		alternatives,
		signatures,
		parameters
	};

	/// A member or enumerator that a FOREACH over std.refl.members,
	/// std.refl.member_functions or std.refl.enumerators stands for in one copy
	/// of its body
	struct reflected_member {
		std::string name;
		std::string type{ };
		unsigned rank = 0;
		/// For a fixed array member, the size of each dimension
		std::vector<std::int64_t> extents{ };
		/// The interned type itself, as its name can mean something else where
		/// the copy is made
		ASTNodeExpressionTypeName const *known_type = nullptr;
		/// For an enumerator, the enum's name and index
		std::string enum_name{ };
		std::size_t enum_index = 0;
		/// 0-based index of this item in the reflected list
		std::size_t index = 0;
		/// True when yielded by std.refl.all_members (allows std.refl.member on
		/// PRIVATE fields)
		bool allow_private = false;
		/// True for a unit alternative (no payload type) in std.refl.alternatives
		bool is_unit_alternative = false;
		/// For a parameter from std.refl.parameters.  A generic one has no type
		bool has_type = true;
		bool is_mutable = false;
		bool is_readonly = false;
		bool has_default = false;
		/// For an item from std.refl.block_items, what it is: a member line is
		/// variables, a function is functions.  It replaces the loop's kind
		std::optional<member_loop_kind> item_kind{ };
		/// Underlying declaration for annotation queries
		annotation_target target{ };
	};

	/// While a function with a pack is copied for a call, the pack's arguments.
	/// Copying then expands what uses the pack: FOREACH over it becomes a copy
	/// of its body for each argument, and its size( ) the number of them
	struct pack_expansion {
		/// The pack parameter's name, and how many arguments it has
		std::string pack;
		std::size_t count = 0;
		/// In a copy of a FOREACH body: its variable, and the parameter of the
		/// argument it stands for
		std::string variable{ };
		std::string element{ };
		/// FOREACH bodies being copied for the pack, and loops inside them, as
		/// BREAK and CONTINUE need a loop of their own there
		unsigned unrolled = 0;
		unsigned loops = 0;
		/// Whether the FOREACH body being copied has a BREAK or CONTINUE of its
		/// own, and the variable that a BREAK sets so that the copies after it
		/// are skipped
		bool has_break = false;
		bool has_continue = false;
		std::string broken{ };
		/// How many such variables have been made, for their names
		std::size_t flags = 0;
		/// Whether a FOREACH uses the pack, so its arguments are values in the
		/// function
		bool has_foreach = false;
		/// How many times the pack's name has been replaced by an argument, to
		/// find a ...expression that does not use it
		std::size_t element_uses = 0;
		/// For a pack that is only passed on or counted: the arguments that are
		/// literals, by position, and null for the others.  Passing the pack on
		/// passes a literal itself, so the function that takes it gives it its
		/// type
		std::vector<ASTNodeExpression const *> literals{ };
		/// For a FOREACH over std.refl.members, std.refl.member_functions or
		/// std.refl.enumerators rather than a pack: the item the copy being made
		/// stands for
		bool members = false;
		member_loop_kind kind = member_loop_kind::variables;
		reflected_member const *member = nullptr;
		/// For a FOREACH over std.refl.annotations: the evaluated constant
		/// expression that the copy's loop variable stands for
		bool annotations = false;
		ASTNodeExpression const *annotation = nullptr;
	};

	/// A FOREACH over std.refl.members( T ), std.refl.member_functions( T ),
	/// std.refl.enumerators( E ), std.refl.constructors( T ) and the like, as a
	/// copy of its body for each item, in order
	[[nodiscard]] daw::unique_ptr<ASTNodeBlock>
	unroll_members( ASTNodeStatementLoopForEach const &loop,
	                std::vector<reflected_member> const &list,
	                member_loop_kind kind );

	/// A FOREACH over std.refl.annotations( ... ), as a copy of its body for
	/// each annotation value, in order
	[[nodiscard]] daw::unique_ptr<ASTNodeBlock>
	unroll_annotations( ASTNodeStatementLoopForEach const &loop,
	                    std::vector<ASTNodeExpression const *> const &values );

	/// The expansion being made, or null
	inline thread_local pack_expansion *current_expansion = nullptr;

	/// The name of the parameter for the pack's argument n, which a program
	/// cannot write
	[[nodiscard]] inline std::string pack_element( std::string const &pack,
	                                               std::size_t n ) {
		return std::format( "{}.{}", pack, n );
	}
} // namespace daw::basically::ast
