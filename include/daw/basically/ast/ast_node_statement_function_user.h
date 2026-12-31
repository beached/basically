// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_block.h"
#include "ast_node_statement_function.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <string>

namespace daw::basically::ast {
	struct ASTNodeExpressionFunctionCall;

	struct ASTNodeStatementFunctionUser : ASTNodeStatementFunction {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::StatementFunctionUser;
		}

		struct Contract {
			ASTNodeExpressionPtr condition;
			bool post;
			ASTNodeExpressionPtr message{ };
			std::vector<ASTNodeExpressionPtr> message_args{ };
			std::string condition_text{ };
			std::string format{ };
			std::vector<ASTNodeStatementFunctionParam const *> parameters{ };
			std::vector<ASTNodeStatementFunctionParam const *> message_parameters{ };
			std::vector<ASTNodeExpressionFunctionCall const *> old_exprs{ };
			std::vector<ASTNodeExpressionFunctionCall const *> message_old_exprs{ };
			// False when Post reads a by-value parameter changed by the body.
			bool caller_visible = true;
			bool uses_string_size = false;
			bool assumable = true;
		};
		std::vector<Contract> contracts{ };
		ASTNodeStatementFunctionParamPtr contract_result{ };
		bool is_contract_getter = false;
		/// A function of a CUSTOMIZABLE CLASS with no body, which every block
		/// has to have
		bool is_required = false;
		/// A default of a CUSTOMIZABLE CLASS, in the copy made for types
		bool from_point = false;
		/// AS Type FROM a, b: the parameters and members a view result views
		std::vector<std::string> view_from{ };
		/// Set by the checking pass when a view result views the object, which
		/// is then passed by reference
		bool views_object = false;
		/// Compile-time @expr annotations on this function
		daw::vector<ASTNodeExpressionPtr> annotations{ };
		ASTNodeBlockPtr body{ };
		/// For a std.Function's operator (): every way through its body returns or
		/// stops the program, so its end is never reached
		bool end_unreachable = false;
		/// What calls a std.Function's target: it is told where the std.Function
		/// was called from, as the library's functions are, so that a failed Pre of
		/// the target can say
		bool passes_caller_place = false;

		explicit constexpr ASTNodeStatementFunctionUser(
		  daw::string_view func_name )
		  : ASTNodeStatementFunction( NodeKind::StatementFunctionUser, func_name ) {
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			std::string clauses = "[";
			for( auto const &c : contracts ) {
				if( clauses.size( ) > 1 ) {
					clauses += ",";
				}
				clauses += std::format( R"({{"{}":{}}})",
				                        c.post ? "Post" : "Pre",
				                        ast::to_json( c.condition ) );
			}
			clauses += "]";
			return std::format(
			  R"({{"type":"user function","identifier":"{}","access":"{}","unsafe":{},"params":{},"result type":{},"where":{},"contracts":{},"body":{}}})",
			  name,
			  to_string( access ),
			  is_unsafe,
			  ast::to_json( params ),
			  ast::to_json( result_type ),
			  ast::to_json( where ),
			  clauses,
			  ast::to_json( body->body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeStatementFunctionUser>( name );
			result->end_line = end_line;
			result->is_required = is_required;
			result->from_point = from_point;
			result->view_from = view_from;
			for( auto const &param : params ) {
				result->params.push_back( clone_node( param ) );
			}
			result->result_type = clone_node( result_type );
			result->access = access;
			result->is_unsafe = is_unsafe;
			result->is_cold = is_cold;
			result->is_noinline = is_noinline;
			result->is_implicit = is_implicit;
			result->is_macro = is_macro;
			result->is_exported = is_exported;
			result->export_name = export_name;
			result->intrinsic = intrinsic;
			result->asm_template = asm_template;
			result->asm_constraints = asm_constraints;
			result->foreign_name = foreign_name;
			result->foreign_library = foreign_library;
			result->foreign_result_length = foreign_result_length;
			result->foreign_free = foreign_free;
			result->foreign_c_string_result = foreign_c_string_result;
			result->foreign_lengths = foreign_lengths;
			result->owner = owner;
			result->is_constructor = is_constructor;
			result->is_destructor = is_destructor;
			result->type_params = type_params;
			result->number_params = number_params;
			result->type_bindings = type_bindings;
			result->where = clone_node( where );
			for( auto const &c : contracts ) {
				std::vector<ASTNodeExpressionPtr> cloned_args{ };
				cloned_args.reserve( c.message_args.size( ) );
				for( auto const &arg : c.message_args ) {
					cloned_args.push_back( clone_node( arg ) );
				}
				result->contracts.push_back( { clone_node( c.condition ),
				                               c.post,
				                               clone_node( c.message ),
				                               std::move( cloned_args ),
				                               c.condition_text } );
			}
			for( auto const &a : annotations ) {
				result->annotations.push_back( clone_node( a ) );
			}
			result->body = clone_node( body );
			return result;
		}
	};
	using ASTNodeStatementFunctionUserPtr =
	  daw::unique_ptr<ASTNodeStatementFunctionUser>;

} // namespace daw::basically::ast
