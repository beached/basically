// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast.h"
#include "daw/basically/sources.h"
#include "operator_type.h"

#include <daw/daw_not_null.h>
#include <daw/daw_string_view.h>
#include <daw/vector.h>
#include <format>
#include <string_view>

#include <algorithm>
#include <cassert>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace daw::basically::parser {
	struct function_definition_item {
		std::string name;
		std::string class_name;
		daw::not_null<ast::ASTNodeStatementFunction const *> node;
	};

	struct function_call_item {
		std::string name;
		std::string class_name;
		daw::not_null<ast::ASTNodeExpressionFunctionCall const *> node;
	};

	struct operator_reg_item {
		unsigned precedence;
		std::string name;
		operator_type type;

		constexpr operator_reg_item( daw::string_view op_name,
		                             operator_type op_type, unsigned op_precedence )
		  : precedence( op_precedence )
		  , name( op_name )
		  , type( op_type ) {}

		constexpr auto operator<=>( operator_reg_item const & ) const = default;
	};

	struct operator_item {
		operator_reg_item reg_item;
		ast::ASTNodeStatementOperatorPtr op{ };

		explicit constexpr operator_item( operator_reg_item item ) noexcept
		  : reg_item( item ) {}
		explicit constexpr operator_item(
		  operator_reg_item item, ast::ASTNodeStatementOperatorPtr op_ptr ) noexcept
		  : reg_item( item )
		  , op( std::move( op_ptr ) ) {
			assert( op and "Unexpected null" );
		}

		constexpr auto operator<=>( operator_item const &rhs ) const {
			// clang-format off
			return reg_item <=> rhs.reg_item;
			// clang-format on
		}
	};

	struct parser_state {
		daw::vector<operator_item> operators{ };
		daw::vector<function_call_item> function_calls{ };
		daw::vector<function_definition_item> function_definitions{ };
		std::string current_class{ };
		/// Whether the class being parsed is a CUSTOMIZABLE CLASS, whose
		/// functions need no body
		bool in_point = false;
		/// The same, for a CUSTOMIZE block
		bool in_block = false;
		/// Which source is being parsed, for the lines of nodes
		ast::SourceFile file = ast::SourceFile::Program;
		/// Every namespace, by its full name, and each of the names it is inside,
		/// e.g. std and std.io.  Found before parsing, so they can be used first
		std::set<std::string> namespaces{ };
		/// The namespaces being parsed, innermost last
		std::vector<std::string> namespace_stack{ };
		/// ALIAS name = a namespace
		std::map<std::string, std::string> namespace_aliases{ };
		/// How many loops enclose the current statement, for BREAK and CONTINUE
		unsigned loop_depth = 0;
		/// How many CATCH blocks enclose the current statement, for THROW
		/// without a value
		unsigned catch_depth = 0;
		/// How many (), [] or {} brackets enclose the current expression, where
		/// newlines are allowed
		unsigned bracket_depth = 0;
		/// Declarations made while parsing, such as the INTRINSIC of each ASM
		/// statement, added to the top level afterwards
		daw::vector<ast::ASTNodePtr> generated{ };
		/// Whether the program can use the prelude's reserved names and
		/// intrinsics, to test them
		bool allow_reserved = false;
		/// The blocks being parsed, innermost last: the words that end each and
		/// the line it starts on, for errors about a block that is not ended
		std::vector<std::pair<std::string, std::uint32_t>> open_blocks{ };
		/// The line of the statement being parsed, where a block it has starts
		std::uint32_t statement_line = 0;
		/// The CONSTs declared in classes, as Class.name with the class's
		/// namespace, so that Class.name is known to be a single name
		std::set<std::string> class_constants{ };
		/// The ALIASes declared in classes, in the same way
		std::set<std::string> class_aliases{ };
		/// The library being parsed, or empty for the program and the prelude
		std::string library{ };
		/// The full names of what is declared at the top level of what is being
		/// parsed.  In a namespace, they can be used without it.  Empty for the
		/// prelude, which always uses full names
		std::set<std::string> declared{ };
		/// The generic ALIASes that are only another name, ALIAS A( of T ) =
		/// B( of T ): the B that each A was written with, and A's namespace
		std::map<std::string, std::pair<std::string, std::string>> type_forwards{ };
		/// The same for ALIAS A = B, which are other names only when B is a class
		std::map<std::string, std::pair<std::string, std::string>>
		  plain_forwards{ };
		/// The top level names that this file can see, to find the B
		std::set<std::string> forward_targets{ };
		/// Those of them that are classes
		std::set<std::string> forward_classes{ };
		/// The full names that are PRIVATE, which only code in their namespace can
		/// use, of what is being parsed and what the file imports
		std::set<std::string> private_names{ };
		/// For which library that comes with the compiler has a name
		daw::basically::sources const *sources = nullptr;
		/// The libraries this file imports, for those that come with the compiler
		std::map<std::string, bool> libraries{ };
		/// The full names, and the namespaces, that only libraries this file does
		/// not import have, and one of the libraries
		std::map<std::string, std::string> not_imported{ };
		std::map<std::string, std::string> not_imported_namespaces{ };
		/// The variables, parameters and class members of the declaration being
		/// parsed, which hide the names in the namespace
		std::set<std::string> locals{ };
		/// How many ASM statements there are, which names their INTRINSICs
		std::size_t asm_count = 0;
		/// Whether something other than an IMPORT has been parsed in this file
		bool imports_ended = false;

		/// Given each syntax error, when parsing is to carry on after one
		std::function<void( impl::compile_error const & )> on_error{ };
		/// Whether any was
		bool has_errors = false;

		parser_state( ) = default;

		[[nodiscard]] constexpr std::optional<operator_reg_item>
		find_op( daw::string_view name, operator_type op_type ) const {
			for( auto const &op : operators ) {
				if( name == op.reg_item.name and op.reg_item.type == op_type ) {
					return op.reg_item;
				}
			}
			return { };
		}

		[[nodiscard]] constexpr std::optional<operator_reg_item>
		find_op( daw::string_view name ) const {
			for( auto const &op : operators ) {
				if( name == op.reg_item.name ) {
					return op.reg_item;
				}
			}
			return { };
		}

		constexpr void sort_operators( ) {
			std::sort( std::data( operators ), daw::data_end( operators ) );
		}

		/// Registers an operator.  An operator can be defined more than once, for
		/// different types, but always with the same precedence
		constexpr void register_operator_def( daw::string_view name,
		                                      operator_type op_type,
		                                      unsigned precedence ) {
			if( auto existing = find_op( name, op_type ); existing ) {
				daw_fail_if( existing->precedence != precedence,
				             "An operator must have the same precedence everywhere it "
				             "is defined" );
				return;
			}
			operators.emplace_back( operator_reg_item{ name, op_type, precedence } );
			sort_operators( );
		}

		/// Registers a prelude operator from its definition
		constexpr void
		register_operator_def( ast::ASTNodeStatementOperator const &op ) {
			auto const op_type = op.m_func->params.size( ) == 1
			                       ? operator_type::Prefix
			                       : operator_type::Infix;
#if defined( DAW_SHOW_OPERATOR_REGISTRATION )
			if( not DAW_IS_CONSTANT_EVALUATED( ) ) {
				std::cout << "json\n" << op.to_json( ) << "\n\n";
			}
#endif
			register_operator_def( op.m_func->name, op_type, op.precedence( ) );
		}

		constexpr void
		register_function_call( ast::ASTNodeExpressionFunctionCall const &fc ) {
			function_calls.emplace_back( function_call_item{
			  .name = fc.identifier, .class_name = current_class, .node = &fc } );
		}

		constexpr void register_function_definition(
		  ast::ASTNodeStatementFunctionUser const &fdef ) {
			function_definitions.emplace_back( function_definition_item{
			  .name = fdef.name, .class_name = current_class, .node = &fdef } );
		}

		/// The prefix of the names declared in the current namespace, e.g. std.io.
		[[nodiscard]] std::string prefix( ) const {
			return namespace_stack.empty( ) ? std::string( )
			                                : namespace_stack.back( ) + ".";
		}

		/// The names of types and numbers of the declaration being parsed, so that
		/// T.N is known to be a number of the class that T is
		std::set<std::string> type_names{ };

		/// The names of the ALIASes parsed so far, so that Name.Max is known to be
		/// the highest value of the type that Name is
		std::set<std::string> alias_names{ };

		/// A variable or parameter of a block still being parsed, which has not
		/// been looked at for a use
		struct declared_local {
			std::string name;
			bool is_parameter;
			impl::source_location where;
			/// The tokens after its declaration
			LexValue const *first;
		};
		std::vector<declared_local> unchecked_locals{ };
		/// The variables and parameters that are never used
		std::vector<parse_warning> warnings{ };
		std::size_t ignored_count = 0;

		/// The name of a FOR counter written _, which nothing else can refer to
		[[nodiscard]] std::string ignored_name( ) {
			return std::format( "$ignored.{}", ignored_count++ );
		}

		void add_local( std::string name ) {
			type_names.erase( name );
			alias_names.erase( name );
			// Only names in a namespace are looked up in it
			if( not declared.empty( ) or type_forwards.contains( name ) or
			    plain_forwards.contains( name ) ) {
				locals.insert( std::move( name ) );
			}
		}

		/// What a name used by itself stands for: a name in the namespace it is
		/// used in, or in one that is in, or itself
		[[nodiscard]] std::string in_namespace( std::string const &name ) const {
			if( declared.empty( ) or locals.contains( name ) ) {
				return name;
			}
			auto space = namespace_stack.empty( ) ? library : namespace_stack.back( );
			while( not space.empty( ) ) {
				auto full = space + "." + name;
				if( declared.contains( full ) or own_namespaces.contains( full ) ) {
					return full;
				}
				auto const dot = space.rfind( '.' );
				space =
				  dot == std::string::npos ? std::string( ) : space.substr( 0, dot );
			}
			return name;
		}
		/// The namespaces of what is being parsed, without those it imports
		std::set<std::string> own_namespaces{ };

		/// global.Name is Name at the top level, whatever nearer name hides it
		static constexpr std::string_view global_prefix = "global.";

		/// Whether name is PRIVATE to a namespace that what is being parsed is not
		/// in.  Everything is in the top level
		[[nodiscard]] bool is_private_here( std::string const &name ) const {
			auto const dot = name.rfind( '.' );
			if( dot == std::string::npos or not private_names.contains( name ) ) {
				return false;
			}
			if( namespace_stack.empty( ) ) {
				return true;
			}
			auto const space = std::string_view( name ).substr( 0, dot );
			std::string_view const here = namespace_stack.back( );
			return not(
			  here.starts_with( space ) and
			  ( here.size( ) == space.size( ) or here[space.size( )] == '.' ) );
		}

		/// The name that a generic ALIAS which is only another name stands for,
		/// or name itself, so that the class can be used by either in every way
		[[nodiscard]] std::string forwarded( std::string name,
		                                     std::size_t depth = 0,
		                                     bool is_global = false ) const {
			// Bounded, so that ALIASes of each other are left to the checker
			if( depth > type_forwards.size( ) + plain_forwards.size( ) or
			    ( not is_global and locals.contains( name ) ) or
			    is_private_here( name ) ) {
				return name;
			}
			auto const generic = type_forwards.find( name );
			bool const is_generic = generic != type_forwards.end( );
			auto const plain =
			  is_generic ? plain_forwards.end( ) : plain_forwards.find( name );
			if( not is_generic and plain == plain_forwards.end( ) ) {
				return name;
			}
			auto target =
			  forward_target( is_generic ? generic->second : plain->second );
			// What this file cannot name is left to the ALIAS itself
			if( not forward_targets.contains( target ) or
			    is_private_here( target ) ) {
				return name;
			}
			target = forwarded( std::move( target ), depth + 1, true );
			// A plain ALIAS of anything but a class is left as it is
			if( not is_generic and not forward_classes.contains( target ) ) {
				return name;
			}
			return target;
		}

		/// The full name of the B of a forward, looked up from A's namespace
		[[nodiscard]] std::string
		forward_target( std::pair<std::string, std::string> const &forward ) const {
			auto const &[written, space] = forward;
			if( written.starts_with( global_prefix ) ) {
				return written.substr( global_prefix.size( ) );
			}
			for( auto outer = space; not outer.empty( ); ) {
				if( auto full = outer + "." + written;
				    forward_targets.contains( full ) ) {
					return full;
				}
				auto const dot = outer.rfind( '.' );
				outer =
				  dot == std::string::npos ? std::string( ) : outer.substr( 0, dot );
			}
			return written;
		}

		constexpr void enter_class( daw::string_view name ) {
			assert( current_class.empty( ) );
			current_class = static_cast<std::string>( name );
		}

		constexpr void exit_class( daw::string_view name ) {
			assert( current_class == name );
			current_class = { };
		}
	};

	/// Warns of the variables and parameters declared while this exists that no
	/// later token names.  Looking at the tokens, not the checked program, finds
	/// a use in code made for one type, or left out for this target
	struct unused_scope {
		parser_state &state;
		lexer_range const &lex_parts;
		std::size_t first_local;

		explicit unused_scope( parser_state &s, lexer_range const &parts )
		  : state( s )
		  , lex_parts( parts )
		  , first_local( s.unchecked_locals.size( ) ) {}

		~unused_scope( ) {
			auto const *const last = lex_parts.data( );
			while( state.unchecked_locals.size( ) > first_local ) {
				auto const &local = state.unchecked_locals.back( );
				if( not is_named( local.name, local.first, last ) ) {
					state.warnings.push_back(
					  parse_warning{ local.is_parameter
					                   ? std::format( "The parameter {0} is never used.  "
					                                  "Name it _ if that is meant",
					                                  local.name )
					                   : std::format( "The variable {0} is never used.  "
					                                  "Write _ = {0} if that is meant",
					                                  local.name ),
					                 local.where } );
				}
				state.unchecked_locals.pop_back( );
			}
		}

		unused_scope( unused_scope const & ) = delete;
		unused_scope &operator=( unused_scope const & ) = delete;

	private:
		[[nodiscard]] static bool is_named( std::string_view name,
		                                    LexValue const *first,
		                                    LexValue const *last ) {
			for( auto const *it = first; it < last; ++it ) {
				// After one . is a member's name; after ... is a pack being passed on.
				// A declaration has a token before it, so it[-2] exists
				if( it->type == LexTypes::Identifier and
				    std::string_view( it->part.data( ), it->part.size( ) ) == name and
				    ( it[-1].type != LexTypes::Dot or it[-2].type == LexTypes::Dot ) ) {
					return true;
				}
			}
			return false;
		}
	};

	/// The names declared while this exists end with it
	struct locals_scope {
		parser_state &state;
		std::set<std::string> saved;

		explicit locals_scope( parser_state &s )
		  : state( s )
		  , saved( s.locals ) {}

		~locals_scope( ) {
			state.locals = std::move( saved );
		}

		locals_scope( locals_scope const & ) = delete;
		locals_scope &operator=( locals_scope const & ) = delete;
	};
} // namespace daw::basically::parser
