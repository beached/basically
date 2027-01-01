// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_statement_alias.h"
#include "ast_node_statement_const.h"
#include "ast_node_statement_function.h"
#include "ast_node_statement_function_user.h"
#include "ast_node_statement_operator.h"
#include "ast_node_statement_var.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>
#include <utility>
#include <vector>

namespace daw::basically::ast {
	/// How a class's member variables are put in memory
	enum class ClassLayout {
		/// However the compiler finds best.  It is not observable
		Compiler,
		/// LAYOUT C: as the platform's C compiler would, for foreign code
		C,
		/// LAYOUT UNION: all at the same place, as a C union
		Union,
		/// VARIANT: a tagged union with named alternatives
		Variant
	};

	struct ASTNodeStatementClass;

	/// A WHEN among a CLASS's members.  Each branch is the members it has, and
	/// ELSEWHEN is a WHEN alone in false_part
	struct class_when {
		ASTNodeExpressionPtr condition;
		daw::unique_ptr<ASTNodeStatementClass> true_part;
		daw::unique_ptr<ASTNodeStatementClass> false_part{ };
		/// How many members of each kind come before it, which keeps the order
		/// of a LAYOUT C class's members
		std::size_t variable_at = 0;
		std::size_t function_at = 0;
		std::size_t operator_at = 0;
		std::uint32_t line = 0;
		SourceFile file{ };
	};

	struct ASTNodeStatementClass : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementClass;
		}

		std::string name;
		ClassLayout layout = ClassLayout::Compiler;
		/// UNSAFE SENDABLE: several threads can use what its Handles refer to, so
		/// it can be given to another thread though it has a copy constructor
		bool is_sendable = false;
		/// EXPORT: explicitly exported in generated C headers
		bool is_exported = false;
		/// Optional ALIGN(N) on a CLASS declaration
		ASTNodeExpressionPtr alignment{ };
		daw::vector<ASTNodeStatementVarPtr> variables{ };
		daw::vector<ASTNodeStatementFunctionPtr> functions{ };
		/// The [] and []= index operators
		daw::vector<ASTNodeStatementOperatorPtr> operators{ };
		/// Its WHENs, until the checking pass adds the members of the branches
		/// taken, and empties this
		std::vector<class_when> whens{ };
		/// Its CONSTs, which the parser moves to the top level as Class.name
		daw::vector<ASTNodeStatementConstPtr> constants{ };
		/// Its ALIASes.  A copy of a generic class uses those of the generic one,
		/// with its own types
		daw::vector<ASTNodeStatementAliasPtr> aliases{ };
		/// Compile-time @expr annotations on this class
		daw::vector<ASTNodeExpressionPtr> annotations{ };
		/// Class Invariant( ... ) clauses, stored on a synthetic private scope
		/// function so they share contract checking, validation and codegen
		ASTNodeStatementFunctionUserPtr invariant_fn{ };
		/// For a lambda's class, the class whose code it is in, or null
		ASTNodeStatementClass const *enclosing = nullptr;
		/// The names of a generic class's types: CLASS Name( of T, U ).  Only
		/// its copies made for types are checked
		std::vector<std::string> type_params{ };
		/// The last of type_params when it is ...Ts, which stands for any number
		/// of types, or empty
		std::string pack_type{ };
		/// Those that stand for numbers: N AS Int64 CONST
		std::vector<std::string> number_params{ };
		/// WHERE expression: what has to be TRUE of the types, or null
		ASTNodeExpressionPtr where{ };
		/// For a copy of a generic class made for types: the class, and the types
		/// that its names stand for.  Set by the checking pass
		ASTNodeStatementClass const *generic = nullptr;
		std::vector<std::pair<std::string, ASTNodeExpressionTypeName const *>>
		  type_bindings{ };

		/// CUSTOMIZABLE CLASS: a customization point, whose members a CUSTOMIZE
		/// block for the types can replace
		bool is_customizable = false;
		/// CUSTOMIZE Point( of Types ): a block, and the point and types it is
		/// for.  Null for a class
		ASTNodeExpressionTypeNamePtr customizes{ };
		/// For a copy of a point made with a block: the block
		ASTNodeStatementClass const *block = nullptr;
		/// For that copy: the point's functions and variables that the block
		/// replaces, to check the block's against
		std::vector<
		  std::pair<ASTNodeStatementFunction *, ASTNodeStatementFunctionPtr>>
		  replaced_functions{ };
		std::vector<std::pair<ASTNodeStatementVar *, ASTNodeStatementVarPtr>>
		  replaced_variables{ };
		/// For that copy: the names only the block has, which the point's
		/// defaults cannot use
		std::vector<std::string> block_only{ };
		/// A CUSTOMIZE block named with AS, an alternative: name is that name,
		/// and it is the type that the block is for only where it is written
		bool is_alternative = false;
		/// On a copy of a point, what its names in ( of ... ) stand for, in a
		/// generic block, e.g. "E = Int64"
		std::string block_with{ };
		/// MEMBER x, in a CUSTOMIZE block: it names the member x of the
		/// point's first type, adds no storage, and carries annotations
		daw::vector<ASTNodeStatementVarPtr> member_lines{ };
		/// For each member line, how many of the block's functions are written
		/// before it, which std.refl.block_items keeps the order with
		std::vector<std::size_t> member_line_function_at{ };

		explicit constexpr ASTNodeStatementClass(
		  daw::string_view class_name ) noexcept
		  : ASTNode( NodeKind::StatementClass )
		  , name( class_name ) {}

		constexpr void append_variable( ASTNodeStatementVarPtr node ) {
			variables.push_back( std::move( node ) );
		}

		constexpr void append_function( ASTNodeStatementFunctionPtr node ) {
			functions.push_back( std::move( node ) );
		}

		constexpr void append_operator( ASTNodeStatementOperatorPtr node ) {
			operators.push_back( std::move( node ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"class","identifier":"{}","layout":"{}","variables":{},"functions":{},"operators":{}}})",
			  name,
			  layout == ClassLayout::C         ? "c"
			  : layout == ClassLayout::Union   ? "union"
			  : layout == ClassLayout::Variant ? "variant"
			                                   : "compiler",
			  ast::to_json( variables ),
			  ast::to_json( functions ),
			  ast::to_json( operators ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;
	};

	using ASTNodeStatementClassPtr = daw::unique_ptr<ASTNodeStatementClass>;
} // namespace daw::basically::ast
