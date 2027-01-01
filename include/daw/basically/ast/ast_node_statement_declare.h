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
#include "ast_node_expression_typeid.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <format>
#include <string>

namespace daw::basically::ast {
	/// A parameter of a DECLAREd function:
	/// ident AS Type {MUTABLE} {BYVALUE} {LENGTH ident} {CAPACITY ident}
	struct ASTNodeDeclareParam : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::DeclareParam;
		}

		std::string name;
		ASTNodeExpressionTypeNamePtr type{ };
		bool is_mutable = false;
		/// Type CONST: an INTRINSIC is given a type, as a FUNCTION can be
		bool is_type = false;
		/// A LAYOUT C class that C takes by value, rather than a pointer to it
		bool by_value = false;
		/// The value when a call leaves it out
		ASTNodeExpressionPtr default_value{ };
		std::string length_param{ };
		std::string capacity_param{ };
		/// CFUNCTION( params ) {AS Type}: a C function pointer, given as a
		/// callable that holds nothing.  The function, with no body, has the
		/// signature
		daw::unique_ptr<ASTNode> callback{ };

		explicit constexpr ASTNodeDeclareParam( daw::string_view param_name )
		  : ASTNode( NodeKind::DeclareParam )
		  , name( param_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"identifier":"{}","type":{},"mutable":{},"length":"{}","capacity":"{}"}})",
			  name,
			  ast::to_json( type ),
			  is_mutable,
			  length_param,
			  capacity_param );
		}
	};
	using ASTNodeDeclareParamPtr = daw::unique_ptr<ASTNodeDeclareParam>;

	enum class DeclareSource { Lib, Intrinsic };

	/// DECLARE FUNCTION name LIB "library" {ALIAS "c_name"} ( params ) {AS Type
	/// {LENGTH param} {FREE function}} DECLARE FUNCTION name INTRINSIC
	/// "intrinsic" ( params ) {AS Type}
	struct ASTNodeStatementDeclare : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementDeclare;
		}

		std::string name;
		DeclareSource source;
		/// The library for LIB, the intrinsic's name for INTRINSIC
		std::string source_name;
		std::string c_name{ };
		daw::vector<ASTNodeDeclareParamPtr> params{ };
		ASTNodeExpressionTypeNamePtr result_type{ };
		/// For an array result, the parameter that has its number of elements
		std::string result_length{ };
		std::string free_function{ };
		/// For the INTRINSIC "asm" made for an ASM statement: its template, and
		/// LLVM's constraints for its outputs, inputs and clobbers
		std::string asm_template{ };
		std::string asm_constraints{ };
		/// DECLARE VAR: a variable of a C library, which is only read
		bool is_variable = false;
		/// A variable's type, set by the checking pass
		ASTNodeExpressionTypeName const *checked_type = nullptr;

		explicit constexpr ASTNodeStatementDeclare( daw::string_view func_name,
		                                            DeclareSource src,
		                                            daw::string_view src_name )
		  : ASTNode( NodeKind::StatementDeclare )
		  , name( func_name )
		  , source( src )
		  , source_name( src_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"declare","variable":{},"identifier":"{}","source":"{}","source name":"{}","c name":"{}","params":{},"result type":{},"free":"{}"}})",
			  is_variable,
			  name,
			  source == DeclareSource::Lib ? "lib" : "intrinsic",
			  source_name,
			  c_name,
			  ast::to_json( params ),
			  ast::to_json( result_type ),
			  free_function );
		}
	};
	using ASTNodeStatementDeclarePtr = daw::unique_ptr<ASTNodeStatementDeclare>;
} // namespace daw::basically::ast
