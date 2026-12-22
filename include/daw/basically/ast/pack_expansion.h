// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <cstddef>
#include <daw/daw_unique_ptr.h>
#include <format>
#include <string>
#include <cstdint>
#include <vector>

namespace daw::basically::ast {
	struct ASTNodeExpression;
	struct ASTNodeBlock;
	struct ASTNodeStatementLoopForEach;

	/// A member that a FOREACH over std.refl.members or std.refl.member_functions
	/// stands for in one copy of its body: its name, and for a member variable
	/// its type
	struct reflected_member {
		std::string name;
		std::string type{ };
		unsigned rank = 0;
		/// For a fixed array member, the size of each dimension
		std::vector<std::int64_t> extents{ };
	};

	/// While a function with a pack is copied for a call, the pack's arguments.
	/// Copying then expands what uses the pack: FOREACH over it becomes a copy
	/// of its body for each argument, and its Size( ) the number of them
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
		/// For a pack that is only passed on or counted: the arguments that are
		/// literals, by position, and null for the others.  Passing the pack on
		/// passes a literal itself, so the function that takes it gives it its
		/// type
		std::vector<ASTNodeExpression const *> literals{ };
		/// For a FOREACH over std.refl.members or std.refl.member_functions
		/// rather than a pack: the member the copy being made stands for.  Its
		/// variable is then replaced in m.name, std.refl.typeof( m ),
		/// std.refl.typename( m ) and std.refl.member( obj, m )
		bool members = false;
		bool functions = false;
		reflected_member const *member = nullptr;
	};

	/// A FOREACH over std.refl.members( T ) or std.refl.member_functions( T ),
	/// as a copy of its body for each member, in order
	[[nodiscard]] daw::unique_ptr<ASTNodeBlock> unroll_members( ASTNodeStatementLoopForEach const &loop,
	                                                            std::vector<reflected_member> const &list,
	                                                            bool functions );

	/// The expansion being made, or null
	inline thread_local pack_expansion *current_expansion = nullptr;

	/// The name of the parameter for the pack's argument n, which a program
	/// cannot write
	[[nodiscard]] inline std::string pack_element( std::string const &pack, std::size_t n ) {
		return std::format( "{}.{}", pack, n );
	}
} // namespace daw::basically::ast
