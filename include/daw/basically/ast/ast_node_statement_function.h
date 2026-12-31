// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_access.h"
#include "ast_node_block.h"
#include "ast_node_expression.h"
#include "ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

namespace daw::basically::ast {
	/// How a parameter of a FUNCTION Name( of T ) copy made for types got its
	/// type, which decides between functions that match a call
	enum class Deduced : unsigned char {
		/// Its type does not use the function's types
		No,
		/// Its type is one of them: value as T
		Whole,
		/// They are part of its type: values as T[]
		Part
	};

	/// ident {AS Type} {MUTABLE} {= default_value}
	struct ASTNodeStatementFunctionParam : ASTNode {
		std::string name{ };
		ASTNodeExpressionTypeNamePtr type{ };
		bool is_mutable = false;
		/// A CString of a LIB function: a String that is passed to C as a pointer
		/// to 0 terminated units
		bool is_c_string = false;
		/// ...name: the rest of a call's arguments.  The function is made for
		/// each call's arguments, with a parameter for each of them
		bool is_pack = false;
		ASTNodeExpressionPtr default_value{ };
		/// The parameter's type, set by the checking pass
		ASTNodeExpressionTypeName const *checked_type = nullptr;
		/// A class parameter is passed as a read-only pointer to the argument.
		/// Set by the checking pass when the function changes the parameter, so
		/// it needs its own copy
		bool needs_copy = false;
		/// Whether the function writes to, or gives to C to change, memory that a
		/// Handle of the parameter refers to.  Set by the checking pass
		bool changes_memory = false;
		/// Set by the checking pass when the function owns the parameter: the
		/// caller gives it its own copy, or moves a value it does not use again
		/// into it, and the function destroys it.  A parameter is owned when the
		/// function changes it, or moves it on
		bool is_owned = false;
		/// Set by the checking pass when the function's body names the
		/// parameter.  Main's arguments are not made when it does not.  It is
		/// set through the const declaration a name finds
		mutable bool is_used = false;
		/// For a MUTABLE CString of a LIB function: the parameter with the
		/// number of units C can write.  Set by the checking pass
		ASTNodeStatementFunctionParam const *capacity = nullptr;
		/// For a LIB function: a LAYOUT C class that C takes by value
		bool by_value = false;
		/// name AS Type CONST: a constant when the caller has one.  The function
		/// is then made for that value, with name a CONST
		bool is_const = false;
		/// name AS Type CONST: the argument is a type.  The function is made for
		/// each one, with name standing for it, and without this parameter
		bool is_type = false;
		/// READONLY name AS Type: the function cannot change it, so it never
		/// becomes a copy of its own by being changed
		bool is_readonly = false;
		/// Set by the checking pass when a view result views the parameter,
		/// which is then passed by reference
		bool is_viewed = false;
		/// Set by the checking pass
		Deduced deduced = Deduced::No;
		/// For a LIB function: CFUNCTION( params ) {AS Type}, a C function
		/// pointer.  The parameter is untyped, so the function is made for each
		/// callable given.  callback is a function with the signature and no body
		daw::unique_ptr<ASTNode> callback{ };
		/// The function C is given a pointer to, which calls the callable.  Set
		/// by the checking pass
		ASTNode const *callback_adapter = nullptr;

		explicit constexpr ASTNodeStatementFunctionParam(
		  daw::string_view param_name ) noexcept
		  : ASTNode( NodeKind::FunctionParam )
		  , name( param_name ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::FunctionParam;
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"identifier":"{}","type":{},"mutable":{},"readonly":{},"default":{}}})",
			  name,
			  ast::to_json( type ),
			  is_mutable,
			  is_readonly,
			  ast::to_json( default_value ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementFunctionParam>( name );
			result->type = clone_node( type );
			result->is_mutable = is_mutable;
			result->is_readonly = is_readonly;
			result->is_c_string = is_c_string;
			result->capacity = capacity;
			result->by_value = by_value;
			result->is_const = is_const;
			result->is_type = is_type;
			result->deduced = deduced;
			result->callback = callback ? callback->clone( ) : nullptr;
			result->is_pack = is_pack;
			result->default_value = clone_node( default_value );
			return result;
		}
	};

	using ASTNodeStatementFunctionParamPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionParam>;

	struct ASTNodeStatementFunction : ASTNode {
		std::string name;
		daw::vector<ASTNodeStatementFunctionParamPtr> params{ };
		ASTNodeExpressionTypeNamePtr result_type{ };
		Access access = Access::Default;
		bool is_unsafe = false;
		/// COLD: rarely called, so never put into its callers, which are then
		/// small enough to be put into theirs.  Only the prelude can use it
		bool is_cold = false;
		/// NOINLINE: never put into its callers, as with COLD, but it can be called
		/// often
		bool is_noinline = false;
		/// IMPLICIT: marks an OPERATOR AS or single-argument constructor as usable
		/// for implicit conversions when no exact match exists
		bool is_implicit = false;
		/// MACRO: expand every call before optimization
		bool is_macro = false;
		/// EXPORT: exported with the C / system calling convention
		bool is_exported = false;
		/// The C symbol name for an EXPORT FUNCTION (explicit ALIAS, or derived
		/// from the qualified name by replacing '.' with '_')
		std::string export_name{ };
		/// For a DECLAREd INTRINSIC, the intrinsic that is its body
		std::string intrinsic{ };
		/// For the INTRINSIC "asm" of an ASM statement: its template and LLVM's
		/// constraints
		std::string asm_template{ };
		std::string asm_constraints{ };
		/// For a DECLAREd LIB function, the C function it calls and the library
		/// that has it
		std::string foreign_name{ };
		std::string foreign_library{ };
		/// For a LIB function whose result is an array: the parameter with the
		/// number of elements C gives, and the LIB function to give the C array
		/// to once it is copied, if any.  Set by the checking pass
		ASTNodeStatementFunctionParam const *foreign_result_length = nullptr;
		ASTNodeStatementFunction const *foreign_free = nullptr;
		/// For a LIB function whose result is a CString, which is copied into a
		/// String
		bool foreign_c_string_result = false;
		/// For a LIB function: a parameter of C's that callers do not pass, as it
		/// is the LENGTH of another parameter.  position is where it is among C's
		/// parameters.  Set by the checking pass
		struct ForeignLength {
			std::size_t position = 0;
			ASTNodeStatementFunctionParam const *of = nullptr;
			ASTNodeExpressionTypeName const *type = nullptr;
		};
		std::vector<ForeignLength> foreign_lengths{ };
		/// The result type, set by the checking pass.  Null when there is no
		/// result
		ASTNodeExpressionTypeName const *checked_result_type = nullptr;
		/// For a member function, constructor or destructor, its class.  Set by
		/// the checking pass
		ASTNodeStatementClass const *owner = nullptr;
		/// The line of its ENDFUNCTION or ENDOPERATOR, where it ends
		std::uint32_t end_line = 0;
		bool is_constructor = false;
		bool is_destructor = false;
		/// Whether a member function changes self, worked out by the checking pass.
		/// One that does not sees self as read-only
		bool mutates_me = false;
		/// Whether a member function writes to, or gives to C to change, memory
		/// that a Handle of self refers to
		bool changes_memory = false;
		/// WHERE expression: what has to be TRUE of a call's types for the
		/// function to be one it can choose, or null
		ASTNodeExpressionPtr where{ };
		/// The names of the types that are worked out from a call's arguments:
		/// FUNCTION Name( of T, U )( ... )
		std::vector<std::string> type_params{ };
		/// For the [] or []= of an element of a class's pack member, the element,
		/// and otherwise -1
		int pack_index = -1;
		/// Those that stand for numbers: N AS Int64 CONST
		std::vector<std::string> number_params{ };
		/// The types that names stand for in a copy made for types, in its
		/// signature and its body.  Set by the checking pass
		std::vector<std::pair<std::string, ASTNodeExpressionTypeName const *>>
		  type_bindings{ };

		/// Whether it has a Type CONST parameter, or types worked out from the
		/// arguments.  Only its copies made for types are checked
		[[nodiscard]] constexpr bool takes_types( ) const noexcept {
			if( not type_params.empty( ) ) {
				return true;
			}
			for( auto const &param : params ) {
				if( param->is_type ) {
					return true;
				}
			}
			return false;
		}

		/// A function with an untyped parameter is generic.  Only its typed
		/// copies are checked and have code generated
		[[nodiscard]] constexpr bool is_generic( ) const noexcept {
			if( not type_params.empty( ) ) {
				return true;
			}
			for( auto const &param : params ) {
				if( not param->type or param->is_pack or param->is_type ) {
					return true;
				}
			}
			return false;
		}

		explicit constexpr ASTNodeStatementFunction( NodeKind k,
		                                             daw::string_view func_name )
		  : ASTNode( k )
		  , name( func_name ) {}

		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind >= NodeKind::StatementFunctionBuiltin and
			       n->kind <= NodeKind::StatementFunctionUser;
		}

		constexpr void set_result_type( daw::string_view rtype ) {
			result_type = daw::make_unique<ASTNodeExpressionTypeName>( rtype );
		}

		constexpr void set_result_type( ASTNodeExpressionTypeNamePtr rtype ) {
			result_type = std::move( rtype );
		}
	};
	using ASTNodeStatementFunctionPtr = daw::unique_ptr<ASTNodeStatementFunction>;
} // namespace daw::basically::ast
