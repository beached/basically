// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "parser_internal.h"

#include "daw/basically/check/types.h"

namespace daw::basically::parser::detail {
	[[nodiscard]] bool is_integer_name( std::string_view name ) {
		constexpr std::string_view names[] = { "Int8",
		                                       "Int16",
		                                       "Int32",
		                                       "Int64",
		                                       "Int128",
		                                       "UInt8",
		                                       "UInt16",
		                                       "UInt32",
		                                       "UInt64",
		                                       "UInt128" };
		return std::find( std::begin( names ), std::end( names ), name ) !=
		       std::end( names );
	}
	/// A name that starts with a namespace, or an ALIAS of one, is the whole
	/// dotted name, e.g. std.io.File.  first has been consumed
	[[nodiscard]] std::string qualified_name( lexer_range &lex_parts,
	                                          parser_state const &state,
	                                          std::string first ) {
		// global.Name starts at the top level
		bool const is_global = first == "global" and
		                       lex_parts[0].type == LexTypes::Dot and
		                       lex_parts[1].type == LexTypes::Identifier;
		if( is_global ) {
			lex_parts.remove_prefix( );
			first = std::string( lex_parts.pop_front( ).part );
		}
		if( auto it = state.namespace_aliases.find( first );
		    it != state.namespace_aliases.end( ) ) {
			first = it->second;
		} else if( is_global ) {
			first = state.forwarded( std::move( first ), 0, true );
		} else {
			first = state.forwarded( state.in_namespace( first ) );
		}
		// Unlike the other built in types, Any is only in std
		if( first == "Any" and not state.locals.contains( first ) and
		    not state.declared.contains( first ) ) {
			// The library's own code can leave std. off
			daw_fail_if( not ast::is_system( state.file ),
			             "Any is in std: write std.Any" );
			first = "std.Any";
		}
		auto const not_imported = []( std::string const &name,
		                              std::string const &library ) {
			impl::do_error( std::format(
			  "{} {} this file does not import.  Add: import {}",
			  name,
			  name == library ? std::string( "is a library that" )
				                : std::format( "is in library {}, which", library ),
			  library ) );
		};
		if( auto it = state.not_imported_namespaces.find( first );
		    it != state.not_imported_namespaces.end( ) and
		    not state.namespaces.contains( first ) and
		    not state.locals.contains( first ) and
		    lex_parts[0].type == LexTypes::Dot ) {
			not_imported( first, it->second );
		}
		auto check_imported = [&] {
			if( ast::is_system( state.file ) ) {
				return;
			}
			auto const library =
			  std::string( state.sources->system_library_of( first ) );
			if( library.empty( ) ) {
				return;
			}
			auto const it = state.libraries.find( library );
			daw_fail_if( it == state.libraries.end( ) or not it->second,
			             first == library
			               ? std::format( "{0} is a library that this file does not "
			                              "import.  Add: import {0}",
			                              first )
			               : std::format( "{0} is in {1}, which this file does not "
			                              "import.  Add: import {1}",
			                              first,
			                              library ) );
		};
		while( state.namespaces.contains( first ) ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Dot or
			               lex_parts[1].type != LexTypes::Identifier,
			             first + " is a namespace.  Use a name in it, e.g. " + first +
			               ".Name" );
			lex_parts.remove_prefix( );
			auto const part = std::string( lex_parts.pop_front( ).part );
			// The built in types are in std, and are also global
			auto info = check::type_info{ check::TypeKind::Boolean, 0 };
			if( first == "std" and check::builtin_type_info( part, info ) ) {
				first = part;
			} else {
				first += "." + part;
			}
		}
		// And ns.Name, for one in a namespace
		first = state.forwarded( std::move( first ), 0, is_global );
		check_imported( );
		auto take_part = [&] {
			lex_parts.remove_prefix( );
			first += "." + std::string( lex_parts.pop_front( ).part );
		};
		bool const is_member = lex_parts.size( ) > 2 and
		                       lex_parts[0].type == LexTypes::Dot and
		                       lex_parts[1].type == LexTypes::Identifier;
		// T.N or T.U.N, for what the class that T is was given in ( of ... ), and
		// Class.name, for an ALIAS in a class.  T is a type, so T.N( ... ) makes a
		// T.N
		if( is_member and ( state.type_names.contains( first ) or
		                    state.class_aliases.contains(
		                      first + "." + std::string( lex_parts[1].part ) ) ) ) {
			take_part( );
			// T.U.N( ... ) can also call a member function of a CONST, T.U, which the
			// checking pass knows
			while( lex_parts.size( ) > 2 and lex_parts[0].type == LexTypes::Dot and
			       lex_parts[1].type == LexTypes::Identifier and
			       lex_parts[2].type != LexTypes::LeftBracket ) {
				take_part( );
			}
		}
		// Int32.Max and Int32.Min, or those of an ALIAS of a type
		if( is_member and lex_parts[0].type == LexTypes::Dot and
		    ( lex_parts[1].part == "Max" or lex_parts[1].part == "Min" ) and
		    lex_parts[2].type != LexTypes::LeftBracket and
		    ( state.alias_names.contains( first ) or
		      ( is_integer_name( first ) and
		        not state.locals.contains( first ) ) ) ) {
			take_part( );
		}
		// M.name, for a CONST of a CUSTOMIZABLE CLASS, where M is an ALIAS of one
		// of its copies
		if( lex_parts.size( ) > 2 and lex_parts[0].type == LexTypes::Dot and
		    lex_parts[1].type == LexTypes::Identifier and
		    lex_parts[2].type != LexTypes::LeftBracket and
		    ( state.alias_names.contains( first ) or
		      state.class_constants.contains( "as:" +
		                                      state.in_namespace( first ) ) ) and
		    state.class_constants.contains( "." +
		                                    std::string( lex_parts[1].part ) ) ) {
			lex_parts.remove_prefix( );
			first += "." + std::string( lex_parts.pop_front( ).part );
		}
		// Class.name, for a CONST in a class
		if( lex_parts[0].type == LexTypes::Dot and
		    lex_parts[1].type == LexTypes::Identifier and
		    state.class_constants.contains( first + "." +
		                                    std::string( lex_parts[1].part ) ) ) {
			lex_parts.remove_prefix( );
			first += "." + std::string( lex_parts.pop_front( ).part );
		}
		if( not state.private_names.empty( ) ) {
			// Also a CONST of a private class
			for( auto end = first.find( '.' ); end != std::string::npos; ) {
				end = first.find( '.', end + 1 );
				auto const name = first.substr( 0, end );
				daw_fail_if( state.is_private_here( name ),
				             std::format( "{} is private to namespace {}",
				                          name,
				                          name.substr( 0, name.rfind( '.' ) ) ) );
			}
		}
		if( not state.not_imported.empty( ) and
		    not state.locals.contains( first ) ) {
			for( auto end = first.find( '.' ); end != std::string::npos; ) {
				end = first.find( '.', end + 1 );
				auto const it = state.not_imported.find( first.substr( 0, end ) );
				if( it != state.not_imported.end( ) ) {
					not_imported( it->first, it->second );
				}
			}
		}
		if( is_global and first.find( '.' ) == std::string::npos and
		    state.locals.contains( first ) ) {
			first.insert( 0, parser_state::global_prefix );
		}
		return first;
	}
	/// The std.refl query that the tokens start with, such as "typeof", without
	/// using the tokens, or empty
	[[nodiscard]] std::string peek_reflection( lexer_range lex_parts,
	                                           parser_state const &state ) {
		if( lex_parts[0].type != LexTypes::Identifier or
		    not state.namespaces.contains( "std.refl" ) ) {
			return { };
		}
		auto first = std::string( lex_parts.pop_front( ).part );
		if( auto it = state.namespace_aliases.find( first );
		    it != state.namespace_aliases.end( ) ) {
			first = it->second;
		}
		if( not state.namespaces.contains( first ) ) {
			return { };
		}
		auto const name = qualified_name( lex_parts, state, std::move( first ) );
		if( not name.starts_with( reflection_prefix ) or
		    lex_parts[0].type != LexTypes::LeftBracket ) {
			return { };
		}
		return name == stack_trace_function
		         ? std::string( )
		         : name.substr( reflection_prefix.size( ) );
	}
	/// std.refl.query( ... ), whose name has been used.  Queries about types
	/// take a type, and the others expressions
	[[nodiscard]] ast::ASTNodeExpressionReflectionPtr
	parse_reflection( lexer_range &lex_parts, parser_state &state,
	                  std::string const &query ) {
		struct known {
			std::string_view name;
			std::size_t arguments;
			bool takes_type;
		};
		constexpr known queries[] = { { "typeof", 1, false },
		                              { "typename", 1, false },
		                              { "has_member", 2, false },
		                              { "members", 1, true },
		                              { "all_members", 1, true },
		                              { "member_functions", 1, true },
		                              { "all_member_functions", 1, true },
		                              { "member", 2, false },
		                              { "member_count", 1, true },
		                              { "all_member_count", 1, true },
		                              { "member_line_count", 1, true },
		                              { "enumerators", 1, true },
		                              { "is_enum", 1, true },
		                              { "underlying_type", 1, true },
		                              { "annotations", 1, false },
		                              { "has_annotation", 2, false },
		                              { "annotation", 2, false },
		                              { "elementtype", 1, true },
		                              { "rank", 1, true },
		                              { "extent", 2, false },
		                              { "is_fixed_array", 1, true },
		                              { "is_valid", 1, false },
		                              { "is_class", 1, true },
		                              { "is_union", 1, true },
		                              { "has_invariant", 1, true },
		                              { "is_variant", 1, true },
		                              { "alternatives", 1, true },
		                              { "alternative_count", 1, true },
		                              { "has_payload", 1, false },
		                              { "is_alternative", 2, false },
		                              { "payload", 2, false },
		                              { "make_alternative", 3, false },
		                              { "is_instantiation_of", 2, false },
		                              { "evaluate", 1, false },
		                              { "can_evaluate", 1, false },
		                              { "value", 1, true },
		                              { "is_copyable", 1, true },
		                              { "bits", 1, true },
		                              { "sizeof", 1, false },
		                              { "alignof", 1, false },
		                              { "is_sendable", 1, true },
		                              { "is_readonly", 1, false },
		                              { "is_private", 1, false },
		                              { "constructors", 1, true },
		                              { "all_constructors", 1, true },
		                              { "member_lines", 1, true },
		                              { "block_items", 1, true },
		                              { "is_member_line", 1, false },
		                              { "is_customized", 1, true },
		                              { "customized_type", 1, true },
		                              { "overloads", 1, false },
		                              { "parameters", 1, false },
		                              { "parameter_count", 1, false },
		                              { "result_type", 1, false },
		                              { "has_result", 1, false },
		                              { "is_mutable", 1, false },
		                              { "has_default", 1, false },
		                              { "has_type", 1, false } };
		auto const *q = std::find_if(
		  std::begin( queries ), std::end( queries ), [&]( known const &k ) {
			  return k.name == query;
		  } );
		daw_fail_if(
		  q == std::end( queries ),
		  std::format( "std.refl.{} is not a reflection query.  They are typeof, "
			             "typename, has_member, members, all_members, "
			             "member_functions, all_member_functions, "
		    "member, member_count, all_member_count, member_line_count, "
				"enumerators, "
		    "member_lines, block_items, is_member_line, "
		    "is_customized, customized_type, "
		    "underlying_type, annotations, has_annotation, annotation, "
			             "elementtype, rank, extent, is_fixed_array, bits, sizeof, "
		    "alignof, is_class, is_union, has_invariant, "
		    "is_variant, alternatives, alternative_count, has_payload, "
		    "is_alternative, payload, make_alternative, "
			             "is_enum, is_instantiation_of, is_readonly, is_private, "
		    "is_copyable, is_sendable, constructors, "
		    "all_constructors, overloads, parameters, parameter_count, "
		               "result_type, has_result, "
		    "is_mutable, has_default, has_type, is_valid, value, evaluate "
		    "and can_evaluate",
		               query ) );
		auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
		if( query == "annotations" or query == "has_annotation" or
		    query == "annotation" ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
			  lex_parts, state ) );
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::Comma ) ) {
				skip_newlines( lex_parts );
				args.push_back( parse_type( lex_parts, state ) );
				skip_newlines( lex_parts );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             std::format( "Expected ) at end of std.refl.{}", query ) );
			if( query == "annotations" ) {
				daw_fail_if( args.empty( ) or args.size( ) > 2,
				             "std.refl.annotations takes 1 or 2 arguments: ( target ) "
				             "or ( target, AnnotationType )" );
			} else {
				daw_fail_if(
				  args.size( ) != 2,
				  std::format(
				    "std.refl.{} takes 2 arguments: ( target, AnnotationType )",
				    query ) );
			}
		} else if( query == "extent" ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_type( lex_parts, state ) );
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::Comma ) ) {
				skip_newlines( lex_parts );
				args.push_back(
				  parse_expression<LexTypes::RightBracket>( lex_parts, state ) );
				skip_newlines( lex_parts );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) at end of std.refl.extent" );
		} else if( query == "is_instantiation_of" ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_type( lex_parts, state ) );
			skip_newlines( lex_parts );
			expect( lex_parts,
			        LexTypes::Comma,
			        "std.refl.is_instantiation_of takes 2 arguments: ( Type, "
			        "GenericClass )" );
			skip_newlines( lex_parts );
			auto generic_name = qualified_name(
			  lex_parts,
			  state,
			  expect_identifier( lex_parts, "Expected a generic class name" ) );
			args.push_back( daw::make_unique<ast::ASTNodeExpressionTypeName>(
			  std::move( generic_name ) ) );
			skip_newlines( lex_parts );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) at end of std.refl.is_instantiation_of" );
		} else if( query == "make_alternative" ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_type( lex_parts, state ) );
			skip_newlines( lex_parts );
			expect( lex_parts,
			        LexTypes::Comma,
			        "std.refl.make_alternative takes 2 or 3 arguments: ( "
			        "VariantType, alt ) or ( VariantType, alt, value )" );
			skip_newlines( lex_parts );
			args.push_back( parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
			  lex_parts, state ) );
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::Comma ) ) {
				skip_newlines( lex_parts );
				args.push_back(
				  parse_expression<LexTypes::RightBracket>( lex_parts, state ) );
				skip_newlines( lex_parts );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) at end of std.refl.make_alternative" );
		} else if( query == "block_items" ) {
			// A block, and any number of the std.refl.Items wanted
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_type( lex_parts, state ) );
			skip_newlines( lex_parts );
			while( accept( lex_parts, LexTypes::Comma ) ) {
				skip_newlines( lex_parts );
				args.push_back(
				  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts,
					                                                           state ) );
				skip_newlines( lex_parts );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) at end of std.refl.block_items" );
		} else if( q->takes_type ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			args.push_back( parse_type( lex_parts, state ) );
			skip_newlines( lex_parts );
			daw_fail_if(
			  lex_parts.pop_front( ).type != LexTypes::RightBracket,
			  std::format(
			    "std.refl.{} takes a type, such as Int32 or std.refl.typeof( x )",
			    query ) );
			daw_fail_if( args.size( ) != q->arguments,
			             std::format( "std.refl.{} takes {} argument{}",
			                          query,
			                          q->arguments,
			                          q->arguments == 1 ? "" : "s" ) );
		} else {
			args = parse_call_arguments( lex_parts, state );
			daw_fail_if( args.size( ) != q->arguments,
			             std::format( "std.refl.{} takes {} argument{}",
			                          query,
			                          q->arguments,
			                          q->arguments == 1 ? "" : "s" ) );
		}
		return daw::make_unique<ast::ASTNodeExpressionReflection>(
		  query, std::move( args ) );
	}
	/// Whether [], [,] or [const is next, which only follow a type
	[[nodiscard]] bool starts_array_type( lexer_range const &lex_parts ) {
		return lex_parts.size( ) > 1 and
		       lex_parts[0].type == LexTypes::LeftSquareBracket and
		       ( lex_parts[1].type == LexTypes::RightSquareBracket or
		         lex_parts[1].type == LexTypes::Comma or
		         lex_parts[1].type == LexTypes::Const );
	}
	/// Whether a signature's function is next.  A MACRO is not one
	[[nodiscard]] static bool is_signature_start( LexValue const &token ) {
		return token.type == LexTypes::Function and not is_macro_keyword( token );
	}
	/// function( Type {mutable}, ... ) {as Type}
	[[nodiscard]] static ast::ASTNodeExpressionTypeNamePtr
	parse_signature( lexer_range &lex_parts, parser_state &state ) {
		lex_parts.remove_prefix( );
		auto result =
		  daw::make_unique<ast::ASTNodeExpressionTypeName>( "function" );
		result->is_signature = true;
		expect( lex_parts,
		        LexTypes::LeftBracket,
		        "Expected ( after function in a signature" );
		{
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			if( not accept( lex_parts, LexTypes::RightBracket ) ) {
				do {
					skip_newlines( lex_parts );
					result->signature_params.push_back( parse_type( lex_parts, state ) );
					skip_newlines( lex_parts );
					result->signature_mutable.push_back(
					  accept( lex_parts, LexTypes::Mutable ) );
					skip_newlines( lex_parts );
				} while( accept( lex_parts, LexTypes::Comma ) );
				expect( lex_parts,
				        LexTypes::RightBracket,
				        "Expected , or ) after a type in a signature, which has no "
				        "parameter names" );
			}
		}
		if( accept( lex_parts, LexTypes::As ) ) {
			result->signature_result = parse_type( lex_parts, state );
		}
		return result;
	}
	/// Whether ( of Type is next, which only follows a generic class's name.
	/// OF is only a keyword there
	[[nodiscard]] bool starts_type_arguments( lexer_range const &lex_parts ) {
		if( lex_parts.empty( ) or lex_parts[0].type != LexTypes::LeftBracket ) {
			return false;
		}
		std::size_t n = 1;
		while( n < lex_parts.size( ) and
		       lex_parts[n].type == LexTypes::EndOfLine ) {
			++n;
		}
		if( n >= lex_parts.size( ) or not is_word( lex_parts[n], "of" ) ) {
			return false;
		}
		++n;
		while( n < lex_parts.size( ) and
		       lex_parts[n].type == LexTypes::EndOfLine ) {
			++n;
		}
		return n < lex_parts.size( ) and
		       ( lex_parts[n].type == LexTypes::Identifier or
		         lex_parts[n].type == LexTypes::Integer or
		         // ...Ts, in the declaration of a class
		         lex_parts[n].type == LexTypes::Dot or
		         is_signature_start( lex_parts[n] ) );
	}
	/// Whether what is next in ( of ... ) can only be a number.  A name on its
	/// own can be either, which the checking pass knows
	[[nodiscard]] bool starts_number_argument( lexer_range const &lex_parts ) {
		if( lex_parts[0].type != LexTypes::Identifier or
		    is_all_symbols( lex_parts[0].part ) ) {
			return true;
		}
		std::size_t n = 0;
		while( n + 2 < lex_parts.size( ) and
		       lex_parts[n + 1].type == LexTypes::Dot and
		       lex_parts[n + 2].type == LexTypes::Identifier ) {
			n += 2;
		}
		auto const next = lex_parts[n + 1].type;
		if( next == LexTypes::LeftBracket ) {
			return not is_word( lex_parts[n + 2], "of" ) and
			       lex_parts[n].part != "typeof" and
			       lex_parts[n].part != "elementtype" and
			       lex_parts[n].part != "underlying_type" and
			       lex_parts[n].part != "result_type" and
			       lex_parts[n].part != "customized_type";
		}
		return next != LexTypes::Comma and next != LexTypes::RightBracket and
		       next != LexTypes::LeftSquareBracket and next != LexTypes::EndOfLine;
	}
	/// ( of Type{, Type...} ), for a generic class's types
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionTypeNamePtr>
	parse_type_arguments( lexer_range &lex_parts, parser_state &state ) {
		lex_parts.remove_prefix( );
		auto const in_brackets = bracket_scope( state );
		skip_newlines( lex_parts );
		lex_parts.remove_prefix( );
		auto result = daw::vector<ast::ASTNodeExpressionTypeNamePtr>( );
		do {
			skip_newlines( lex_parts );
			if( is_signature_start( lex_parts[0] ) ) {
				result.push_back( parse_signature( lex_parts, state ) );
			} else if( starts_number_argument( lex_parts ) ) {
				auto number = daw::make_unique<ast::ASTNodeExpressionTypeName>( "" );
				number->value =
				  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts,
				                                                             state );
				result.push_back( std::move( number ) );
			} else {
				result.push_back( parse_type( lex_parts, state ) );
			}
			skip_newlines( lex_parts );
		} while( accept( lex_parts, LexTypes::Comma ) );
		expect( lex_parts,
		        LexTypes::RightBracket,
		        "Expected , or ) after a type in ( of ... )" );
		return result;
	}
	/// The array dimensions that can follow a type, and the type.  Each after
	/// the first makes an array of what is before it: Int32[][] is an array of
	/// Int32[]
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type_suffix( lexer_range &lex_parts, parser_state &state,
	                   ast::ASTNodeExpressionTypeNamePtr type ) {
		while( starts_array_type( lex_parts ) ) {
			if( type->rank > 0 or not type->extent_exprs.empty( ) ) {
				auto array = daw::make_unique<ast::ASTNodeExpressionTypeName>( "" );
				array->element = std::move( type );
				type = std::move( array );
			}
			lex_parts.remove_prefix( );
			if( accept( lex_parts, LexTypes::Const ) ) {
				// A fixed array, Type[const 3, 4]: its sizes are constants the
				// checking pass works out
				auto const in_brackets = bracket_scope( state );
				do {
					skip_newlines( lex_parts );
					type->extent_exprs.push_back(
					  parse_expression<LexTypes::Comma, LexTypes::RightSquareBracket>(
					    lex_parts, state ) );
					skip_newlines( lex_parts );
				} while( accept( lex_parts, LexTypes::Comma ) );
				expect( lex_parts,
				        LexTypes::RightSquareBracket,
				        "Expected ] at end of fixed array type" );
				continue;
			}
			type->rank = 1;
			while( accept( lex_parts, LexTypes::Comma ) ) {
				++type->rank;
			}
			expect( lex_parts,
			        LexTypes::RightSquareBracket,
			        "Expected ] at end of array type" );
		}
		return type;
	}
	/// The types named through a type, which end with .Name
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type_members( lexer_range &lex_parts,
	                    ast::ASTNodeExpressionTypeNamePtr type ) {
		while( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Dot and
		       lex_parts[1].type == LexTypes::Identifier ) {
			lex_parts.remove_prefix( );
			auto member = daw::make_unique<ast::ASTNodeExpressionTypeName>(
			  lex_parts.pop_front( ).part );
			member->outer = std::move( type );
			type = std::move( member );
		}
		return type;
	}
	/// Type, Type[] or Type[,].  std.refl.typeof( expression ) and
	/// std.refl.elementtype( Type ) are types too.  is_operand is whether a
	/// member of a value of the type can follow, as in x as Type.member
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type( lexer_range &lex_parts, parser_state &state, bool is_operand ) {
		// FUNCTION is a keyword, so std.Function is the only way to name the type
		daw_fail_if( lex_parts[0].type == LexTypes::Function,
		             "Function is in std: write std.Function" );
		auto name =
		  qualified_name( lex_parts,
		                  state,
		                  expect_identifier( lex_parts, "Expected a type name" ) );
		auto computed = ast::ASTNodeExpressionReflectionPtr( );
		if( name.starts_with( reflection_prefix ) and
		    lex_parts[0].type == LexTypes::LeftBracket ) {
			auto const query = name.substr( reflection_prefix.size( ) );
			daw_fail_if(
			  query != "typeof" and query != "elementtype" and
			    query != "underlying_type" and query != "result_type" and
			    query != "customized_type",
			  std::format(
			    "{} is not a type.  std.refl.typeof, std.refl.elementtype, "
			    "std.refl.underlying_type, std.refl.customized_type and "
			    "std.refl.result_type give types",
			    name ) );
			computed = parse_reflection( lex_parts, state, query );
			name += "( ... )";
		}
		if( not computed and starts_type_arguments( lex_parts ) ) {
			auto result = daw::make_unique<ast::ASTNodeExpressionTypeName>( name );
			result->type_args = parse_type_arguments( lex_parts, state );
			if( not is_operand ) {
				result = parse_type_members( lex_parts, std::move( result ) );
			}
			return parse_type_suffix( lex_parts, state, std::move( result ) );
		}
		while( not is_operand and not computed and lex_parts.size( ) > 1 and
		       lex_parts[0].type == LexTypes::Dot and
		       lex_parts[1].type == LexTypes::Identifier ) {
			// Only a type can be here, so this is an ALIAS in the class it is
			lex_parts.remove_prefix( );
			name += "." + std::string( lex_parts.pop_front( ).part );
		}
		auto result = daw::make_unique<ast::ASTNodeExpressionTypeName>( name );
		result->computed = std::move( computed );
		return parse_type_suffix( lex_parts, state, std::move( result ) );
	}
	/// Parse a &H hexadecimal or &B binary integer literal
	[[nodiscard]] daw::uint128_t
	parse_prefixed_integer( daw::string_view num_str ) {
		daw_fail_if( num_str.size( ) < 3, "Invalid integer literal" );
		bool const is_hex = num_str[1] == 'H';
		unsigned const bits_per_digit = is_hex ? 4U : 1U;
		num_str.remove_prefix( 2 );
		auto const first_significant = num_str.find_first_not_of( '0' );
		daw_fail_if( first_significant != daw::string_view::npos and
		               ( num_str.size( ) - first_significant ) * bits_per_digit >
		                 128U,
		             "Integer literal is too large" );
		auto result = daw::uint128_t{ 0 };
		for( char const c : num_str ) {
			unsigned const digit = [&] {
				if( c >= '0' and c <= '9' ) {
					return static_cast<unsigned>( c - '0' );
				}
				if( c >= 'A' and c <= 'F' ) {
					return static_cast<unsigned>( c - 'A' ) + 10U;
				}
				return static_cast<unsigned>( c - 'a' ) + 10U;
			}( );
			result = ( result << bits_per_digit ) | digit;
		}
		return result;
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_unsigned_literal( daw::uint128_t u, NumericSuffix suffix ) {
		auto make = [&]( auto node ) -> ast::ASTNodeExpressionPtr {
			node->suffix = suffix;
			return node;
		};
		if( u <= 4294967295U ) {
			return make( daw::make_unique<ast::ASTNodeExpressionValueUInt32>(
			  static_cast<std::uint32_t>( u ), ast::IsConstant::Yes ) );
		}
		if( u <= daw::uint128_t{ 18446744073709551615ULL } ) {
			return make( daw::make_unique<ast::ASTNodeExpressionValueUInt64>(
			  static_cast<std::uint64_t>( u ), ast::IsConstant::Yes ) );
		}
		return make( daw::make_unique<ast::ASTNodeExpressionValueUInt128>(
		  u, ast::IsConstant::Yes ) );
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_integer_literal( daw::string_view num_str ) {
		auto const suffix = split_numeric_suffix( num_str );
		if( num_str.starts_with( '&' ) ) {
			// &H1F or &B1010.  The lexer has removed digit separators
			return make_unsigned_literal( parse_prefixed_integer( num_str ), suffix );
		}
		auto u64 = std::uint64_t{ };
		auto const [end, ec] =
		  std::from_chars( num_str.data( ), daw::data_end( num_str ), u64 );
		if( ec == std::errc{ } and end == daw::data_end( num_str ) ) {
			return make_unsigned_literal( u64, suffix );
		}
		constexpr auto max_u128 = ~daw::uint128_t{ 0 };
		constexpr auto max_div_10 = max_u128 / daw::uint128_t{ 10 };
		constexpr auto max_mod_10 =
		  static_cast<unsigned>( max_u128 % daw::uint128_t{ 10 } );
		auto result = daw::uint128_t{ 0 };
		for( char const c : num_str ) {
			auto const digit = static_cast<unsigned>( c - '0' );
			daw_fail_if( result > max_div_10 or
			               ( result == max_div_10 and digit > max_mod_10 ),
			             "Integer literal is too big" );
			result = result * daw::uint128_t{ 10 } + digit;
		}
		return make_unsigned_literal( result, suffix );
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_float_literal( daw::string_view num_str ) {
		auto const suffix = split_numeric_suffix( num_str );
		auto value = 0.0;
		if( suffix == NumericSuffix::F32 ) {
			// Straight from the text, so it is only rounded once
			auto narrow = 0.0F;
			auto const [end, ec] =
			  std::from_chars( num_str.data( ), daw::data_end( num_str ), narrow );
			daw_fail_if( ec == std::errc::result_out_of_range,
			             "Floating point literal is out of range for Float32" );
			daw_fail_if( ec != std::errc{ } or end != daw::data_end( num_str ),
			             "Invalid floating point literal" );
			value = static_cast<double>( narrow );
		} else {
			value = details::parse_float( num_str );
		}
		auto result = daw::make_unique<ast::ASTNodeExpressionValueFloat>(
		  value, ast::IsConstant::Yes );
		result->suffix = suffix;
		return result;
	}
	/// ( {expression{, expression...}} ).  The ( is at the front
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionPtr>
	parse_call_arguments( lexer_range &lex_parts, parser_state &state,
	                      std::string *first_arg_text ) {
		expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
		auto const in_brackets = bracket_scope( state );
		auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
		skip_newlines( lex_parts );
		if( accept( lex_parts, LexTypes::RightBracket ) ) {
			return args;
		}
		while( true ) {
			skip_newlines( lex_parts );
			auto const before_arg = lex_parts;
			// ...name passes a pack's arguments on, and ...expression is the
			// expression for each of them
			if( lex_parts.size( ) > 3 and lex_parts[0].type == LexTypes::Dot and
			    lex_parts[1].type == LexTypes::Dot and
			    lex_parts[2].type == LexTypes::Dot ) {
				lex_parts.remove_prefix( 3 );
				auto expr = parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
				  lex_parts, state );
				if( auto const *id =
				      ast::dyn_cast<ast::ASTNodeIdentifier>( expr.get( ) );
				    id ) {
					args.push_back( daw::make_unique<ast::ASTNodeExpressionPackForward>(
					  id->identifier_name ) );
				} else {
					args.push_back( daw::make_unique<ast::ASTNodeExpressionPackExpand>(
					  std::move( expr ) ) );
				}
			} else {
				args.push_back(
				  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts,
				                                                             state ) );
			}
			if( first_arg_text and args.size( ) == 1 ) {
				*first_arg_text = tokens_text( before_arg, lex_parts );
			}
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::Comma ) ) {
				continue;
			}
			expect(
			  lex_parts, LexTypes::RightBracket, "Expected ) at end of arguments" );
			return args;
		}
	}
	[[nodiscard]] static ast::ASTNodeExpressionPtr
	parse_primary_node( lexer_range &lex_parts, parser_state &state ) {
		switch( lex_parts[0].type ) {
		case LexTypes::Function:
			return parse_lambda( lex_parts, state, false );
		case LexTypes::Unsafe:
			daw_fail_if( lex_parts[1].type != LexTypes::Function,
			             "Unexpected token in expression: unsafe in an expression "
			             "comes before function" );
			lex_parts.remove_prefix( );
			return parse_lambda( lex_parts, state, true );
		case LexTypes::LeftBracket: {
			lex_parts.remove_prefix( );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			auto result =
			  parse_expression<LexTypes::RightBracket>( lex_parts, state );
			expect( lex_parts, LexTypes::RightBracket, "Expected closing bracket" );
			return daw::make_unique<ast::ASTNodeExpressionBracketed>(
			  std::move( result ) );
		}
		case LexTypes::String: {
			auto const raw = is_raw_string( lex_parts[0] );
			auto result = daw::make_unique<ast::ASTNodeExpressionValueString>(
			  expect_string( lex_parts, "Expected string" ), ast::IsConstant::Yes );
			result->escaped = not raw;
			return result;
		}
		case LexTypes::InterpolatedString: {
			// $"a {x:>3}" is std.format( "a {:>3}", x ), with the text as written
			// for its errors
			auto name = daw::make_unique<ast::ASTNodeExpressionValueString>(
			  lex_parts.pop_front( ).part, ast::IsConstant::Yes );
			name->escaped = false;
			auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
			args.push_back( std::move( name ) );
			args.push_back( daw::make_unique<ast::ASTNodeExpressionValueString>(
			  expect_string( lex_parts, "Expected string" ), ast::IsConstant::Yes ) );
			auto const in_brackets = bracket_scope( state );
			while( accept( lex_parts, LexTypes::InterpolationHole ) ) {
				args.push_back(
				  parse_expression<LexTypes::InterpolationHole,
				                   LexTypes::InterpolationEnd>( lex_parts, state ) );
			}
			expect( lex_parts,
			        LexTypes::InterpolationEnd,
			        "Unexpected token after expression in $\"...\"" );
			auto call = make_call( "std.__Format", std::move( args ), state );
			locate( call, state.statement_line, state );
			return call;
		}
		case LexTypes::Integer:
			return parse_integer_literal( lex_parts.pop_front( ).part );
		case LexTypes::Number:
			return parse_float_literal( lex_parts.pop_front( ).part );
		case LexTypes::NaN:
			lex_parts.remove_prefix( );
			return daw::make_unique<ast::ASTNodeExpressionValueFloat>(
			  std::numeric_limits<double>::quiet_NaN( ), ast::IsConstant::Yes );
		case LexTypes::Inf:
			lex_parts.remove_prefix( );
			return daw::make_unique<ast::ASTNodeExpressionValueFloat>(
			  std::numeric_limits<double>::infinity( ), ast::IsConstant::Yes );
		case LexTypes::True:
			lex_parts.remove_prefix( );
			return daw::make_unique<ast::ASTNodeExpressionValueBoolean>(
			  true, ast::IsConstant::Yes );
		case LexTypes::False:
			lex_parts.remove_prefix( );
			return daw::make_unique<ast::ASTNodeExpressionValueBoolean>(
			  false, ast::IsConstant::Yes );
		case LexTypes::LeftCurlyBracket: {
			// Array literal {a, b, c}
			lex_parts.remove_prefix( );
			auto const in_brackets = bracket_scope( state );
			auto elements = daw::vector<ast::ASTNodeExpressionPtr>( );
			skip_newlines( lex_parts );
			if( not accept( lex_parts, LexTypes::RightCurlyBracket ) ) {
				while( true ) {
					skip_newlines( lex_parts );
					elements.push_back(
					  parse_expression<LexTypes::Comma, LexTypes::RightCurlyBracket>(
					    lex_parts, state ) );
					skip_newlines( lex_parts );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						continue;
					}
					expect( lex_parts,
					        LexTypes::RightCurlyBracket,
					        "Expected } at end of array literal" );
					break;
				}
			}
			return daw::make_unique<ast::ASTNodeExpressionArrayLiteral>(
			  std::move( elements ) );
		}
		case LexTypes::Identifier: {
			if( is_bar( lex_parts[0] ) ) {
				return parse_lambda( lex_parts, state, false );
			}
			daw_fail_if( is_word( lex_parts[0], "_" ),
			             "_ ignores a value, so it cannot be read" );
			auto name =
			  qualified_name( lex_parts, state, lex_parts.pop_front( ).part );
			if( ( name == "std.optimization.noinline" or
			      name == "std.optimization.inline" ) and
			    lex_parts[0].type == LexTypes::LeftBracket ) {
				// Not a function, which would only be given the call's result.  It
				// marks the call, which the checking pass makes sure it is
				bool const is_inline = name == "std.optimization.inline";
				lex_parts.remove_prefix( );
				auto const in_brackets = bracket_scope( state );
				skip_newlines( lex_parts );
				auto call =
				  parse_expression<LexTypes::RightBracket>( lex_parts, state );
				skip_newlines( lex_parts );
				expect( lex_parts,
				        LexTypes::RightBracket,
				        is_inline
				          ? "Expected ) after the call in std.optimization.inline"
				          : "Expected ) after the call in std.optimization.noinline" );
				call->line = state.statement_line;
				call->file = state.file;
				if( is_inline ) {
					call->is_always_inline_call = true;
				} else {
					call->is_noinline_call = true;
				}
				return call;
			}
			if( name.starts_with( reflection_prefix ) and
			    name != stack_trace_function and
			    lex_parts[0].type == LexTypes::LeftBracket ) {
				auto const query = name.substr( reflection_prefix.size( ) );
				if( query == "check_class_invariants" ) {
					// A call of a function of the prelude, as it runs the class's
					// checks
					auto call = daw::make_unique<ast::ASTNodeExpressionFunctionCall>(
					  "__check_class_invariants",
					  parse_call_arguments( lex_parts, state ) );
					state.register_function_call( *call );
					return call;
				}
				auto result = parse_reflection( lex_parts, state, query );
				if( ( query == "typeof" or query == "elementtype" or
				      query == "underlying_type" or query == "result_type" or
				      query == "customized_type" ) and
				    starts_array_type( lex_parts ) ) {
					auto type = daw::make_unique<ast::ASTNodeExpressionTypeName>(
					  name + "( ... )" );
					type->computed = std::move( result );
					return parse_type_suffix( lex_parts, state, std::move( type ) );
				}
				return result;
			}
			if( starts_type_arguments( lex_parts ) ) {
				// A generic class for types: Name( of Type )( args ) makes one, and
				// otherwise it is a type
				auto types = parse_type_arguments( lex_parts, state );
				auto type = daw::make_unique<ast::ASTNodeExpressionTypeName>( name );
				type->type_args = std::move( types );
				type = parse_type_members( lex_parts, std::move( type ) );
				bool const constructs = lex_parts[0].type == LexTypes::LeftBracket;
				if( not constructs ) {
					return parse_type_suffix( lex_parts, state, std::move( type ) );
				}
				auto result = daw::make_unique<ast::ASTNodeExpressionFunctionCall>(
				  type->display_name( ), parse_call_arguments( lex_parts, state ) );
				result->constructed = std::move( type );
				return result;
			}
			if( starts_array_type( lex_parts ) ) {
				// Int32[], as the argument of a Type CONST parameter, or before [count]
				return parse_type_suffix(
				  lex_parts,
				  state,
				  daw::make_unique<ast::ASTNodeExpressionTypeName>( name ) );
			}
			if( lex_parts[0].type == LexTypes::LeftBracket ) {
				auto cond_text = std::string( );
				bool const want_text = name == "std.assert" or name == "std.ensure" or
				                       state.alias_names.contains( name );
				auto result = daw::make_unique<ast::ASTNodeExpressionFunctionCall>(
				  name,
				  parse_call_arguments(
				    lex_parts, state, want_text ? &cond_text : nullptr ) );
				result->condition_text = std::move( cond_text );
				state.register_function_call( *result );
				return result;
			}
			return daw::make_unique<ast::ASTNodeIdentifier>( name );
		}
		case LexTypes::Unknown:
		case LexTypes::Alias:
		case LexTypes::As:
		case LexTypes::At:
		case LexTypes::Block:
		case LexTypes::Break:
		case LexTypes::Case:
		case LexTypes::Catch:
		case LexTypes::Class:
		case LexTypes::Variant:
		case LexTypes::Comma:
		case LexTypes::Const:
		case LexTypes::Continue:
		case LexTypes::Declare:
		case LexTypes::Default:
		case LexTypes::Dot:
		case LexTypes::Else:
		case LexTypes::ElseIf:
		case LexTypes::EndBlock:
		case LexTypes::EndClass:
		case LexTypes::EndVariant:
		case LexTypes::EndEnum:
		case LexTypes::Enum:
		case LexTypes::EndFunction:
		case LexTypes::EndIf:
		case LexTypes::EndLoop:
		case LexTypes::EndOfFile:
		case LexTypes::EndOfLine:
		case LexTypes::EndOperator:
		case LexTypes::EndScope:
		case LexTypes::EndSwitch:
		case LexTypes::EndTry:
		case LexTypes::Namespace:
		case LexTypes::EndNamespace:
		case LexTypes::Equal:
		case LexTypes::Finally:
		case LexTypes::For:
		case LexTypes::ForEach:
		case LexTypes::If:
		case LexTypes::In:
		case LexTypes::Intrinsic:
		case LexTypes::Is:
		case LexTypes::LeftSquareBracket:
		case LexTypes::Let:
		case LexTypes::Var:
		case LexTypes::Lib:
		case LexTypes::Loop:
		case LexTypes::Mutable:
		case LexTypes::Next:
		case LexTypes::Operator:
		case LexTypes::OperatorPrecedence:
		case LexTypes::Cache:
		case LexTypes::Private:
		case LexTypes::Public:
		case LexTypes::ReadOnly:
		case LexTypes::Repeat:
		case LexTypes::Return:
		case LexTypes::RightBracket:
		case LexTypes::RightCurlyBracket:
		case LexTypes::RightSquareBracket:
		case LexTypes::StartOfFile:
		case LexTypes::Step:
		case LexTypes::Switch:
		case LexTypes::TailReturn:
		case LexTypes::Then:
		case LexTypes::Throw:
		case LexTypes::To:
		case LexTypes::Try:
		case LexTypes::Until:
		case LexTypes::WEnd:
		case LexTypes::While:
		default:
			impl::do_error( "Unexpected token in expression" );
		}
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_alignment( lexer_range &lex_parts, parser_state &state ) {
		if( not is_word( lex_parts[0], "align" ) or
		    lex_parts[1].type != LexTypes::LeftBracket ) {
			return nullptr;
		}
		lex_parts.remove_prefix( 2 );
		auto const in_brackets = bracket_scope( state );
		skip_newlines( lex_parts );
		auto alignment =
		  parse_expression<LexTypes::RightBracket>( lex_parts, state );
		expect( lex_parts, LexTypes::RightBracket, "Expected ) after alignment" );
		return alignment;
	}
	/// Indexing, calls, member access and AS conversions that follow an
	/// expression
	ast::ASTNodeExpressionPtr parse_primary( lexer_range &lex_parts,
	                                         parser_state &state ) {
		auto const start = here( lex_parts, state );
		auto result = parse_primary_node( lex_parts, state );
		mark( result, start );
		return result;
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_postfix( lexer_range &lex_parts, parser_state &state,
	               ast::ASTNodeExpressionPtr expr ) {
		while( true ) {
			if( state.bracket_depth > 0 ) {
				skip_newlines( lex_parts );
			}
			switch( lex_parts[0].type ) {
			case LexTypes::LeftSquareBracket: {
				auto const start = here( lex_parts, state );
				lex_parts.remove_prefix( );
				auto indices = daw::vector<ast::ASTNodeExpressionPtr>( );
				{
					auto const in_brackets = bracket_scope( state );
					while( true ) {
						skip_newlines( lex_parts );
						indices.push_back(
						  parse_expression<LexTypes::Comma, LexTypes::RightSquareBracket>(
						    lex_parts, state ) );
						skip_newlines( lex_parts );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							continue;
						}
						expect( lex_parts,
						        LexTypes::RightSquareBracket,
						        "Expected ] at end of index" );
						break;
					}
				}
				auto index = daw::make_unique<ast::ASTNodeExpressionIndex>(
				  std::move( expr ), std::move( indices ) );
				index->alignment = parse_alignment( lex_parts, state );
				expr = std::move( index );
				mark( expr, start );
				break;
			}
			case LexTypes::LeftBracket: {
				auto const start = here( lex_parts, state );
				expr = daw::make_unique<ast::ASTNodeExpressionCall>(
				  std::move( expr ), parse_call_arguments( lex_parts, state ) );
				mark( expr, start );
				break;
			}
			case LexTypes::Dot: {
				lex_parts.remove_prefix( );
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				auto const start = here( lex_parts, state );
				auto member =
				  expect_identifier( lex_parts, "Expected a member name after ." );
				if( lex_parts[0].type == LexTypes::LeftBracket ) {
					expr = daw::make_unique<ast::ASTNodeExpressionMethodCall>(
					  std::move( expr ),
					  member,
					  parse_call_arguments( lex_parts, state ) );
				} else {
					expr = daw::make_unique<ast::ASTNodeExpressionMemberAccess>(
					  std::move( expr ), member );
				}
				mark( expr, start );
				break;
			}
			case LexTypes::As: {
				// AS binds tighter than any operator, like a cast
				auto const start = here( lex_parts, state );
				lex_parts.remove_prefix( );
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				expr = daw::make_unique<ast::ASTNodeExpressionConvert>(
				  std::move( expr ), parse_type( lex_parts, state, true ) );
				mark( expr, start );
				break;
			}
			case LexTypes::Unknown:
			case LexTypes::Alias:
			case LexTypes::At:
			case LexTypes::Block:
			case LexTypes::Break:
			case LexTypes::Case:
			case LexTypes::Catch:
			case LexTypes::Class:
			case LexTypes::Variant:
			case LexTypes::Comma:
			case LexTypes::Const:
			case LexTypes::Continue:
			case LexTypes::Declare:
			case LexTypes::Default:
			case LexTypes::Else:
			case LexTypes::ElseIf:
			case LexTypes::EndBlock:
			case LexTypes::EndClass:
			case LexTypes::EndVariant:
			case LexTypes::EndEnum:
			case LexTypes::Enum:
			case LexTypes::EndFunction:
			case LexTypes::EndIf:
			case LexTypes::EndLoop:
			case LexTypes::EndOfFile:
			case LexTypes::EndOfLine:
			case LexTypes::EndOperator:
			case LexTypes::EndScope:
			case LexTypes::EndSwitch:
			case LexTypes::EndTry:
			case LexTypes::Namespace:
			case LexTypes::EndNamespace:
			case LexTypes::Equal:
			case LexTypes::False:
			case LexTypes::Finally:
			case LexTypes::For:
			case LexTypes::ForEach:
			case LexTypes::Function:
			case LexTypes::Identifier:
			case LexTypes::If:
			case LexTypes::In:
			case LexTypes::Inf:
			case LexTypes::Integer:
			case LexTypes::InterpolatedString:
			case LexTypes::InterpolationEnd:
			case LexTypes::InterpolationHole:
			case LexTypes::Intrinsic:
			case LexTypes::Is:
			case LexTypes::LeftCurlyBracket:
			case LexTypes::Let:
			case LexTypes::Var:
			case LexTypes::Lib:
			case LexTypes::Loop:
			case LexTypes::Mutable:
			case LexTypes::NaN:
			case LexTypes::Next:
			case LexTypes::Number:
			case LexTypes::Operator:
			case LexTypes::OperatorPrecedence:
			case LexTypes::Cache:
			case LexTypes::Private:
			case LexTypes::Public:
			case LexTypes::ReadOnly:
			case LexTypes::Repeat:
			case LexTypes::Return:
			case LexTypes::RightBracket:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::StartOfFile:
			case LexTypes::Step:
			case LexTypes::String:
			case LexTypes::Switch:
			case LexTypes::TailReturn:
			case LexTypes::Then:
			case LexTypes::Throw:
			case LexTypes::To:
			case LexTypes::True:
			case LexTypes::Try:
			case LexTypes::Unsafe:
			case LexTypes::Until:
			case LexTypes::WEnd:
			case LexTypes::While:
			default:
				return expr;
			}
		}
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_binary( lexer_range &lex_parts, parser_state &state, unsigned limit ) {
		return parse_binary_rest(
		  lex_parts, state, parse_unary( lex_parts, state ), limit );
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr parse_unary( lexer_range &lex_parts,
	                                                     parser_state &state ) {
		if( auto op = peek_operator( lex_parts, state, operator_type::Prefix );
		    op ) {
			auto const start = here( lex_parts, state );
			if( is_negative_literal( lex_parts, state, *op ) ) {
				// The minus is part of the literal, so AS and other postfix
				// operators apply to the negative value: -128 AS Int8
				lex_parts.remove_prefix( );
				auto negative = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
				  op->name, op->precedence, parse_primary( lex_parts, state ) );
				mark( negative, start );
				return parse_postfix( lex_parts, state, std::move( negative ) );
			}
			lex_parts.remove_prefix( );
			if( state.bracket_depth > 0 ) {
				skip_newlines( lex_parts );
			}
			auto operand = parse_binary( lex_parts, state, op->precedence );
			auto result = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
			  op->name, op->precedence, std::move( operand ) );
			mark( result, start );
			return result;
		}
		return parse_postfix( lex_parts, state, parse_primary( lex_parts, state ) );
	}
	/// Precedence climbing: consume infix operators that bind at least as
	/// tightly as limit
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_binary_rest( lexer_range &lex_parts, parser_state &state,
	                   ast::ASTNodeExpressionPtr lhs, unsigned limit ) {
		while( true ) {
			if( state.bracket_depth > 0 ) {
				skip_newlines( lex_parts );
			}
			if( lex_parts[0].type == LexTypes::Is ) {
				if( comparison_precedence > limit ) {
					return lhs;
				}
				auto const start = here( lex_parts, state );
				lex_parts.remove_prefix( );
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				auto is_node = daw::make_unique<ast::ASTNodeExpressionIsType>(
				  std::move( lhs ), parse_type( lex_parts, state ) );
				if( accept( lex_parts, LexTypes::LeftBracket ) ) {
					auto const in_brackets = bracket_scope( state );
					skip_newlines( lex_parts );
					is_node->binding_name =
					  expect_identifier( lex_parts, "Expected binding variable name" );
					skip_newlines( lex_parts );
					is_node->binding_mutable = accept( lex_parts, LexTypes::Mutable );
					skip_newlines( lex_parts );
					expect( lex_parts,
					        LexTypes::RightBracket,
					        "Expected ) after binding in is" );
				}
				lhs = std::move( is_node );
				mark( lhs, start );
				continue;
			}
			auto op = peek_operator( lex_parts, state, operator_type::Infix );
			if( not op or op->precedence > limit ) {
				return lhs;
			}
			auto const start = here( lex_parts, state );
			lex_parts.remove_prefix( );
			if( state.bracket_depth > 0 ) {
				skip_newlines( lex_parts );
			}
			unsigned const rhs_limit =
			  is_right_associative( op->name ) ? op->precedence : op->precedence - 1;
			auto rhs = parse_binary( lex_parts, state, rhs_limit );
			if( auto const function = algebraic_function( op->name );
			    not function.empty( ) ) {
				auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
				args.push_back( std::move( rhs ) );
				lhs = daw::make_unique<ast::ASTNodeExpressionMethodCall>(
				  std::move( lhs ), std::string( function ), std::move( args ) );
				mark( lhs, start );
				continue;
			}
			lhs = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
			  op->name, op->precedence, std::move( lhs ), std::move( rhs ) );
			mark( lhs, start );
		}
	}
	/// The places that can be assigned to
	[[nodiscard]] bool is_assignable( ast::ASTNodeExpression const *expr ) {
		return ast::isa<ast::ASTNodeIdentifier>( expr ) or
		       ast::isa<ast::ASTNodeExpressionIndex>( expr ) or
		       ast::isa<ast::ASTNodeExpressionMemberAccess>( expr ) or
		       // std.refl.member( value, m ), which a FOREACH over std.refl.members
		       // makes a member
		       [&] {
			auto const *r = ast::dyn_cast<ast::ASTNodeExpressionReflection>( expr );
			return r and ( r->query == "member" or r->query == "payload" );
		}
		( );
	}
	[[nodiscard]] ast::ASTNodeExpressionPtr
	negate_expression( ast::ASTNodeExpressionPtr expr, parser_state &state ) {
		auto op = state.find_op( "not", operator_type::Prefix );
		daw_fail_if( not op, "not is not defined" );
		return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
		  op->name,
		  op->precedence,
		  daw::make_unique<ast::ASTNodeExpressionBracketed>( std::move( expr ) ) );
	}
} // namespace daw::basically::parser::detail
