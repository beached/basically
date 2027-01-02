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
#include "daw/basically/errors.h"
#include "daw/basically/sources.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace daw::basically::check {
	/// What the checking pass knows about a class
	/// A variable a lambda captures.  In the lambda's function it is decl, a
	/// MUTABLE parameter named for the variable, which refers to it.  source is
	/// the variable's name where the lambda is made, which gives the place
	struct lambda_capture {
		daw::unique_ptr<ast::ASTNodeStatementFunctionParam> decl{ };
		ast::ASTNodeIdentifierPtr source{ };
		/// Whether the lambda's function changes it, set by the checking pass
		bool changed = false;
		/// Whether it can only be referred to, as a copy would be read only.  Set
		/// by the checking pass
		bool stays = false;
	};

	struct class_info {
		ast::ASTNodeStatementClass const *decl = nullptr;
		TypePtr type = nullptr;
		/// Requested ALIGN(N) on the CLASS declaration, or 0 if none
		std::uint64_t requested_alignment = 0;
		/// The member variables, in declaration order
		std::vector<ast::ASTNodeStatementVar *> members{ };
		/// For the prelude's __Maybe( of T ): the member that says whether there
		/// is a value, and the value.  The value is only made when it is assigned,
		/// and only copied and destroyed when there is one
		ast::ASTNodeStatementVar const *present = nullptr;
		ast::ASTNodeStatementVar const *maybe = nullptr;
		/// For the prelude's __Boxed( of T ): that maybe is on the heap.  Its
		/// objects only hold where it is, which is null when there is no value,
		/// and present is null
		bool is_boxed = false;
		/// For the prelude's View( of T ) and MutableView( of T ): a non-escaping
		/// view of a contiguous range of a container T
		bool is_view = false;
		bool is_mutable_view = false;
		/// True when T is an array or fixed array: stored as 16 bytes { data_ptr,
		/// count } so it passes in 2 registers; classes use 24 bytes { obj_ptr,
		/// start, count }
		bool is_contiguous_view = false;
		TypePtr viewed_type = nullptr;
		TypePtr view_element_type = nullptr;
		ast::ASTNodeStatementFunctionUser const *view_size = nullptr;
		ast::ASTNodeStatementFunctionUser const *view_getter = nullptr;
		ast::ASTNodeStatementFunctionUser const *view_setter = nullptr;
		std::vector<ast::ASTNodeStatementFunctionUser *> constructors{ };
		/// For ClassLayout::Variant: the named alternatives in declaration order
		std::vector<ast::ASTNodeStatementVar *> alternatives{ };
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
		/// A class that holds a Handle, or a member that cannot be copied, can
		/// only be moved, unless it declares a copy constructor: an UNSAFE
		/// constructor that takes just the class
		ast::ASTNodeStatementFunctionUser const *copy_constructor = nullptr;
		bool copyable = true;
		/// Why it cannot be copied, for errors: the member that stops it
		std::string not_copyable_reason{ };
		/// For a lambda's class: that it is one, and the variables it captures.
		/// Its objects hold, for each, where the variable is, and the copy of it
		/// that they own, if any
		bool is_lambda = false;
		std::vector<lambda_capture> captures{ };
		/// The local CONSTs its function names.  They have no storage, so there is
		/// nothing to capture
		std::vector<ast::ASTNodeStatementConst const *> constants{ };
		/// For a dispatch table made by std.make_dispatch_table: non-escaping
		/// local class whose members are the macro handlers
		bool is_dispatch_table = false;
		/// True when made by std.make_dispatch_table_with_default: members[0]
		/// is the fallback handler and members[1..] are positional 0..N-1
		bool has_dispatch_default = false;
	};

	/// Something that compiles but is likely a mistake, and where it is
	struct warning {
		std::string message;
		impl::source_location where;
	};

	/// The result of checking a program: the types, the typed copies of generic
	/// functions, and what to generate code for
	/// Whether a function is std.sys.view, whose calls refer to memory without
	/// copying it where the result is only read
	[[nodiscard]] bool
	is_view_function( ast::ASTNodeStatementFunctionUser const *f );

	/// e, when it is a call of std.sys.view, or null
	[[nodiscard]] ast::ASTNodeExpressionFunctionCall const *
	view_call( ast::ASTNodeExpression const *e );

	/// A file embedded at compile time by std.compile.read_file
	struct embedded_file {
		/// The file that was read, for -MD
		std::string path{ };
		std::string bytes{ };
		TypePtr type = nullptr;
		/// For multi-byte element types: 0 = little, 1 = big, 2 = native
		std::int64_t endian = 0;
		/// For String: true when all ASCII without "\r\n"
		bool is_ascii = false;
	};

	/// Where the errors of a TRY's body are put
	struct try_slot {
		/// Whether an error can leave the TRY, uncaught or thrown again.  Its
		/// body then puts errors in the slot outside, where they end up, and
		/// otherwise in a slot of its own
		bool shared = false;
		/// Whether there are errors that none of its CATCH blocks are for
		bool uncaught = false;
		/// The types that can be thrown in its body
		std::set<TypePtr> body{ };
		/// What can be put in its own slot, when it is not shared
		std::set<TypePtr> types{ };
	};

	/// A function that std.process.isolate runs in this program started again.
	/// Its number is where it is in program::isolated
	struct isolated_entry {
		/// Calls the function that reads the arguments, calls and replies
		ast::ASTNodeStatementFunctionUser const *adapter = nullptr;
		/// For each type that the adapter can throw: the function that replies
		/// with an error of it, and the one that throws it again
		struct error_functions {
			TypePtr type{ };
			ast::ASTNodeStatementFunctionUser const *send = nullptr;
			ast::ASTNodeStatementFunctionUser const *rethrow = nullptr;
		};
		std::vector<error_functions> errors{ };
	};

	struct program {
		std::vector<isolated_entry> isolated{ };
		/// What main calls first, when there are isolated entries
		ast::ASTNodeStatementFunctionUser const *isolated_start = nullptr;
		/// While working out a CONST during checking: the classes whose members
		/// are still being checked, which code generation leaves out
		std::set<TypePtr> incomplete{ };
		/// While working out a CONST: the functions whose analyses are up to date,
		/// which are all that code generation may make the code of
		std::set<ast::ASTNodeStatementFunctionUser const *> const *analysed =
		  nullptr;
		/// Set by code generation when it reaches a function not in analysed
		mutable ast::ASTNodeStatementFunctionUser const *unanalysed = nullptr;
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
		daw::vector<warning> warnings{ };
		/// Every class, by its type
		std::map<TypePtr, class_info> classes{ };
		/// The type of every ENUM
		std::vector<TypePtr> enums{ };
		/// The class made for each FUNCTION whose name is used as a value: no
		/// members, and an OPERATOR () that calls the function
		daw::vector<ast::ASTNodeStatementClassPtr> function_classes{ };
		/// The CONSTs that numbers given to generic classes stand for
		std::vector<daw::unique_ptr<ast::ASTNodeStatementConst>>
		  number_constants{ };
		/// The member variables of every class, so that a declaration can be
		/// recognized as one
		std::map<ast::ASTNode const *, class_info const *> member_of{ };
		/// The elements that are changed in place: indexes, and uses of FOREACH
		/// elements.  For a class that is a call of OPERATOR [], the change, then
		/// a call of OPERATOR []=.  An array that borrows its elements first
		/// makes them its own
		std::set<ast::ASTNode const *> changed_elements{ };
		/// The calls of an array's slice( ) that refer to its elements rather than
		/// copy them, as their result is only read and the array cannot change or
		/// end while it is
		std::set<ast::ASTNode const *> slice_views{ };
		/// Moves, found by the checking pass.  A copy of a variable that is not
		/// used again before it is given a new value, or its scope ends, is a move:
		/// its bytes are moved, and it is not destroyed.  moves has the uses of
		/// variables that are moves, and moved_from the variables they move from
		std::set<ast::ASTNode const *> moves{ };
		std::set<ast::ASTNode const *> moved_from{ };
		/// VARs whose value is moved from another variable that is never given a
		/// new value, so that the two can share storage and nothing is moved
		std::set<ast::ASTNode const *> shared_moves{ };
		/// For functions whose every RETURN returns the same VAR, that VAR.  It is
		/// built where the caller wants the result, so it is never moved
		std::map<ast::ASTNode const *, ast::ASTNode const *> result_vars{ };
		/// The prelude's String, and the function that makes one from the units of
		/// a command line parameter
		TypePtr string_type = nullptr;
		ast::ASTNodeStatementFunctionUser const *string_from_argument = nullptr;
		/// The members of String that hold its units, and whether each is a Char
		ast::ASTNodeStatementVar const *string_store = nullptr;
		ast::ASTNodeStatementVar const *string_places = nullptr;
		ast::ASTNodeStatementVar const *char_places_count = nullptr;
		/// Char8[]
		TypePtr text_type = nullptr;
		/// Every type that is thrown, in the order first seen.  A thrown value's
		/// tag is its index plus one; 0 is no error
		std::vector<TypePtr> thrown_types{ };
		/// The array types that have literals whose elements are in read-only
		/// data.  Changing an array of one of these types first checks whether
		/// it borrows its elements, as a Char8[] always does
		std::set<TypePtr> borrowed_arrays{ };
		/// Files embedded at compile time by std.compile.read_file
		std::vector<embedded_file> embedded_files{ };
		/// For each function that can throw, the types it can throw.  Calls of a
		/// function that is not here are not checked for an error
		std::map<ast::ASTNode const *, std::set<TypePtr>> throws{ };
		/// For each CATCH that catches anything, the types that can reach it
		std::map<ast::ASTNode const *, std::set<TypePtr>> caught{ };
		/// For each TRY, where its errors are put
		std::map<ast::ASTNode const *, try_slot> tries{ };
		/// For each function that can throw, every type that can be put in the
		/// slot it is given: those it can throw, and those that a TRY which
		/// shares the slot catches
		std::map<ast::ASTNode const *, std::set<TypePtr>> slots{ };
		/// The entry point.  Null when the source has no Main and is a library
		ast::ASTNodeStatementFunctionUser const *main = nullptr;
		/// EXPORT FUNCTIONs of this compilation unit, in declaration order
		std::vector<ast::ASTNodeStatementFunctionUser const *>
		  exported_functions{ };
		/// Exported LAYOUT C / LAYOUT UNION classes and ENUMs, in dependency
		/// order (explicit EXPORT types plus those referenced by exported
		/// functions)
		std::vector<TypePtr> exported_types{ };
		/// EXPORT CONSTs of this compilation unit, in declaration order
		std::vector<ast::ASTNodeStatementConst const *> exported_constants{ };

		/// The lambdas that a value of a type can hold: itself, or in its elements,
		/// its member variables or what it captures
		[[nodiscard]] std::vector<class_info const *>
		lambdas_in( TypePtr t ) const {
			auto result = std::vector<class_info const *>( );
			auto seen = std::set<TypePtr>( );
			auto find = [&]( auto const &self, TypePtr x ) -> void {
				if( not x ) {
					return;
				}
				x = types.innermost( x );
				auto const it = classes.find( x );
				if( it == classes.end( ) or not seen.insert( x ).second ) {
					return;
				}
				if( it->second.is_lambda ) {
					result.push_back( &it->second );
				}
				for( auto const &c : it->second.captures ) {
					self( self, c.decl->checked_type );
				}
				for( auto const *m : it->second.members ) {
					self( self, m->checked_type );
				}
			};
			find( find, t );
			return result;
		}
	};

	/// Resolves names, works out the type of every expression, makes typed
	/// copies of the generic functions that are used, and checks the rules for
	/// Main.  The results are recorded in the AST nodes
	/// What checking needs to know about the target
	/// What working out an expression while compiling gives: the value, coded
	/// as compile::evaluate describes, or why it could not be worked out
	struct evaluation {
		bool ok = false;
		std::string data{ };
		std::string error{ };
		/// When it is not ok: whether it is because it does what cannot be done
		/// while compiling, such as printing, rather than failing
		bool cannot = false;
	};

	/// A name that could stand where something is being typed
	struct completion {
		std::string name;
		/// What it is, such as "variable" or "method"
		std::string_view kind;
		/// Its type or signature, when known
		std::string detail;
	};
	struct completion_request {
		/// The name that the text being typed was replaced with
		std::string marker;
		/// Whether checking came to it, and so items is what can be there
		bool reached = false;
		/// Whether a name on its own can be there, not only a member of
		/// something
		bool bare = false;
		std::vector<completion> items{ };
	};
	/// Ends checking, once the names for a completion_request are listed
	struct completion_done {};

	struct check_options {
		/// Everything that is compiled, for which file is whose.  Not null
		sources const *files = nullptr;
		/// The values of std.target.arch and std.target.os, such as "x86_64" and
		/// "linux"
		std::string target_arch{ };
		std::string target_os{ };
		/// The value of std.target.is_debug
		bool is_debug = false;
		/// Whether the CPU being compiled for has a feature, such as "avx2", for
		/// std.target.has.  Empty when the feature is not one the target has at
		/// all
		std::function<std::optional<bool>( std::string const & )> has_feature{ };
		std::function<std::uint64_t( program const &, TypePtr )> abi_alignment{ };
		std::function<std::uint64_t( program const &, TypePtr )> abi_size{ };
		std::optional<std::uint64_t> malloc_alignment{ };
		/// Directories searched by std.compile.read_file after the source file's
		/// directory, as with --embed-dir
		std::vector<std::string> embed_dirs{ };
		/// Whether std.compile.read_file rejects absolute paths, as with
		/// --embed-no-absolute
		bool embed_no_absolute = false;
		/// Works out the values of checked expressions, in order, for CONSTs
		/// whose values are not literals.  The results stop at the first that is
		/// not ok.  Without it, such a CONST is an error
		std::function<std::vector<evaluation>(
		  program const &, std::vector<ast::ASTNode const *> const & )>
		  evaluate{ };
		/// Given an error, when checking is to carry on after one and find those
		/// of the other functions.  Each is given once.  When any was, the
		/// program is incomplete, and no code can be made from it.  Without it,
		/// check_program throws the first error
		std::function<void( impl::compile_error const & )> on_error{ };
		/// When set, names are listed where its marker is, and completion_done is
		/// thrown.  Needs on_error
		completion_request *completion = nullptr;
	};

	[[nodiscard]] daw::unique_ptr<program>
	check_program( ast::ASTNodeBlock &root, check_options const &options = { } );
} // namespace daw::basically::check
