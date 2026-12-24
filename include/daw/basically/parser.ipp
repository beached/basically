// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/defines.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/parser.h"
#include "daw/basically/parser/parse_float_impl.h"
#include "daw/basically/parser/parser_state.h"

#include <algorithm>
#include <charconv>
#include <daw/daw_parser_helper_sv.h>
#include <daw/daw_unique_ptr.h>

#include <limits>
#include <optional>
#include <string>

namespace daw::basically::parser {
	namespace {
		// ****************************************************************
		// Precedence.  Lower numbers bind tighter; see the table in readme.md
		// ****************************************************************
		inline constexpr unsigned prefix_precedence = 2;
		inline constexpr unsigned default_infix_precedence = 4;
		inline constexpr unsigned comparison_precedence = 10;
		inline constexpr unsigned max_precedence =
		  std::numeric_limits<unsigned>::max( );

		[[nodiscard]] constexpr bool is_right_associative( daw::string_view name ) {
			return name == "**";
		}

		// ****************************************************************
		// Token helpers
		// ****************************************************************
		constexpr char to_upper_ascii( char c ) {
			if( c >= 'a' and c <= 'z' ) {
				return static_cast<char>( c - ( 'a' - 'A' ) );
			}
			return c;
		}

		[[nodiscard]] constexpr std::string to_upper_ascii( daw::string_view s ) {
			auto result = std::string( s.data( ), s.size( ) );
			for( auto &c : result ) {
				c = to_upper_ascii( c );
			}
			return result;
		}

		/// An identifier token matching a contextual keyword, such as LENGTH in a
		/// DECLARE, ignoring case
		[[nodiscard]] constexpr bool is_word( LexValue const &v,
		                                      daw::string_view upper_word ) {
			return v.type == LexTypes::Identifier and
			       to_upper_ascii( v.part ) == upper_word;
		}

		[[nodiscard]] constexpr bool accept( lexer_range &lex_parts, LexTypes t ) {
			if( lex_parts[0].type == t ) {
				lex_parts.remove_prefix( );
				return true;
			}
			return false;
		}

		constexpr void skip_newlines( lexer_range &lex_parts ) {
			while( accept( lex_parts, LexTypes::EndOfLine ) ) {}
		}

		struct bracket_scope {
			parser_state &state;
			explicit constexpr bracket_scope( parser_state &s ) noexcept
			  : state( s ) {
				++state.bracket_depth;
			}
			constexpr ~bracket_scope( ) {
				--state.bracket_depth;
			}
		};

		constexpr void expect( lexer_range &lex_parts, LexTypes t,
		                       char const *message ) {
			daw_fail_if( lex_parts.pop_front( ).type != t, message );
		}

		/// A statement ends at the end of a line, or at the end of the file
		constexpr void expect_end_of_statement( lexer_range &lex_parts ) {
			if( lex_parts[0].type == LexTypes::EndOfFile ) {
				return;
			}
			expect( lex_parts, LexTypes::EndOfLine, "Expected end of line" );
		}

		[[nodiscard]] constexpr std::string
		expect_identifier( lexer_range &lex_parts, char const *message ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier, message );
			return lex_parts.pop_front( ).part;
		}

		/// The contents of a string literal token, without its quotes
		[[nodiscard]] constexpr std::string expect_string( lexer_range &lex_parts,
		                                                   char const *message ) {
			daw_fail_if( lex_parts[0].type != LexTypes::String, message );
			auto s = lex_parts.pop_front( ).part;
			return s.substr( 1, s.size( ) - 2 );
		}

		[[nodiscard]] constexpr bool is_all_symbols( daw::string_view s ) {
			if( s.empty( ) ) {
				return false;
			}
			for( char c : s ) {
				if( not lexer::is_operator_char( c ) ) {
					return false;
				}
			}
			return true;
		}

		/// The logical operators are keywords, so they are case insensitive
		[[nodiscard]] constexpr std::string
		canonical_operator_name( daw::string_view name ) {
			auto upper = to_upper_ascii( name );
			if( upper == "AND" or upper == "OR" or upper == "XOR" or upper == "NOT" or
			    upper == "AND_NSS" or upper == "OR_NSS" ) {
				return upper;
			}
			return std::string( name.data( ), name.size( ) );
		}

		/// Splits the front token in two after its first `length` characters.
		/// The slot before the front token has already been consumed and is
		/// reused
		constexpr void split_front_token( lexer_range &lex_parts,
		                                  std::size_t length ) {
			auto whole = lex_parts[0].part;
			auto const line = lex_parts[0].line;
			lex_parts.add_prefix( );
			lex_parts[0] = LexValue( LexTypes::Identifier,
			                         daw::string_view( whole ).substr( 0, length ) );
			lex_parts[0].line = line;
			lex_parts[1].part = whole.substr( length );
		}

		/// The member function that alg_add, alg_sub, alg_mul or alg_div calls,
		/// or empty
		[[nodiscard]] constexpr std::string_view algebraic_function( std::string_view name ) {
			if( name == "alg_add" ) {
				return "algebraic_add";
			}
			if( name == "alg_sub" ) {
				return "algebraic_subtract";
			}
			if( name == "alg_mul" ) {
				return "algebraic_multiply";
			}
			if( name == "alg_div" ) {
				return "algebraic_divide";
			}
			return { };
		}

		/// The operator at the front of lex_parts, for a prefix or infix
		/// position.  A run of symbols that is several operators, e.g. **- in
		/// x**-y, is split
		[[nodiscard]] constexpr std::optional<operator_reg_item>
		peek_operator( lexer_range &lex_parts, parser_state const &state,
		               operator_type type ) {
			auto const &tok = lex_parts[0];
			if( tok.type == LexTypes::Equal ) {
				// = in an expression is always comparison
				if( type == operator_type::Infix ) {
					return state.find_op( "=", operator_type::Infix );
				}
				return { };
			}
			if( tok.type != LexTypes::Identifier ) {
				return { };
			}
			// The algebraic operators are only looked for where an infix operator
			// can be, so a variable can have one of their names
			if( type == operator_type::Infix and not algebraic_function( tok.part ).empty( ) ) {
				// As + and - are, and * and /
				bool const is_additive = tok.part == "alg_add" or tok.part == "alg_sub";
				return operator_reg_item( daw::string_view( tok.part.data( ), tok.part.size( ) ), operator_type::Infix,
				                          is_additive ? 4U : 3U );
			}
			if( auto op = state.find_op( canonical_operator_name( tok.part ), type );
			    op ) {
				return op;
			}
			auto p = daw::string_view( tok.part );
			if( not is_all_symbols( p ) ) {
				return { };
			}
			while( p.size( ) > 1 ) {
				p.remove_suffix( );
				if( auto op = state.find_op( p, type ); op ) {
					split_front_token( lex_parts, p.size( ) );
					return op;
				}
			}
			return { };
		}

		// ****************************************************************
		// Types
		// ****************************************************************

		[[nodiscard]] constexpr bool is_integer_name( std::string_view name ) {
			constexpr std::string_view names[] = { "Int8",  "Int16",  "Int32",  "Int64",  "Int128",
			                                       "UInt8", "UInt16", "UInt32", "UInt64", "UInt128" };
			return std::find( std::begin( names ), std::end( names ), name ) != std::end( names );
		}

		/// A name that starts with a namespace, or an ALIAS of one, is the whole
		/// dotted name, e.g. std.io.File.  first has been consumed
		[[nodiscard]] std::string qualified_name( lexer_range &lex_parts, parser_state const &state,
		                                          std::string first ) {
			if( auto it = state.namespace_aliases.find( first ); it != state.namespace_aliases.end( ) ) {
				first = it->second;
			} else {
				first = state.in_namespace( first );
			}
			if( auto it = state.libraries.find( first );
			    it != state.libraries.end( ) and not it->second and not state.namespaces.contains( first ) and
			    not state.locals.contains( first ) and lex_parts[0].type == LexTypes::Dot ) {
				impl::do_error( std::format( "{0} is a library that this file does not import.  Add: import {0}", first ) );
			}
			auto check_imported = [&] {
				if( ast::is_system( state.file ) ) {
					return;
				}
				auto const library = std::string( system_library_of( first ) );
				if( library.empty( ) ) {
					return;
				}
				auto const it = state.libraries.find( library );
				daw_fail_if( it == state.libraries.end( ) or not it->second,
				             first == library
				               ? std::format( "{0} is a library that this file does not import.  Add: import {0}", first )
				               : std::format( "{0} is in {1}, which this file does not import.  Add: import {1}", first, library ) );
			};
			while( state.namespaces.contains( first ) ) {
				daw_fail_if( lex_parts[0].type != LexTypes::Dot or lex_parts[1].type != LexTypes::Identifier,
				             first + " is a namespace.  Use a name in it, e.g. " + first + ".Name" );
				lex_parts.remove_prefix( );
				first += "." + std::string( lex_parts.pop_front( ).part );
			}
			check_imported( );
			auto take_part = [&] {
				lex_parts.remove_prefix( );
				first += "." + std::string( lex_parts.pop_front( ).part );
			};
			bool const is_member = lex_parts.size( ) > 2 and lex_parts[0].type == LexTypes::Dot and
			                       lex_parts[1].type == LexTypes::Identifier;
			// T.N or T.U.N, for what the class that T is was given in ( of ... ), and
			// Class.name, for an ALIAS in a class.  T is a type, so T.N( ... ) makes a T.N
			if( is_member and ( state.type_names.contains( first ) or
			                    state.class_aliases.contains( first + "." + std::string( lex_parts[1].part ) ) ) ) {
				take_part( );
				// T.U.N( ... ) can also call a member function of a CONST, T.U, which the
				// checking pass knows
				while( lex_parts.size( ) > 2 and lex_parts[0].type == LexTypes::Dot and
				       lex_parts[1].type == LexTypes::Identifier and lex_parts[2].type != LexTypes::LeftBracket ) {
					take_part( );
				}
			}
			// Int32.Max and Int32.Min, or those of an ALIAS of a type
			if( is_member and lex_parts[0].type == LexTypes::Dot and
			    ( lex_parts[1].part == "Max" or lex_parts[1].part == "Min" ) and
			    lex_parts[2].type != LexTypes::LeftBracket and not state.locals.contains( first ) and
			    ( is_integer_name( first ) or state.alias_names.contains( first ) ) ) {
				take_part( );
			}
			// Class.name, for a CONST in a class
			if( lex_parts[0].type == LexTypes::Dot and lex_parts[1].type == LexTypes::Identifier and
			    state.class_constants.contains( first + "." + std::string( lex_parts[1].part ) ) ) {
				lex_parts.remove_prefix( );
				first += "." + std::string( lex_parts.pop_front( ).part );
			}
			if( not state.private_names.empty( ) ) {
				// Also a CONST of a private class
				for( auto end = first.find( '.' ); end != std::string::npos; ) {
					end = first.find( '.', end + 1 );
					auto const it = state.private_names.find( first.substr( 0, end ) );
					daw_fail_if( it != state.private_names.end( ), std::format( "{} is PRIVATE to library {}", it->first, it->second ) );
				}
			}
			return first;
		}

		// ****************************************************************
		// Expressions
		// ****************************************************************
		template<LexTypes... Stops>
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_unary( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] constexpr daw::vector<ast::ASTNodeExpressionPtr>
		parse_call_arguments( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
		parse_type( lexer_range &lex_parts, parser_state &state, bool is_operand = false );

		/// The reflection queries, which are in std.refl
		inline constexpr std::string_view reflection_prefix = "std.refl.";
		/// Not a query but a function in the prelude
		inline constexpr std::string_view stack_trace_function = "std.refl.stack_trace";

		/// The std.refl query that the tokens start with, such as "typeof", without
		/// using the tokens, or empty
		[[nodiscard]] std::string peek_reflection( lexer_range lex_parts, parser_state const &state ) {
			if( lex_parts[0].type != LexTypes::Identifier or
			    not state.namespaces.contains( "std.refl" ) ) {
				return { };
			}
			auto first = std::string( lex_parts.pop_front( ).part );
			if( auto it = state.namespace_aliases.find( first ); it != state.namespace_aliases.end( ) ) {
				first = it->second;
			}
			if( not state.namespaces.contains( first ) ) {
				return { };
			}
			auto const name = qualified_name( lex_parts, state, std::move( first ) );
			if( not name.starts_with( reflection_prefix ) or lex_parts[0].type != LexTypes::LeftBracket ) {
				return { };
			}
			return name == stack_trace_function ? std::string( ) : name.substr( reflection_prefix.size( ) );
		}

		/// std.refl.query( ... ), whose name has been used.  Queries about types
		/// take a type, and the others expressions
		[[nodiscard]] ast::ASTNodeExpressionReflectionPtr
		parse_reflection( lexer_range &lex_parts, parser_state &state, std::string const &query ) {
			struct known {
				std::string_view name;
				std::size_t arguments;
				bool takes_type;
			};
			constexpr known queries[] = {
			  { "typeof", 1, false },      { "typename", 1, false },        { "hasmember", 2, false },
			  { "members", 1, true },      { "member_functions", 1, true }, { "member", 2, false },
			  { "elementtype", 1, true },  { "rank", 1, true },              { "valid", 1, false },
			  { "isclass", 1, true },      { "evaluate", 1, false },         { "can_evaluate", 1, false },
			  { "value", 1, true },        { "copyable", 1, true },
			  { "bits", 1, true },          { "alignof", 1, false },
			  { "sendable", 1, true } };
			auto const *q = std::find_if( std::begin( queries ), std::end( queries ),
			                              [&]( known const &k ) { return k.name == query; } );
			daw_fail_if( q == std::end( queries ),
			             std::format( "std.refl.{} is not a reflection query.  They are typeof, "
			                          "typename, hasmember, members, member_functions, member, "
			                          "elementtype, rank, bits, alignof, isclass, copyable, sendable, valid, value, evaluate and can_evaluate",
			                          query ) );
			auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
			if( q->takes_type ) {
				expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
				auto const in_brackets = bracket_scope( state );
				skip_newlines( lex_parts );
				args.push_back( parse_type( lex_parts, state ) );
				skip_newlines( lex_parts );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
				             std::format( "std.refl.{} takes a type, such as Int32 or std.refl.typeof( x )",
				                          query ) );
			} else {
				args = parse_call_arguments( lex_parts, state );
			}
			daw_fail_if( args.size( ) != q->arguments,
			             std::format( "std.refl.{} takes {} argument{}", query, q->arguments,
			                          q->arguments == 1 ? "" : "s" ) );
			return daw::make_unique<ast::ASTNodeExpressionReflection>( query, std::move( args ) );
		}

		/// Whether [], [,] or [const is next, which only follow a type
		[[nodiscard]] constexpr bool starts_array_type( lexer_range const &lex_parts ) {
			return lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::LeftSquareBracket and
			       ( lex_parts[1].type == LexTypes::RightSquareBracket or
			         lex_parts[1].type == LexTypes::Comma or lex_parts[1].type == LexTypes::Const );
		}

		/// Whether ( of Type is next, which only follows a generic class's name.
		/// OF is only a keyword there
		[[nodiscard]] constexpr bool starts_type_arguments( lexer_range const &lex_parts ) {
			if( lex_parts.empty( ) or lex_parts[0].type != LexTypes::LeftBracket ) {
				return false;
			}
			std::size_t n = 1;
			while( n < lex_parts.size( ) and lex_parts[n].type == LexTypes::EndOfLine ) {
				++n;
			}
			if( n >= lex_parts.size( ) or not is_word( lex_parts[n], "OF" ) ) {
				return false;
			}
			++n;
			while( n < lex_parts.size( ) and lex_parts[n].type == LexTypes::EndOfLine ) {
				++n;
			}
			return n < lex_parts.size( ) and
			       ( lex_parts[n].type == LexTypes::Identifier or lex_parts[n].type == LexTypes::Integer );
		}

		/// Whether what is next in ( of ... ) can only be a number.  A name on its
		/// own can be either, which the checking pass knows
		[[nodiscard]] constexpr bool starts_number_argument( lexer_range const &lex_parts ) {
			if( lex_parts[0].type != LexTypes::Identifier or is_all_symbols( lex_parts[0].part ) ) {
				return true;
			}
			std::size_t n = 0;
			while( n + 2 < lex_parts.size( ) and lex_parts[n + 1].type == LexTypes::Dot and
			       lex_parts[n + 2].type == LexTypes::Identifier ) {
				n += 2;
			}
			auto const next = lex_parts[n + 1].type;
			if( next == LexTypes::LeftBracket ) {
				return not is_word( lex_parts[n + 2], "OF" ) and lex_parts[n].part != "typeof" and
				       lex_parts[n].part != "elementtype";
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
				if( starts_number_argument( lex_parts ) ) {
					auto number = daw::make_unique<ast::ASTNodeExpressionTypeName>( "" );
					number->value =
					  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
					result.push_back( std::move( number ) );
				} else {
					result.push_back( parse_type( lex_parts, state ) );
				}
				skip_newlines( lex_parts );
			} while( accept( lex_parts, LexTypes::Comma ) );
			expect( lex_parts, LexTypes::RightBracket, "Expected , or ) after a type in ( of ... )" );
			return result;
		}

		/// The array dimensions that can follow a type, and the type.  Each after
		/// the first makes an array of what is before it: Int32[][] is an array of
		/// Int32[]
		[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
		parse_type_suffix( lexer_range &lex_parts, parser_state &state, ast::ASTNodeExpressionTypeNamePtr type ) {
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
						  parse_expression<LexTypes::Comma, LexTypes::RightSquareBracket>( lex_parts, state ) );
						skip_newlines( lex_parts );
					} while( accept( lex_parts, LexTypes::Comma ) );
					expect( lex_parts, LexTypes::RightSquareBracket, "Expected ] at end of fixed array type" );
					continue;
				}
				type->rank = 1;
				while( accept( lex_parts, LexTypes::Comma ) ) {
					++type->rank;
				}
				expect( lex_parts, LexTypes::RightSquareBracket, "Expected ] at end of array type" );
			}
			return type;
		}

		/// The types named through a type, which end with .Name
		[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
		parse_type_members( lexer_range &lex_parts, ast::ASTNodeExpressionTypeNamePtr type ) {
			while( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Dot and
			       lex_parts[1].type == LexTypes::Identifier ) {
				lex_parts.remove_prefix( );
				auto member = daw::make_unique<ast::ASTNodeExpressionTypeName>( lex_parts.pop_front( ).part );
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
			auto name = qualified_name( lex_parts, state,
			                            expect_identifier( lex_parts, "Expected a type name" ) );
			auto computed = ast::ASTNodeExpressionReflectionPtr( );
			if( name.starts_with( reflection_prefix ) and lex_parts[0].type == LexTypes::LeftBracket ) {
				auto const query = name.substr( reflection_prefix.size( ) );
				daw_fail_if( query != "typeof" and query != "elementtype",
				             std::format( "{} is not a type.  std.refl.typeof and std.refl.elementtype "
				                          "give types",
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
			while( not is_operand and not computed and lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Dot and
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
		[[nodiscard]] constexpr daw::uint128_t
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

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		make_unsigned_literal( daw::uint128_t u ) {
			if( u <= 4294967295U ) {
				return daw::make_unique<ast::ASTNodeExpressionValueUInt32>(
				  static_cast<std::uint32_t>( u ), ast::IsConstant::Yes );
			}
			if( u <= daw::uint128_t{ 18446744073709551615ULL } ) {
				return daw::make_unique<ast::ASTNodeExpressionValueUInt64>(
				  static_cast<std::uint64_t>( u ), ast::IsConstant::Yes );
			}
			return daw::make_unique<ast::ASTNodeExpressionValueUInt128>(
			  u, ast::IsConstant::Yes );
		}

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_integer_literal( daw::string_view num_str ) {
			if( num_str.starts_with( '&' ) ) {
				// &H1F or &B1010.  The lexer has removed digit separators
				return make_unsigned_literal( parse_prefixed_integer( num_str ) );
			}
			auto u64 = std::uint64_t{ };
			auto const [end, ec] =
			  std::from_chars( num_str.data( ), daw::data_end( num_str ), u64 );
			if( ec == std::errc{ } and end == daw::data_end( num_str ) ) {
				return make_unsigned_literal( u64 );
			}
			// 38 digits always fit a UInt128
			daw_fail_if( num_str.size( ) > 38U, "Integer literal is too big" );
			return make_unsigned_literal(
			  daw::parser::parse_unsigned_int<daw::uint128_t>( num_str ) );
		}

		/// ( {expression{, expression...}} ).  The ( is at the front
		[[nodiscard]] constexpr daw::vector<ast::ASTNodeExpressionPtr>
		parse_call_arguments( lexer_range &lex_parts, parser_state &state ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
			auto const in_brackets = bracket_scope( state );
			auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::RightBracket ) ) {
				return args;
			}
			while( true ) {
				skip_newlines( lex_parts );
				// ...name passes a pack's arguments on
				if( lex_parts.size( ) > 3 and lex_parts[0].type == LexTypes::Dot and
				    lex_parts[1].type == LexTypes::Dot and lex_parts[2].type == LexTypes::Dot ) {
					lex_parts.remove_prefix( 3 );
					args.push_back( daw::make_unique<ast::ASTNodeExpressionPackForward>(
					  expect_identifier( lex_parts, "Expected a pack's name after ..." ) ) );
				} else {
					args.push_back(
					  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state ) );
				}
				skip_newlines( lex_parts );
				if( accept( lex_parts, LexTypes::Comma ) ) {
					continue;
				}
				expect( lex_parts, LexTypes::RightBracket,
				        "Expected ) at end of arguments" );
				return args;
			}
		}

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_lambda( lexer_range &lex_parts, parser_state &state, bool is_unsafe );

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_primary( lexer_range &lex_parts, parser_state &state ) {
			switch( lex_parts[0].type ) {
			case LexTypes::Function:
				return parse_lambda( lex_parts, state, false );
			case LexTypes::Unsafe:
				daw_fail_if( lex_parts[1].type != LexTypes::Function,
				             "Unexpected token in expression: UNSAFE in an expression comes before FUNCTION" );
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
			case LexTypes::String:
				return daw::make_unique<ast::ASTNodeExpressionValueString>(
				  expect_string( lex_parts, "Expected string" ), ast::IsConstant::Yes );
			case LexTypes::Integer:
				return parse_integer_literal( lex_parts.pop_front( ).part );
			case LexTypes::Number:
				return daw::make_unique<ast::ASTNodeExpressionValueFloat>(
				  details::parse_float( lex_parts.pop_front( ).part ),
				  ast::IsConstant::Yes );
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
						expect( lex_parts, LexTypes::RightCurlyBracket,
						        "Expected } at end of array literal" );
						break;
					}
				}
				return daw::make_unique<ast::ASTNodeExpressionArrayLiteral>(
				  std::move( elements ) );
			}
			case LexTypes::Identifier: {
				daw_fail_if( is_word( lex_parts[0], "_" ), "_ ignores a value, so it cannot be read" );
				auto name = qualified_name( lex_parts, state, lex_parts.pop_front( ).part );
				if( name == "std.optimization.noinline" and lex_parts[0].type == LexTypes::LeftBracket ) {
					// Not a function, which would only be given the call's result.  It
					// marks the call, which the checking pass makes sure it is
					lex_parts.remove_prefix( );
					auto const in_brackets = bracket_scope( state );
					skip_newlines( lex_parts );
					auto call = parse_expression<LexTypes::RightBracket>( lex_parts, state );
					skip_newlines( lex_parts );
					expect( lex_parts, LexTypes::RightBracket, "Expected ) after the call in std.optimization.noinline" );
					call->line = state.statement_line;
					call->file = state.file;
					call->is_noinline_call = true;
					return call;
				}
				if( name.starts_with( reflection_prefix ) and name != stack_trace_function and
				    lex_parts[0].type == LexTypes::LeftBracket ) {
					auto const query = name.substr( reflection_prefix.size( ) );
					auto result = parse_reflection( lex_parts, state, query );
					if( ( query == "typeof" or query == "elementtype" ) and starts_array_type( lex_parts ) ) {
						auto type = daw::make_unique<ast::ASTNodeExpressionTypeName>( name + "( ... )" );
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
					return parse_type_suffix( lex_parts, state, daw::make_unique<ast::ASTNodeExpressionTypeName>( name ) );
				}
				if( lex_parts[0].type == LexTypes::LeftBracket ) {
					auto result = daw::make_unique<ast::ASTNodeExpressionFunctionCall>(
					  name, parse_call_arguments( lex_parts, state ) );
					state.register_function_call( *result );
					return result;
				}
				return daw::make_unique<ast::ASTNodeIdentifier>( name );
			}
			case LexTypes::Unknown:
			case LexTypes::Alias:
			case LexTypes::As:
			case LexTypes::Block:
			case LexTypes::Break:
			case LexTypes::Case:
			case LexTypes::Catch:
			case LexTypes::Class:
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
			case LexTypes::Repeat:
			case LexTypes::Return:
			case LexTypes::RightBracket:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::StartOfFile:
			case LexTypes::Step:
			case LexTypes::Switch:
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

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_alignment( lexer_range &lex_parts, parser_state &state ) {
			if( not is_word( lex_parts[0], "ALIGN" ) or lex_parts[1].type != LexTypes::LeftBracket ) {
				return nullptr;
			}
			lex_parts.remove_prefix( 2 );
			auto const in_brackets = bracket_scope( state );
			skip_newlines( lex_parts );
			auto alignment = parse_expression<LexTypes::RightBracket>( lex_parts, state );
			expect( lex_parts, LexTypes::RightBracket, "Expected ) after alignment" );
			return alignment;
		}

		/// Indexing, calls, member access and AS conversions that follow an
		/// expression
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_postfix( lexer_range &lex_parts, parser_state &state,
		               ast::ASTNodeExpressionPtr expr ) {
			while( true ) {
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				switch( lex_parts[0].type ) {
				case LexTypes::LeftSquareBracket: {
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
							expect( lex_parts, LexTypes::RightSquareBracket,
							        "Expected ] at end of index" );
							break;
						}
					}
					auto index = daw::make_unique<ast::ASTNodeExpressionIndex>(
					  std::move( expr ), std::move( indices ) );
					index->alignment = parse_alignment( lex_parts, state );
					expr = std::move( index );
					break;
				}
				case LexTypes::LeftBracket:
					expr = daw::make_unique<ast::ASTNodeExpressionCall>(
					  std::move( expr ), parse_call_arguments( lex_parts, state ) );
					break;
				case LexTypes::Dot: {
					lex_parts.remove_prefix( );
					if( state.bracket_depth > 0 ) {
						skip_newlines( lex_parts );
					}
					auto member =
					  expect_identifier( lex_parts, "Expected a member name after ." );
					if( lex_parts[0].type == LexTypes::LeftBracket ) {
						expr = daw::make_unique<ast::ASTNodeExpressionMethodCall>(
						  std::move( expr ), member, parse_call_arguments( lex_parts, state ) );
					} else {
						expr = daw::make_unique<ast::ASTNodeExpressionMemberAccess>(
						  std::move( expr ), member );
					}
					break;
				}
				case LexTypes::As:
					// AS binds tighter than any operator, like a cast
					lex_parts.remove_prefix( );
					if( state.bracket_depth > 0 ) {
						skip_newlines( lex_parts );
					}
					expr = daw::make_unique<ast::ASTNodeExpressionConvert>(
					  std::move( expr ), parse_type( lex_parts, state, true ) );
					break;
				case LexTypes::Unknown:
				case LexTypes::Alias:
				case LexTypes::Block:
				case LexTypes::Break:
				case LexTypes::Case:
				case LexTypes::Catch:
				case LexTypes::Class:
				case LexTypes::Comma:
				case LexTypes::Const:
				case LexTypes::Continue:
				case LexTypes::Declare:
				case LexTypes::Default:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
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
				case LexTypes::Repeat:
				case LexTypes::Return:
				case LexTypes::RightBracket:
				case LexTypes::RightCurlyBracket:
				case LexTypes::RightSquareBracket:
				case LexTypes::StartOfFile:
				case LexTypes::Step:
				case LexTypes::String:
				case LexTypes::Switch:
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

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_binary_rest( lexer_range &lex_parts, parser_state &state,
		                   ast::ASTNodeExpressionPtr lhs, unsigned limit );

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_binary( lexer_range &lex_parts, parser_state &state,
		              unsigned limit ) {
			return parse_binary_rest( lex_parts, state,
			                          parse_unary( lex_parts, state ), limit );
		}

		/// Whether the prefix op at the front of lex_parts is the minus sign of a
		/// numeric literal.  An operator that binds tighter than negation still
		/// applies first, so -2 ** 2 is -( 2 ** 2 )
		template<typename Operator>
		[[nodiscard]] constexpr bool is_negative_literal( lexer_range &lex_parts,
		                                                  parser_state &state,
		                                                  Operator const &op ) {
			if( op.name != "-" or lex_parts.size( ) < 2 ) {
				return false;
			}
			switch( lex_parts[1].type ) {
			case LexTypes::Integer:
			case LexTypes::Number:
			case LexTypes::Inf:
				break;
			case LexTypes::Unknown:
			case LexTypes::Alias:
			case LexTypes::As:
			case LexTypes::Block:
			case LexTypes::Break:
			case LexTypes::Cache:
			case LexTypes::Case:
			case LexTypes::Catch:
			case LexTypes::Class:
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
			case LexTypes::Intrinsic:
			case LexTypes::Is:
			case LexTypes::LeftBracket:
			case LexTypes::LeftCurlyBracket:
			case LexTypes::LeftSquareBracket:
			case LexTypes::Let:
			case LexTypes::Lib:
			case LexTypes::Loop:
			case LexTypes::Mutable:
			case LexTypes::NaN:
			case LexTypes::Next:
			case LexTypes::Operator:
			case LexTypes::OperatorPrecedence:
			case LexTypes::Private:
			case LexTypes::Public:
			case LexTypes::Repeat:
			case LexTypes::Return:
			case LexTypes::RightBracket:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::StartOfFile:
			case LexTypes::Step:
			case LexTypes::String:
			case LexTypes::Switch:
			case LexTypes::Then:
			case LexTypes::Throw:
			case LexTypes::To:
			case LexTypes::True:
			case LexTypes::Try:
			case LexTypes::Unsafe:
			case LexTypes::Until:
			case LexTypes::Var:
			case LexTypes::WEnd:
			case LexTypes::While:
				return false;
			}
			auto after = lex_parts;
			after.remove_prefix( 2 );
			if( after.empty( ) ) {
				return true;
			}
			auto const next = peek_operator( after, state, operator_type::Infix );
			return not next or next->precedence >= op.precedence;
		}

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_unary( lexer_range &lex_parts, parser_state &state ) {
			if( auto op = peek_operator( lex_parts, state, operator_type::Prefix );
			    op ) {
				if( is_negative_literal( lex_parts, state, *op ) ) {
					// The minus is part of the literal, so AS and other postfix
					// operators apply to the negative value: -128 AS Int8
					lex_parts.remove_prefix( );
					auto negative = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
					  op->name, op->precedence, parse_primary( lex_parts, state ) );
					return parse_postfix( lex_parts, state, std::move( negative ) );
				}
				lex_parts.remove_prefix( );
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				auto operand = parse_binary( lex_parts, state, op->precedence );
				return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
				  op->name, op->precedence, std::move( operand ) );
			}
			return parse_postfix( lex_parts, state,
			                      parse_primary( lex_parts, state ) );
		}

		/// Precedence climbing: consume infix operators that bind at least as
		/// tightly as limit
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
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
					lex_parts.remove_prefix( );
					if( state.bracket_depth > 0 ) {
						skip_newlines( lex_parts );
					}
					lhs = daw::make_unique<ast::ASTNodeExpressionIsType>(
					  std::move( lhs ), parse_type( lex_parts, state ) );
					continue;
				}
				auto op = peek_operator( lex_parts, state, operator_type::Infix );
				if( not op or op->precedence > limit ) {
					return lhs;
				}
				lex_parts.remove_prefix( );
				if( state.bracket_depth > 0 ) {
					skip_newlines( lex_parts );
				}
				unsigned const rhs_limit = is_right_associative( op->name )
				                             ? op->precedence
				                             : op->precedence - 1;
				auto rhs = parse_binary( lex_parts, state, rhs_limit );
				if( auto const function = algebraic_function( op->name ); not function.empty( ) ) {
					auto args = daw::vector<ast::ASTNodeExpressionPtr>( );
					args.push_back( std::move( rhs ) );
					lhs = daw::make_unique<ast::ASTNodeExpressionMethodCall>( std::move( lhs ), std::string( function ),
					                                                          std::move( args ) );
					continue;
				}
				lhs = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
				  op->name, op->precedence, std::move( lhs ), std::move( rhs ) );
			}
		}

		template<LexTypes... Stops>
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state ) {
			static_assert( sizeof...( Stops ) > 0, "Must specify stop condition" );
			auto result = parse_binary( lex_parts, state, max_precedence );
			daw_fail_if( ( ( lex_parts[0].type != Stops ) and ... ),
			             "Unexpected token after expression" );
			return result;
		}

		/// The places that can be assigned to
		[[nodiscard]] constexpr bool
		is_assignable( ast::ASTNodeExpression const *expr ) {
			return dynamic_cast<ast::ASTNodeIdentifier const *>( expr ) or
			       dynamic_cast<ast::ASTNodeExpressionIndex const *>( expr ) or
			       dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( expr ) or
			       // std.refl.member( value, m ), which a FOREACH over std.refl.members
			       // makes a member
			       [&] {
				       auto const *r = dynamic_cast<ast::ASTNodeExpressionReflection const *>( expr );
				       return r and r->query == "member";
			       }( );
		}

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		negate_expression( ast::ASTNodeExpressionPtr expr, parser_state &state ) {
			auto op = state.find_op( "NOT", operator_type::Prefix );
			daw_fail_if( not op, "NOT is not defined" );
			return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
			  op->name, op->precedence,
			  daw::make_unique<ast::ASTNodeExpressionBracketed>( std::move( expr ) ) );
		}

		// ****************************************************************
		// Statements
		// ****************************************************************
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement( lexer_range &lex_parts, parser_state &state );

		/// Records where a node's source is
		template<typename Node>
		constexpr void locate( Node &node, std::uint32_t line, parser_state const &state ) {
			if( node ) {
				node->line = line;
				node->file = state.file;
			}
		}

		/// The words that end blocks, for errors
		[[nodiscard]] constexpr std::string_view block_word( LexTypes t ) {
			struct entry {
				LexTypes type;
				std::string_view word;
			};
			constexpr entry words[] = {
			  { LexTypes::Else, "else" },       { LexTypes::ElseIf, "elseif" },
			  { LexTypes::EndClass, "endclass" }, { LexTypes::EndEnum, "endenum" },
			  { LexTypes::EndFunction, "endfunction" },
			  { LexTypes::EndIf, "endif" },     { LexTypes::EndLoop, "endloop" },
			  { LexTypes::EndOperator, "endoperator" }, { LexTypes::EndScope, "endscope" },
			  { LexTypes::EndSwitch, "endswitch" },
			  { LexTypes::EndTry, "endtry" },   { LexTypes::EndNamespace, "endnamespace" },
			  { LexTypes::Next, "next" },       { LexTypes::Until, "until" },
			  { LexTypes::WEnd, "wend" },       { LexTypes::Case, "case" },
			  { LexTypes::Catch, "catch" },     { LexTypes::Default, "default" },
			  { LexTypes::Finally, "finally" } };
			for( auto const &w : words ) {
				if( w.type == t ) {
					return w.word;
				}
			}
			return "the end of the block";
		}

		/// The words that end a block, as text: "endif, else or elseif"
		template<LexTypes... EndOfBlock>
		[[nodiscard]] std::string block_ends( ) {
			auto words = std::vector<std::string_view>{ block_word( EndOfBlock )... };
			auto text = std::string( );
			for( std::size_t n = 0; n < words.size( ); ++n ) {
				text += n == 0 ? "" : n + 1 == words.size( ) ? " or " : ", ";
				text += words[n];
			}
			return text;
		}

		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_block( lexer_range &lex_parts, parser_state &state,
		             ast::ASTNodeBlockPtr block = { } ) {
			static_assert( sizeof...( EndOfBlock ) > 0,
			               "Must specify at least one end of block tokens" );
			auto const scope_of_locals = locals_scope( state );
			auto const scope_of_unused = unused_scope( state, lex_parts );
			if( not block ) {
				block = daw::make_unique<ast::ASTNodeBlock>( );
			}
			state.open_blocks.emplace_back( block_ends<EndOfBlock...>( ),
			                                state.statement_line ? state.statement_line : lex_parts[0].line );
			while( ( ( lex_parts[0].type != EndOfBlock ) and ... ) ) {
				if( lex_parts[0].type == LexTypes::EndOfFile ) {
					// The mistake is where the block starts
					auto const &[ends, start] = state.open_blocks.back( );
					auto error = impl::compile_error(
					  std::format( "This block is not ended: the file ends before its {}", ends ),
					  impl::source_location{ start, 0, state.file } );
					error.located = true;
					throw error;
				}
				if( accept( lex_parts, LexTypes::EndOfLine ) ) {
					continue;
				}
				auto const line = lex_parts[0].line;
				state.statement_line = line;
				auto statement = parse_statement( lex_parts, state );
				locate( statement, line, state );
				block->append( std::move( statement ) );
			}
			state.open_blocks.pop_back( );
			return block;
		}

		/// Parses a loop body, tracking that BREAK and CONTINUE are allowed
		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_loop_body( lexer_range &lex_parts, parser_state &state,
		                 ast::ASTNodeBlockPtr block = { } ) {
			++state.loop_depth;
			auto result =
			  parse_block<EndOfBlock...>( lex_parts, state, std::move( block ) );
			--state.loop_depth;
			return result;
		}

		/// Remembers a VAR or parameter, to warn if nothing uses it.  Those of the
		/// prelude and the libraries that come with the compiler are not looked at
		constexpr void note_local( parser_state &state, std::string name, LexValue const &token,
		                           lexer_range const &after, bool is_parameter ) {
			if( not ast::is_system( state.file ) and name != "_" and not name.starts_with( "$" ) ) {
				state.unchecked_locals.push_back( { std::move( name ), is_parameter,
				                                    impl::source_location{ token.line, token.column, state.file },
				                                    after.data( ) } );
			}
		}

		/// VAR ident = expression, or VAR ident AS Type.  VAR has been consumed
		[[nodiscard]] constexpr ast::ASTNodeStatementVarPtr
		parse_statement_var( lexer_range &lex_parts, parser_state &state ) {
			auto const token = lex_parts[0];
			auto ident = daw::make_unique<ast::ASTNodeIdentifier>(
			  expect_identifier( lex_parts, "Expected identifier after VAR" ) );
			daw_fail_if( ident->identifier_name == "_",
			             "VAR cannot declare _.  Write _ = value to ignore a value" );
			// From the next statement on, but its own value can use what it hides
			auto const name = ident->identifier_name;
			ast::ASTNodeStatementVarPtr result;
			if( accept( lex_parts, LexTypes::As ) ) {
				result = daw::make_unique<ast::ASTNodeStatementVar>(
				  std::move( ident ), parse_type( lex_parts, state ) );
				result->alignment = parse_alignment( lex_parts, state );
			} else {
				expect( lex_parts, LexTypes::Equal, "Expected = or AS in VAR statement" );
				result = daw::make_unique<ast::ASTNodeStatementVar>(
				  std::move( ident ),
				  parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>( lex_parts, state ) );
			}
			state.add_local( name );
			note_local( state, name, token, lex_parts, false );
			return result;
		}

		/// CONST ident = expression.  CONST has been consumed
		[[nodiscard]] constexpr ast::ASTNodeStatementConstPtr
		parse_statement_const( lexer_range &lex_parts, parser_state &state ) {
			auto name = expect_identifier( lex_parts, "Expected identifier after CONST" );
			expect( lex_parts, LexTypes::Equal, "Expected = in CONST statement" );
			auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
			expect_end_of_statement( lex_parts );
			state.add_local( std::string( name ) );
			return daw::make_unique<ast::ASTNodeStatementConst>( name,
			                                                     std::move( value ) );
		}

		/// ALIAS identifier = Type, or ALIAS identifier = TYPEOF( expression ).
		/// ALIAS has been consumed
		[[nodiscard]] constexpr ast::ASTNodeStatementAliasPtr
		parse_statement_alias( lexer_range &lex_parts, parser_state &state ) {
			auto name = daw::make_unique<ast::ASTNodeExpressionTypeName>(
			  expect_identifier( lex_parts, "Expected identifier after ALIAS" ) );
			expect( lex_parts, LexTypes::Equal, "Expected = in ALIAS statement" );
			auto aliased_to = [&]( ) -> ast::ASTNodeExpressionTypeIdPtr {
				return parse_type( lex_parts, state );
			}( );
			expect_end_of_statement( lex_parts );
			state.alias_names.insert( state.prefix( ) + name->identifier );
			state.alias_names.insert( name->identifier );
			return daw::make_unique<ast::ASTNodeStatementAlias>(
			  std::move( name ), std::move( aliased_to ) );
		}

		/// IF expression THEN ... {ELSEIF expression THEN ...} {ELSE ...} ENDIF.
		/// IF or ELSEIF has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_if( lexer_range &lex_parts, parser_state &state ) {
			auto condition = parse_expression<LexTypes::Then>( lex_parts, state );
			expect( lex_parts, LexTypes::Then, "Expected THEN in IF statement" );
			expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after THEN" );
			auto block_true =
			  parse_block<LexTypes::Else, LexTypes::ElseIf, LexTypes::EndIf>(
			    lex_parts, state );
			if( accept( lex_parts, LexTypes::EndIf ) ) {
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
				  std::move( condition ), std::move( block_true ) );
			}
			auto block_false = daw::make_unique<ast::ASTNodeBlock>( );
			if( accept( lex_parts, LexTypes::ElseIf ) ) {
				// The nested IF consumes the ENDIF
				block_false->append( parse_statement_if( lex_parts, state ) );
			} else {
				expect( lex_parts, LexTypes::Else, "Expected ELSE" );
				expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after ELSE" );
				block_false = parse_block<LexTypes::EndIf>( lex_parts, state );
				expect( lex_parts, LexTypes::EndIf, "Expected ENDIF" );
				expect_end_of_statement( lex_parts );
			}
			return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  std::move( condition ), std::move( block_true ),
			  std::move( block_false ) );
		}

		/// A block followed by IF condition THEN BREAK, for loops that test at the
		/// start or end
		[[nodiscard]] constexpr ast::ASTNodePtr
		make_break_if( ast::ASTNodeExpressionPtr condition ) {
			auto cond_body = daw::make_unique<ast::ASTNodeBlock>( );
			cond_body->append( daw::make_unique<ast::ASTNodeStatementBreak>( ) );
			return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  std::move( condition ), std::move( cond_body ) );
		}

		/// An infix operator call, lhs op rhs, using the registered operator
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		make_infix( daw::string_view name, ast::ASTNodeExpressionPtr lhs,
		            ast::ASTNodeExpressionPtr rhs, parser_state &state ) {
			auto op = state.find_op( name, operator_type::Infix );
			daw_fail_if( not op, "Required infix operator is not defined" );
			return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
			  op->name, op->precedence, std::move( lhs ), std::move( rhs ) );
		}

		/// A call to a function by name, such as one defined in the prelude
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		make_call( daw::string_view name,
		           daw::vector<ast::ASTNodeExpressionPtr> args,
		           parser_state &state ) {
			auto result = daw::make_unique<ast::ASTNodeExpressionFunctionCall>(
			  name, std::move( args ) );
			state.register_function_call( *result );
			return result;
		}

		/// FOR counter = first TO {CONST} last {STEP {CONST} step} ... NEXT.  FOR
		/// has been consumed.  last is exclusive in both directions.  It becomes,
		/// in its own scope,
		///   VAR counter = first
		///   IF __WithinBoundary( counter, last, step ) THEN
		///     LOOP
		///       ...
		///     STEP BLOCK, also run by CONTINUE
		///       VAR $step = step
		///       IF __CrossesBoundary( counter, last, $step ) THEN BREAK
		///       counter = counter + $step
		///     ENDLOOP
		///   ENDIF
		/// so last and step are evaluated once per iteration and the counter never
		/// steps past last.  __WithinBoundary and __CrossesBoundary are in the prelude.
		/// CONST evaluates last or step once, before the loop, into $last or
		/// $step, which the loop then uses.
		/// Every use of last and step is written $Counter( ... ), where $Counter is
		/// an ALIAS of the counter's type.  That converts them implicitly to it, and
		/// gives a literal the counter's type
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_loop_for( lexer_range &lex_parts, parser_state &state ) {
			auto const scope_of_locals = locals_scope( state );
			constexpr daw::string_view last_var = "$last";
			constexpr daw::string_view step_var = "$step";
			constexpr daw::string_view counter_type = "$Counter";
			auto ident = []( daw::string_view name ) -> ast::ASTNodeExpressionPtr {
				return daw::make_unique<ast::ASTNodeIdentifier>( name );
			};

			auto counter_text = std::string( expect_identifier( lex_parts, "Expected counter name after FOR" ) );
			if( counter_text == "_" ) {
				// The loop itself uses its counter, under a name nothing else can
				counter_text = state.ignored_name( );
			}
			auto const counter_name = daw::string_view( counter_text.data( ), counter_text.size( ) );
			expect( lex_parts, LexTypes::Equal, "Expected = after FOR loop counter" );
			auto first_expr = parse_expression<LexTypes::To>( lex_parts, state );
			state.add_local( std::string( counter_name ) );
			expect( lex_parts, LexTypes::To, "Expected TO in FOR loop" );
			bool const last_is_const = accept( lex_parts, LexTypes::Const );
			// Without CONST, last and step are each used twice.  The second use is
			// parsed again from the same tokens, up to and including the token that
			// ends them
			auto const last_first = lex_parts.data( );
			auto last_expr =
			  parse_expression<LexTypes::Step, LexTypes::EndOfLine>( lex_parts, state );
			auto const last_end = lex_parts.data( ) + 1;
			bool step_is_const = false;
			LexValue *step_first = nullptr;
			LexValue *step_end = nullptr;
			auto step_expr = [&]( ) -> ast::ASTNodeExpressionPtr {
				if( accept( lex_parts, LexTypes::Step ) ) {
					step_is_const = accept( lex_parts, LexTypes::Const );
					step_first = lex_parts.data( );
					auto result = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
					step_end = lex_parts.data( ) + 1;
					return result;
				}
				// The default step of 1 never changes
				step_is_const = true;
				return make_unsigned_literal( 1U );
			}( );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line at end of FOR statement" );

			auto scope = daw::make_unique<ast::ASTNodeBlock>( );
			auto counter = [&] { return ident( counter_name ); };
			auto args = []( auto... exprs ) {
				auto result = daw::vector<ast::ASTNodeExpressionPtr>( );
				( result.push_back( std::move( exprs ) ), ... );
				return result;
			};

			scope->append( daw::make_unique<ast::ASTNodeStatementVar>(
			  daw::make_unique<ast::ASTNodeIdentifier>( counter_name ),
			  std::move( first_expr ) ) );
			scope->append( daw::make_unique<ast::ASTNodeStatementAlias>(
			  daw::make_unique<ast::ASTNodeExpressionTypeName>( counter_type ),
			  daw::make_unique<ast::ASTNodeStatementTypeOf>( counter( ) ) ) );
			auto as_counter = [&]( ast::ASTNodeExpressionPtr expr ) {
				auto result =
				  daw::make_unique<ast::ASTNodeExpressionFunctionCall>( counter_type );
				result->add_param( std::move( expr ) );
				return ast::ASTNodeExpressionPtr( std::move( result ) );
			};
			if( last_is_const ) {
				scope->append( daw::make_unique<ast::ASTNodeStatementVar>(
				  daw::make_unique<ast::ASTNodeIdentifier>( last_var ),
				  as_counter( std::move( last_expr ) ) ) );
			}
			if( step_is_const ) {
				scope->append( daw::make_unique<ast::ASTNodeStatementVar>(
				  daw::make_unique<ast::ASTNodeIdentifier>( step_var ),
				  as_counter( std::move( step_expr ) ) ) );
			}

			// The use before the loop, then the use in the step block
			auto last_before = [&]( ) -> ast::ASTNodeExpressionPtr {
				if( last_is_const ) {
					return ident( last_var );
				}
				auto r = lexer_range( last_first, last_end );
				return as_counter(
				  parse_expression<LexTypes::Step, LexTypes::EndOfLine>( r, state ) );
			};
			auto last_in_step = [&]( ) -> ast::ASTNodeExpressionPtr {
				if( last_is_const ) {
					return ident( last_var );
				}
				return as_counter( std::move( last_expr ) );
			};
			auto step_before = [&]( ) -> ast::ASTNodeExpressionPtr {
				if( step_is_const ) {
					return ident( step_var );
				}
				auto r = lexer_range( step_first, step_end );
				return as_counter( parse_expression<LexTypes::EndOfLine>( r, state ) );
			};

			auto loop_body = parse_loop_body<LexTypes::Next>( lex_parts, state );
			expect( lex_parts, LexTypes::Next, "Expected NEXT at end of FOR loop" );
			expect_end_of_statement( lex_parts );

			auto step_body = daw::make_unique<ast::ASTNodeBlock>( );
			if( not step_is_const ) {
				step_body->append( daw::make_unique<ast::ASTNodeStatementVar>(
				  daw::make_unique<ast::ASTNodeIdentifier>( step_var ),
				  as_counter( std::move( step_expr ) ) ) );
			}
			step_body->append( make_break_if(
			  make_call( "__CrossesBoundary",
			             args( counter( ), last_in_step( ), ident( step_var ) ),
			             state ) ) );
			step_body->append(
			  daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
			    counter( ),
			    make_infix( "+", counter( ), ident( step_var ), state ) ) );

			auto loop_block = daw::make_unique<ast::ASTNodeBlock>( );
			loop_block->append( daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ), std::move( step_body ) ) );

			scope->append( daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  make_call( "__WithinBoundary",
			             args( counter( ), last_before( ), step_before( ) ), state ),
			  std::move( loop_block ) ) );
			return scope;
		}

		/// FOREACH element IN group ... NEXT.  FOREACH has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_loop_for_each( lexer_range &lex_parts,
		                               parser_state &state ) {
			auto const scope_of_locals = locals_scope( state );
			auto const scope_of_unused = unused_scope( state, lex_parts );
			auto const token = lex_parts[0];
			auto const element =
			  std::string( expect_identifier( lex_parts, "Expected element name after FOREACH" ) );
			expect( lex_parts, LexTypes::In, "Expected IN in FOREACH loop" );
			auto group = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			state.add_local( element );
			note_local( state, element, token, lex_parts, false );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line at end of FOREACH statement" );
			auto loop_body = parse_loop_body<LexTypes::Next>( lex_parts, state );
			expect( lex_parts, LexTypes::Next, "Expected NEXT at end of FOREACH loop" );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementLoopForEach>(
			  element, std::move( group ), std::move( loop_body ) );
		}

		/// WHILE condition ... WEND becomes LOOP IF NOT condition THEN BREAK ...
		/// ENDLOOP.  WHILE has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_loop_while_wend( lexer_range &lex_parts,
		                                 parser_state &state ) {
			auto condition = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line after WHILE condition" );
			auto loop_body = daw::make_unique<ast::ASTNodeBlock>( );
			loop_body->append(
			  make_break_if( negate_expression( std::move( condition ), state ) ) );
			loop_body =
			  parse_loop_body<LexTypes::WEnd>( lex_parts, state, std::move( loop_body ) );
			expect( lex_parts, LexTypes::WEnd, "Expected WEND at end of WHILE loop" );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		/// REPEAT ... UNTIL condition becomes LOOP ... IF condition THEN BREAK
		/// ENDLOOP.  REPEAT has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_loop_repeat_until( lexer_range &lex_parts,
		                                   parser_state &state ) {
			expect( lex_parts, LexTypes::EndOfLine,
			        "Unexpected text after REPEAT statement" );
			auto loop_body = parse_loop_body<LexTypes::Until>( lex_parts, state );
			expect( lex_parts, LexTypes::Until, "Expected UNTIL at end of REPEAT loop" );
			auto exit_condition = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
			expect_end_of_statement( lex_parts );
			loop_body->append( make_break_if( std::move( exit_condition ) ) );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		/// LOOP ... ENDLOOP.  LOOP has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_loop( lexer_range &lex_parts, parser_state &state ) {
			expect( lex_parts, LexTypes::EndOfLine,
			        "Unexpected text after LOOP statement" );
			auto loop_body = parse_loop_body<LexTypes::EndLoop>( lex_parts, state );
			expect( lex_parts, LexTypes::EndLoop, "Expected ENDLOOP at end of LOOP" );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		/// SWITCH expression ... ENDSWITCH.  SWITCH has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_switch( lexer_range &lex_parts, parser_state &state ) {
			auto result = [&] {
				if( peek_reflection( lex_parts, state ) == "typeof" ) {
					// SWITCH std.refl.typeof( expression ): the CASEs are types
					(void)qualified_name( lex_parts, state, std::string( lex_parts.pop_front( ).part ) );
					expect( lex_parts, LexTypes::LeftBracket, "Expected ( after std.refl.typeof" );
					auto sw = daw::make_unique<ast::ASTNodeStatementSwitch>(
					  parse_expression<LexTypes::RightBracket>( lex_parts, state ) );
					expect( lex_parts, LexTypes::RightBracket, "Expected ) at end of std.refl.typeof" );
					sw->on_type = true;
					return sw;
				}
				return daw::make_unique<ast::ASTNodeStatementSwitch>(
				  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) );
			}( );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line after SWITCH expression" );
			while( not accept( lex_parts, LexTypes::EndSwitch ) ) {
				if( accept( lex_parts, LexTypes::EndOfLine ) ) {
					continue;
				}
				if( accept( lex_parts, LexTypes::Case ) ) {
					auto values = daw::vector<ast::ASTNodeSwitchCaseValuePtr>( );
					while( true ) {
						// An array type, e.g. Int64[], in a SWITCH on types.  Other types
						// are names, which parse as identifiers
						auto const query = peek_reflection( lex_parts, state );
						bool const array_type =
						  ( lex_parts[0].type == LexTypes::Identifier and
						    lex_parts[1].type == LexTypes::LeftSquareBracket and
						    ( lex_parts[2].type == LexTypes::RightSquareBracket or
						      lex_parts[2].type == LexTypes::Comma ) ) or
						  query == "typeof" or query == "elementtype";
						auto first =
						  array_type
						    ? ast::ASTNodeExpressionPtr( parse_type( lex_parts, state ) )
						    : parse_expression<LexTypes::Comma, LexTypes::To, LexTypes::EndOfLine>(
						        lex_parts, state );
						if( accept( lex_parts, LexTypes::To ) ) {
							values.push_back( daw::make_unique<ast::ASTNodeSwitchCaseValue>(
							  std::move( first ),
							  parse_expression<LexTypes::Comma, LexTypes::EndOfLine>( lex_parts,
							                                                          state ) ) );
						} else {
							values.push_back( daw::make_unique<ast::ASTNodeSwitchCaseValue>(
							  std::move( first ) ) );
						}
						if( not accept( lex_parts, LexTypes::Comma ) ) {
							break;
						}
					}
					expect( lex_parts, LexTypes::EndOfLine,
					        "Expected end of line after CASE values" );
					auto body =
					  parse_block<LexTypes::Case, LexTypes::Default, LexTypes::EndSwitch>(
					    lex_parts, state );
					daw_fail_if( body->body.empty( ),
					             "An empty CASE is not allowed.  There is no fallthrough; "
					             "list the values together in one CASE" );
					result->cases.push_back( daw::make_unique<ast::ASTNodeSwitchCase>(
					  std::move( values ), std::move( body ) ) );
					continue;
				}
				if( accept( lex_parts, LexTypes::Default ) ) {
					daw_fail_if( static_cast<bool>( result->default_body ),
					             "A SWITCH can only have one DEFAULT" );
					expect( lex_parts, LexTypes::EndOfLine,
					        "Expected end of line after DEFAULT" );
					result->default_body =
					  parse_block<LexTypes::Case, LexTypes::Default, LexTypes::EndSwitch>(
					    lex_parts, state );
					continue;
				}
				impl::do_error( "Expected CASE, DEFAULT or ENDSWITCH" );
			}
			expect_end_of_statement( lex_parts );
			return result;
		}

		/// TRY ... CATCH ... FINALLY ... ENDTRY.  TRY has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_try( lexer_range &lex_parts, parser_state &state ) {
			expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after TRY" );
			auto result = daw::make_unique<ast::ASTNodeStatementTry>(
			  parse_block<LexTypes::Catch, LexTypes::Finally, LexTypes::EndTry>(
			    lex_parts, state ) );
			while( accept( lex_parts, LexTypes::Catch ) ) {
				auto const catch_locals = locals_scope( state );
				auto const catch_unused = unused_scope( state, lex_parts );
				auto c = daw::make_unique<ast::ASTNodeCatch>( );
				if( accept( lex_parts, LexTypes::LeftBracket ) ) {
					auto const token = lex_parts[0];
					c->variable = expect_identifier( lex_parts, "Expected error variable in CATCH" );
					state.add_local( std::string( c->variable ) );
					note_local( state, std::string( c->variable ), token, lex_parts, false );
					if( accept( lex_parts, LexTypes::As ) ) {
						c->type = parse_type( lex_parts, state );
					}
					expect( lex_parts, LexTypes::RightBracket, "Expected ) in CATCH" );
				}
				expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after CATCH" );
				++state.catch_depth;
				c->body = parse_block<LexTypes::Catch, LexTypes::Finally, LexTypes::EndTry>(
				  lex_parts, state );
				--state.catch_depth;
				result->catches.push_back( std::move( c ) );
			}
			if( accept( lex_parts, LexTypes::Finally ) ) {
				expect( lex_parts, LexTypes::EndOfLine,
				        "Expected end of line after FINALLY" );
				result->finally_body = parse_block<LexTypes::EndTry>( lex_parts, state );
			}
			daw_fail_if( result->catches.empty( ) and not result->finally_body,
			             "A TRY needs a CATCH or a FINALLY" );
			expect( lex_parts, LexTypes::EndTry, "Expected ENDTRY" );
			expect_end_of_statement( lex_parts );
			return result;
		}

		/// THROW value, or THROW alone inside a CATCH.  THROW has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_throw( lexer_range &lex_parts, parser_state &state ) {
			if( lex_parts[0].type == LexTypes::EndOfLine or
			    lex_parts[0].type == LexTypes::EndOfFile ) {
				daw_fail_if( state.catch_depth == 0,
				             "THROW without a value is only allowed inside a CATCH" );
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementThrow>( nullptr );
			}
			auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementThrow>( std::move( value ) );
		}

		/// RETURN {expression}.  RETURN has been consumed
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_return( lexer_range &lex_parts, parser_state &state ) {
			if( lex_parts[0].type == LexTypes::EndOfLine or
			    lex_parts[0].type == LexTypes::EndOfFile ) {
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementReturn>( nullptr );
			}
			auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementReturn>( std::move( value ) );
		}

		/// An assignment, target = expression, or an expression such as a call
		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement_expression( lexer_range &lex_parts, parser_state &state ) {
			// _ = value evaluates it and ignores it
			if( lex_parts.size( ) > 1 and is_word( lex_parts[0], "_" ) and lex_parts[1].type == LexTypes::Equal ) {
				lex_parts.remove_prefix( 2 );
				auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>( lex_parts, state );
				expect_end_of_statement( lex_parts );
				value->is_discarded = true;
				return value;
			}
			auto lhs = parse_unary( lex_parts, state );
			if( accept( lex_parts, LexTypes::Equal ) ) {
				daw_fail_if( not is_assignable( lhs.get( ) ),
				             "Only a variable, an element or a member can be assigned to" );
				auto rhs = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
				  lex_parts, state );
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
				  std::move( lhs ), std::move( rhs ) );
			}
			auto expr =
			  parse_binary_rest( lex_parts, state, std::move( lhs ), max_precedence );
			daw_fail_if( lex_parts[0].type != LexTypes::EndOfLine and
			               lex_parts[0].type != LexTypes::EndOfFile,
			             "Unexpected token after expression" );
			expect_end_of_statement( lex_parts );
			return expr;
		}

		/// ASM "template" {OUTPUTS( variable = "constraint", ... )}
		/// {INPUTS( "constraint" = expression, ... )} {CLOBBERS( "name", ... )}
		/// It becomes a call of a generated INTRINSIC "asm", whose outputs are
		/// MUTABLE parameters and inputs read-only ones, so that checking treats
		/// them as any call's.  Its parameters have no types, so it is made for
		/// the operands' types
		[[nodiscard]] ast::ASTNodePtr parse_statement_asm( lexer_range &lex_parts,
		                                                   parser_state &state ) {
			lex_parts.remove_prefix( );
			auto const text = expect_string( lex_parts, "Expected the assembly after ASM" );
			auto const name = std::format( "__asm.{}", state.asm_count++ );
			auto declare =
			  daw::make_unique<ast::ASTNodeStatementDeclare>( name, ast::DeclareSource::Intrinsic, "asm" );
			// The escapes that separate instructions, and quotes
			for( std::size_t n = 0; n < text.size( ); ++n ) {
				if( text[n] == '\\' and n + 1 < text.size( ) ) {
					switch( text[++n] ) {
					case 'n':
						declare->asm_template += '\n';
						continue;
					case 't':
						declare->asm_template += '\t';
						continue;
					case '"':
					case '\\':
						declare->asm_template += text[n];
						continue;
					default:
						impl::do_error( std::format( "ASM text knows the escapes \\n, \\t, \\\" and \\\\, not "
						                       "\\{}",
						                       text[n] ) );
					}
				}
				declare->asm_template += text[n];
			}
			auto call = daw::make_unique<ast::ASTNodeExpressionFunctionCall>( name );
			auto outputs = std::vector<std::string>( );
			auto inputs = std::vector<std::string>( );
			auto clobbers = std::vector<std::string>( );
			bool seen_inputs = false;
			while( not lex_parts.empty( ) and lex_parts[0].type == LexTypes::Identifier ) {
				if( is_word( lex_parts[0], "OUTPUTS" ) ) {
					daw_fail_if( not outputs.empty( ) or seen_inputs or not clobbers.empty( ),
					             "OUTPUTS comes first in an ASM statement, once" );
					lex_parts.remove_prefix( );
					expect( lex_parts, LexTypes::LeftBracket, "Expected ( after OUTPUTS" );
					while( true ) {
						auto const variable = expect_identifier(
						  lex_parts, "Expected the variable of an ASM output" );
						expect( lex_parts, LexTypes::Equal, "Expected = after the variable of an ASM output" );
						outputs.push_back(
						  expect_string( lex_parts, "Expected the constraint of an ASM output" ) );
						auto param = daw::make_unique<ast::ASTNodeDeclareParam>(
						  std::format( "out{}", outputs.size( ) ) );
						param->is_mutable = true;
						declare->params.push_back( std::move( param ) );
						call->params.push_back( daw::make_unique<ast::ASTNodeIdentifier>( variable ) );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							continue;
						}
						expect( lex_parts, LexTypes::RightBracket, "Expected , or ) after an ASM output" );
						break;
					}
				} else if( is_word( lex_parts[0], "INPUTS" ) ) {
					daw_fail_if( seen_inputs or not clobbers.empty( ),
					             "INPUTS comes after OUTPUTS in an ASM statement, once" );
					seen_inputs = true;
					lex_parts.remove_prefix( );
					expect( lex_parts, LexTypes::LeftBracket, "Expected ( after INPUTS" );
					while( true ) {
						inputs.push_back(
						  expect_string( lex_parts, "Expected the constraint of an ASM input" ) );
						expect( lex_parts, LexTypes::Equal, "Expected = after the constraint of an ASM input" );
						call->params.push_back(
						  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state ) );
						declare->params.push_back( daw::make_unique<ast::ASTNodeDeclareParam>(
						  std::format( "in{}", inputs.size( ) ) ) );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							continue;
						}
						expect( lex_parts, LexTypes::RightBracket, "Expected , or ) after an ASM input" );
						break;
					}
				} else if( is_word( lex_parts[0], "CLOBBERS" ) ) {
					daw_fail_if( not clobbers.empty( ), "CLOBBERS comes last in an ASM statement, once" );
					lex_parts.remove_prefix( );
					expect( lex_parts, LexTypes::LeftBracket, "Expected ( after CLOBBERS" );
					while( true ) {
						clobbers.push_back( expect_string( lex_parts, "Expected a name in CLOBBERS" ) );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							continue;
						}
						expect( lex_parts, LexTypes::RightBracket, "Expected , or ) after a CLOBBERS name" );
						break;
					}
				} else {
					break;
				}
			}
			expect_end_of_statement( lex_parts );
			// LLVM's constraints: outputs, inputs, then what it changes.  An ASM
			// statement may also read or write any memory
			auto constraints = std::string( );
			auto add = [&]( std::string const &c ) {
				constraints += ( constraints.empty( ) ? "" : "," ) + c;
			};
			for( auto const &c : outputs ) {
				add( c );
			}
			for( auto const &c : inputs ) {
				add( c );
			}
			for( auto const &c : clobbers ) {
				add( "~{" + c + "}" );
			}
			add( "~{memory}" );
			declare->asm_constraints = constraints;
			declare->file = state.file;
			state.generated.push_back( std::move( declare ) );
			return call;
		}

		[[nodiscard]] constexpr ast::ASTNodePtr
		parse_statement( lexer_range &lex_parts, parser_state &state ) {
			if( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Identifier and
			    is_word( lex_parts[0], "ASM" ) and lex_parts[1].type == LexTypes::String ) {
				return parse_statement_asm( lex_parts, state );
			}
			if( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Identifier and
			    is_word( lex_parts[0], "SCOPE" ) and
			    ( lex_parts[1].type == LexTypes::EndOfLine or lex_parts[1].type == LexTypes::EndOfFile ) ) {
				lex_parts.remove_prefix( );
				expect_end_of_statement( lex_parts );
				auto block = parse_block<LexTypes::EndScope>( lex_parts, state );
				expect( lex_parts, LexTypes::EndScope, "Expected ENDSCOPE" );
				expect_end_of_statement( lex_parts );
				return block;
			}
			switch( lex_parts[0].type ) {
			case LexTypes::Alias:
				lex_parts.remove_prefix( );
				return parse_statement_alias( lex_parts, state );
			case LexTypes::Break:
				lex_parts.remove_prefix( );
				daw_fail_if( state.loop_depth == 0, "BREAK found outside a loop" );
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementBreak>( );
			case LexTypes::Continue:
				lex_parts.remove_prefix( );
				daw_fail_if( state.loop_depth == 0, "CONTINUE found outside a loop" );
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementContinue>( );
			case LexTypes::Const:
				lex_parts.remove_prefix( );
				return parse_statement_const( lex_parts, state );
			case LexTypes::For:
				lex_parts.remove_prefix( );
				return parse_statement_loop_for( lex_parts, state );
			case LexTypes::ForEach:
				lex_parts.remove_prefix( );
				return parse_statement_loop_for_each( lex_parts, state );
			case LexTypes::If:
				lex_parts.remove_prefix( );
				return parse_statement_if( lex_parts, state );
			case LexTypes::Var: {
				lex_parts.remove_prefix( );
				auto result = parse_statement_var( lex_parts, state );
				expect_end_of_statement( lex_parts );
				return result;
			}
			case LexTypes::Let:
				impl::do_error( "LET is reserved.  Use VAR to declare a variable" );
			case LexTypes::Loop:
				lex_parts.remove_prefix( );
				return parse_statement_loop( lex_parts, state );
			case LexTypes::Repeat:
				lex_parts.remove_prefix( );
				return parse_statement_loop_repeat_until( lex_parts, state );
			case LexTypes::Return:
				lex_parts.remove_prefix( );
				return parse_statement_return( lex_parts, state );
			case LexTypes::Switch:
				lex_parts.remove_prefix( );
				return parse_statement_switch( lex_parts, state );
			case LexTypes::Throw:
				lex_parts.remove_prefix( );
				return parse_statement_throw( lex_parts, state );
			case LexTypes::Try:
				lex_parts.remove_prefix( );
				return parse_statement_try( lex_parts, state );
			case LexTypes::While:
				lex_parts.remove_prefix( );
				return parse_statement_loop_while_wend( lex_parts, state );
			case LexTypes::Class:
			case LexTypes::Declare:
			case LexTypes::Function:
			case LexTypes::Operator:
			case LexTypes::Cache:
			case LexTypes::Private:
			case LexTypes::Public:
			case LexTypes::Enum:
			case LexTypes::Unsafe:
				impl::do_error(
				  "Declarations are only allowed at the top level, or in a CLASS" );
			case LexTypes::Else:
			case LexTypes::ElseIf:
			case LexTypes::EndClass:
			case LexTypes::EndEnum:
			case LexTypes::EndFunction:
			case LexTypes::EndIf:
			case LexTypes::EndLoop:
			case LexTypes::EndOperator:
			case LexTypes::EndScope:
			case LexTypes::EndSwitch:
			case LexTypes::EndTry:
			case LexTypes::Namespace:
			case LexTypes::EndNamespace:
			case LexTypes::Next:
			case LexTypes::Until:
			case LexTypes::WEnd:
			case LexTypes::Case:
			case LexTypes::Catch:
			case LexTypes::Default:
			case LexTypes::Finally:
				if( not state.open_blocks.empty( ) ) {
					impl::do_error( std::format( "{} does not end the block that starts on line {}, which "
					                             "needs {} first",
					                             block_word( lex_parts[0].type ),
					                             state.open_blocks.back( ).second,
					                             state.open_blocks.back( ).first ) );
				}
				impl::do_error( std::format( "{} has no block to end", block_word( lex_parts[0].type ) ) );
			case LexTypes::Unknown:
			case LexTypes::As:
			case LexTypes::Block:
			case LexTypes::Comma:
			case LexTypes::Dot:
			case LexTypes::EndBlock:
			case LexTypes::EndOfFile:
			case LexTypes::EndOfLine:
			case LexTypes::Equal:
			case LexTypes::False:
			case LexTypes::Identifier:
			case LexTypes::In:
			case LexTypes::Inf:
			case LexTypes::Integer:
			case LexTypes::Intrinsic:
			case LexTypes::Is:
			case LexTypes::LeftBracket:
			case LexTypes::LeftCurlyBracket:
			case LexTypes::LeftSquareBracket:
			case LexTypes::Lib:
			case LexTypes::Mutable:
			case LexTypes::NaN:
			case LexTypes::Number:
			case LexTypes::OperatorPrecedence:
			case LexTypes::RightBracket:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::StartOfFile:
			case LexTypes::Step:
			case LexTypes::String:
			case LexTypes::Then:
			case LexTypes::To:
			case LexTypes::True:
			default:
				return parse_statement_expression( lex_parts, state );
			}
		}

		// ****************************************************************
		// Declarations
		// ****************************************************************

		/// ( of T{, U...} ) in a declaration: the names of its types.  Empty when
		/// it is not next
		/// ( of T, N AS Int64 CONST ).  numbers gets those that are numbers
		[[nodiscard]] constexpr std::vector<std::string> parse_type_names( lexer_range &lex_parts, parser_state &state,
		                                                                   std::vector<std::string> &numbers ) {
			auto result = std::vector<std::string>( );
			if( not starts_type_arguments( lex_parts ) ) {
				return result;
			}
			lex_parts.remove_prefix( );
			skip_newlines( lex_parts );
			lex_parts.remove_prefix( );
			do {
				skip_newlines( lex_parts );
				result.emplace_back( expect_identifier( lex_parts, "Expected a name for a type after of" ) );
				state.add_local( result.back( ) );
				state.type_names.insert( result.back( ) );
				skip_newlines( lex_parts );
				if( accept( lex_parts, LexTypes::As ) ) {
					skip_newlines( lex_parts );
					auto const type = expect_identifier( lex_parts, "Expected Int64 after AS in ( of ... )" );
					skip_newlines( lex_parts );
					daw_fail_if( type != "Int64" or not accept( lex_parts, LexTypes::Const ),
					             "A number in ( of ... ) is written " + result.back( ) + " as Int64 const" );
					numbers.push_back( result.back( ) );
					skip_newlines( lex_parts );
				}
			} while( accept( lex_parts, LexTypes::Comma ) );
			expect( lex_parts, LexTypes::RightBracket, "Expected , or ) after a type's name in ( of ... )" );
			return result;
		}

		/// ( {ident {AS Type} {MUTABLE} {= default}{, ...}} )
		[[nodiscard]] constexpr daw::vector<ast::ASTNodeStatementFunctionParamPtr>
		parse_parameters( lexer_range &lex_parts, parser_state &state ) {
			expect( lex_parts, LexTypes::LeftBracket, "Expected ( before parameters" );
			auto const in_brackets = bracket_scope( state );
			auto params = daw::vector<ast::ASTNodeStatementFunctionParamPtr>( );
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::RightBracket ) ) {
				return params;
			}
			while( true ) {
				skip_newlines( lex_parts );
				auto const param_line = lex_parts[0].line;
				// ...name is a pack: the rest of the arguments
				bool const is_pack = lex_parts.size( ) > 3 and lex_parts[0].type == LexTypes::Dot and
				                     lex_parts[1].type == LexTypes::Dot and
				                     lex_parts[2].type == LexTypes::Dot;
				if( is_pack ) {
					lex_parts.remove_prefix( 3 );
				}
				auto const token = lex_parts[0];
				auto param = daw::make_unique<ast::ASTNodeStatementFunctionParam>(
				  expect_identifier( lex_parts, "Expected parameter name" ) );
				locate( param, param_line, state );
				state.add_local( param->name );
				note_local( state, param->name, token, lex_parts, true );
				param->is_pack = is_pack;
				skip_newlines( lex_parts );
				if( accept( lex_parts, LexTypes::As ) ) {
					skip_newlines( lex_parts );
					param->type = parse_type( lex_parts, state );
					skip_newlines( lex_parts );
				}
				if( accept( lex_parts, LexTypes::Mutable ) ) {
					param->is_mutable = true;
					skip_newlines( lex_parts );
				}
				if( accept( lex_parts, LexTypes::Const ) ) {
					param->is_const = true;
					skip_newlines( lex_parts );
				}
				param->is_type = param->type and param->type->identifier == "Type" and
				                 param->type->rank == 0 and param->type->extent_exprs.empty( );
				if( param->is_type ) {
					state.type_names.insert( param->name );
				}
				daw_fail_if( param->is_type and ( param->is_mutable or is_pack or not param->is_const ),
				             "The parameter " + param->name + " is a type, so it must be CONST: " +
				               param->name + " as Type const" );
				daw_fail_if( param->is_type and lex_parts[0].type == LexTypes::Equal,
				             "The Type parameter " + param->name + " cannot have a default value" );
				daw_fail_if( param->is_const and ( param->is_mutable or is_pack or not param->type ),
				             "The CONST parameter " + param->name + " needs a type, and cannot be MUTABLE or a pack" );
				if( accept( lex_parts, LexTypes::Equal ) ) {
					skip_newlines( lex_parts );
					param->default_value =
					  parse_expression<LexTypes::Comma, LexTypes::RightBracket,
					                   LexTypes::EndOfLine>( lex_parts, state );
					skip_newlines( lex_parts );
				}
				daw_fail_if( is_pack and param->is_mutable,
				             "The pack " + param->name + " cannot be MUTABLE" );
				daw_fail_if( is_pack and param->default_value,
				             "The pack " + param->name +
				               " cannot have a default value; with no arguments it is empty" );
				params.push_back( std::move( param ) );
				if( accept( lex_parts, LexTypes::Comma ) ) {
					daw_fail_if( is_pack, "The pack " + params.back( )->name +
					                        " must be the last parameter" );
					continue;
				}
				expect( lex_parts, LexTypes::RightBracket,
				        "Expected , or ) after parameter" );
				if( not params.empty( ) and params.back( )->is_pack ) {
					for( auto const &p : params ) {
						daw_fail_if( p->default_value,
						             "A function with a pack cannot have default values, as "
						             "the arguments after them would be ambiguous" );
					}
				}
				return params;
			}
		}

		/// Parses a function or operator body with no enclosing loops or CATCHes
		template<LexTypes EndOfBody>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_body( lexer_range &lex_parts, parser_state &state ) {
			auto const loop_depth = state.loop_depth;
			auto const catch_depth = state.catch_depth;
			state.loop_depth = 0;
			state.catch_depth = 0;
			auto result = parse_block<EndOfBody>( lex_parts, state );
			state.loop_depth = loop_depth;
			state.catch_depth = catch_depth;
			return result;
		}

		[[nodiscard]] constexpr bool is_macro_keyword( LexValue const &token ) {
			return token.type == LexTypes::Function and to_upper_ascii( token.part ) == "MACRO";
		}

		[[nodiscard]] constexpr std::string tokens_text( lexer_range const &before, lexer_range const &after ) {
			auto const count = before.size( ) - after.size( );
			std::string text;
			LexValue const *prev = nullptr;
			for( std::size_t i = 0; i < count; ++i ) {
				auto const &tok = before[i];
				if( tok.type == LexTypes::EndOfLine ) {
					continue;
				}
				if( prev ) {
					if( tok.line != prev->line or tok.column > prev->column + prev->part.size( ) ) {
						text.push_back( ' ' );
					}
				}
				text += tok.part;
				prev = &tok;
			}
			return text;
		}

		constexpr void parse_contracts( lexer_range &lex_parts, parser_state &state,
		                                ast::ASTNodeStatementFunctionUser &func ) {
			while( true ) {
				skip_newlines( lex_parts );
				bool const post = is_word( lex_parts[0], "POST" );
				if( ( not post and not is_word( lex_parts[0], "PRE" ) ) or
				    lex_parts[1].type != LexTypes::LeftBracket ) {
					break;
				}
				auto const line = lex_parts[0].line;
				lex_parts.remove_prefix( 2 );
				ast::ASTNodeExpressionPtr condition{ };
				std::string cond_text{ };
				ast::ASTNodeExpressionPtr message{ };
				std::vector<ast::ASTNodeExpressionPtr> message_args{ };
				{
					auto const in_brackets = bracket_scope( state );
					skip_newlines( lex_parts );
					auto const before_cond = lex_parts;
					condition = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
					cond_text = tokens_text( before_cond, lex_parts );
					locate( condition, line, state );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						skip_newlines( lex_parts );
						message = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
						locate( message, line, state );
						while( accept( lex_parts, LexTypes::Comma ) ) {
							skip_newlines( lex_parts );
							auto arg = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
							locate( arg, line, state );
							message_args.push_back( std::move( arg ) );
						}
					}
					expect( lex_parts, LexTypes::RightBracket, "Expected ) after contract condition" );
				}
				expect_end_of_statement( lex_parts );
				func.contracts.push_back(
				  { std::move( condition ), post, std::move( message ), std::move( message_args ),
				    std::move( cond_text ) } );
			}
		}

		constexpr void parse_function_body( lexer_range &lex_parts, parser_state &state,
		                                    ast::ASTNodeStatementFunctionUser &func, bool is_macro ) {
			auto const bracket_depth = state.bracket_depth;
			state.bracket_depth = 0;
			parse_contracts( lex_parts, state, func );
			func.body = parse_body<LexTypes::EndFunction>( lex_parts, state );
			state.bracket_depth = bracket_depth;
			func.end_line = lex_parts[0].line;
			auto const end = is_macro ? "ENDMACRO" : "ENDFUNCTION";
			daw_fail_if( to_upper_ascii( lex_parts[0].part ) != end,
			             is_macro ? "Expected ENDMACRO" : "Expected ENDFUNCTION" );
			lex_parts.remove_prefix( );
		}

		/// FUNCTION( params ) {AS Type} expression, or FUNCTION( params ) {AS
		/// Type} at the end of a line, then a body and ENDFUNCTION.  In the one
		/// line form, target = value assigns, as a statement does, and anything
		/// else is the result
		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		parse_lambda( lexer_range &lex_parts, parser_state &state, bool is_unsafe ) {
			auto const scope_of_locals = locals_scope( state );
			auto const scope_of_unused = unused_scope( state, lex_parts );
			auto const line = lex_parts[0].line;
			bool const is_macro = is_macro_keyword( lex_parts[0] );
			expect( lex_parts, LexTypes::Function, "Expected FUNCTION" );
			auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>( "()" );
			locate( func, line, state );
			func->is_unsafe = is_unsafe;
			func->is_macro = is_macro;
			func->params = parse_parameters( lex_parts, state );
			if( accept( lex_parts, LexTypes::As ) ) {
				func->set_result_type( parse_type( lex_parts, state ) );
			}
			if( lex_parts[0].type == LexTypes::EndOfLine ) {
				lex_parts.remove_prefix( );
				parse_function_body( lex_parts, state, *func, is_macro );
			} else {
				auto const body_line = lex_parts[0].line;
				auto lhs = parse_unary( lex_parts, state );
				auto statement = ast::ASTNodePtr( );
				if( lex_parts[0].type == LexTypes::Equal and is_assignable( lhs.get( ) ) ) {
					// target = value assigns.  A comparison is written in brackets
					lex_parts.remove_prefix( );
					if( state.bracket_depth > 0 ) {
						skip_newlines( lex_parts );
					}
					auto rhs = parse_binary( lex_parts, state, max_precedence );
					statement = daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
					  std::move( lhs ), std::move( rhs ) );
				} else {
					statement = daw::make_unique<ast::ASTNodeStatementReturn>(
					  parse_binary_rest( lex_parts, state, std::move( lhs ), max_precedence ) );
				}
				statement->line = body_line;
				statement->file = state.file;
				func->body = daw::make_unique<ast::ASTNodeBlock>( );
				func->body->append( std::move( statement ) );
				func->end_line = body_line;
			}
			auto result = daw::make_unique<ast::ASTNodeExpressionLambda>( std::move( func ) );
			locate( result, line, state );
			return result;
		}

		/// name( params ) {AS Type} ... ENDFUNCTION.  FUNCTION has been consumed
		/// {WHERE expression} at the end of a declaration.  WHERE is only a keyword
		/// there, so it can be a name elsewhere
		constexpr void parse_where( lexer_range &lex_parts, parser_state &state,
		                            ast::ASTNodeExpressionPtr &where ) {
			if( not is_word( lex_parts[0], "WHERE" ) ) {
				return;
			}
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			where = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			locate( where, line, state );
		}

		[[nodiscard]] constexpr ast::ASTNodeStatementFunctionUserPtr
		parse_statement_function( lexer_range &lex_parts, parser_state &state,
		                          ast::Access access, bool is_unsafe, bool is_macro = false ) {
			auto const scope_of_locals = locals_scope( state );
			auto const scope_of_unused = unused_scope( state, lex_parts );
			auto const line = lex_parts[0].line;
			auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>(
			  expect_identifier( lex_parts, "Expected function name" ) );
			locate( func, line, state );
			func->access = access;
			func->is_macro = is_macro;
			func->is_unsafe = is_unsafe;
			func->type_params = parse_type_names( lex_parts, state, func->number_params );
			func->params = parse_parameters( lex_parts, state );
			if( accept( lex_parts, LexTypes::As ) ) {
				func->set_result_type( parse_type( lex_parts, state ) );
			}
			parse_where( lex_parts, state, func->where );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line after FUNCTION declaration" );
			parse_function_body( lex_parts, state, *func, is_macro );
			expect_end_of_statement( lex_parts );
			state.register_function_definition( *func );
			return func;
		}

		/// The name of an operator being declared: a symbol such as + or <=>, a
		/// word such as CONCAT, [] and []=, or () for a call
		[[nodiscard]] constexpr std::string
		parse_operator_name( lexer_range &lex_parts ) {
			if( lex_parts[0].type == LexTypes::LeftBracket and lex_parts[1].type == LexTypes::RightBracket ) {
				// OPERATOR ()( params ): an object of the class can be called
				lex_parts.remove_prefix( 2 );
				return "()";
			}
			if( accept( lex_parts, LexTypes::LeftSquareBracket ) ) {
				expect( lex_parts, LexTypes::RightSquareBracket,
				        "Expected ] in index operator name" );
				if( accept( lex_parts, LexTypes::Equal ) ) {
					return "[]=";
				}
				return "[]";
			}
			if( accept( lex_parts, LexTypes::Equal ) ) {
				return "=";
			}
			if( accept( lex_parts, LexTypes::As ) ) {
				// A conversion, OPERATOR AS Type
				return "AS";
			}
			return canonical_operator_name(
			  expect_identifier( lex_parts, "Expected operator name" ) );
		}

		/// name( params ) {PRECEDENCE N} {AS Type} ... ENDOPERATOR.  OPERATOR has
		/// been consumed.  Builtin operators are registered by the caller, with
		/// their definition
		[[nodiscard]] constexpr ast::ASTNodeStatementOperatorPtr
		parse_statement_operator( lexer_range &lex_parts, parser_state &state,
		                          bool is_builtin, bool is_unsafe, bool in_class ) {
			auto const scope_of_locals = locals_scope( state );
			auto const scope_of_unused = unused_scope( state, lex_parts );
			auto const line = lex_parts[0].line;
			auto name = parse_operator_name( lex_parts );
			auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>( name );
			locate( func, line, state );
			func->is_unsafe = is_unsafe;
			if( name == "AS" ) {
				// OPERATOR AS Type ... ENDOPERATOR converts self to Type
				daw_fail_if( not in_class,
				             "OPERATOR AS is declared in a CLASS, and converts it to another "
				             "type.  Conversions to a CLASS are its constructors" );
				daw_fail_if( lex_parts[0].type == LexTypes::LeftBracket,
				             "OPERATOR AS takes no parameters: OPERATOR AS Type converts self to "
				             "Type.  Conversions to a CLASS are its constructors" );
				func->set_result_type( parse_type( lex_parts, state ) );
				expect( lex_parts, LexTypes::EndOfLine,
				        "Expected end of line after OPERATOR AS Type" );
				parse_contracts( lex_parts, state, *func );
				func->body = parse_body<LexTypes::EndOperator>( lex_parts, state );
			func->end_line = lex_parts[0].line;
				expect( lex_parts, LexTypes::EndOperator, "Expected ENDOPERATOR" );
				expect_end_of_statement( lex_parts );
				return daw::make_unique<ast::ASTNodeStatementOperator>( std::move( func ),
				                                                        max_precedence );
			}
			func->type_params = parse_type_names( lex_parts, state, func->number_params );
			func->params = parse_parameters( lex_parts, state );
			auto const param_count = func->params.size( );
			bool const is_index = name == "[]" or name == "[]=";
			bool const is_call = name == "()";
			if( is_call ) {
				daw_fail_if( not in_class,
				             "OPERATOR () is declared in a CLASS, so that its objects can be called" );
			} else if( is_index ) {
				daw_fail_if( not in_class,
				             "The index operators [] and []= are declared in a CLASS" );
				daw_fail_if( name == "[]" and param_count < 1,
				             "The [] operator needs at least one index parameter" );
				daw_fail_if( name == "[]=" and param_count < 2,
				             "The []= operator needs index parameters and a value" );
			} else {
				daw_fail_if( in_class, "Only the index operators [] and []=, OPERATOR () and OPERATOR AS "
				                       "are declared in a CLASS; other operators are "
				                       "declared at the top level" );
				daw_fail_if( param_count < 1 or param_count > 2,
				             "Operators are either prefix unary or infix binary.  "
				             "Incorrect number of parameters" );
			}
			auto const op_type =
			  param_count == 1 ? operator_type::Prefix : operator_type::Infix;
			unsigned const precedence = [&] {
				if( accept( lex_parts, LexTypes::OperatorPrecedence ) ) {
					daw_fail_if( is_index or is_call, "Index and call operators do not have a precedence" );
					daw_fail_if( lex_parts[0].type != LexTypes::Integer,
					             "Expected a number after PRECEDENCE" );
					return daw::parser::parse_unsigned_int<unsigned>(
					  daw::string_view( lex_parts.pop_front( ).part ) );
				}
				if( is_index or is_call ) {
					return max_precedence;
				}
				if( auto existing = state.find_op( name, op_type ); existing ) {
					// Another definition of an existing operator keeps its precedence
					return existing->precedence;
				}
				return op_type == operator_type::Prefix ? prefix_precedence
				                                        : default_infix_precedence;
			}( );
			if( accept( lex_parts, LexTypes::As ) ) {
				func->set_result_type( parse_type( lex_parts, state ) );
			}
			parse_where( lex_parts, state, func->where );
			daw_fail_if( func->where and is_index, "OPERATOR [] and OPERATOR []= cannot have a WHERE" );
			expect( lex_parts, LexTypes::EndOfLine,
			        "Expected end of line after OPERATOR declaration" );
			parse_contracts( lex_parts, state, *func );
			func->body = parse_body<LexTypes::EndOperator>( lex_parts, state );
			func->end_line = lex_parts[0].line;
			expect( lex_parts, LexTypes::EndOperator, "Expected ENDOPERATOR" );
			expect_end_of_statement( lex_parts );
			if( not is_builtin and not is_index and not is_call ) {
				state.register_operator_def( name, op_type, precedence );
			}
			return daw::make_unique<ast::ASTNodeStatementOperator>( std::move( func ),
			                                                        precedence );
		}

		/// ENUM name {AS Type}, then a line for each value, name {= number}, and
		/// ENDENUM.  ENUM has been consumed
		[[nodiscard]] ast::ASTNodeStatementEnumPtr parse_statement_enum( lexer_range &lex_parts, parser_state &state ) {
			auto const enum_name = std::string( expect_identifier( lex_parts, "Expected a name after ENUM" ) );
			auto result = daw::make_unique<ast::ASTNodeStatementEnum>( enum_name );
			if( accept( lex_parts, LexTypes::As ) ) {
				result->underlying =
				  std::string( expect_identifier( lex_parts, "Expected an integer type after AS in an ENUM, e.g. as UInt8" ) );
			}
			expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after ENUM" );
			while( not accept( lex_parts, LexTypes::EndEnum ) ) {
				if( accept( lex_parts, LexTypes::EndOfLine ) ) {
					continue;
				}
				auto value = ast::enumerator{ };
				value.line = lex_parts[0].line;
				daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
				             std::format( "Expected endenum, or the name of a value of ENUM {}, which cannot be a keyword",
				                          enum_name ) );
				value.name = std::string( lex_parts.pop_front( ).part );
				if( accept( lex_parts, LexTypes::Equal ) ) {
					value.value = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
				}
				expect( lex_parts, LexTypes::EndOfLine,
				        "Each value of an ENUM is on its own line: name, or name = number" );
				result->values.push_back( std::move( value ) );
			}
			expect_end_of_statement( lex_parts );
			daw_fail_if( result->values.empty( ), std::format( "ENUM {} needs at least one value", enum_name ) );
			return result;
		}

		/// Nothing else in a class can have the name of one of its ALIASes
		void check_class_aliases( ast::ASTNodeStatementClass const &c ) {
			for( auto const &a : c.aliases ) {
				auto const &name = a->identifier->identifier;
				auto fail_if = [&]( bool failed, std::string message ) {
					if( failed ) {
						auto error = impl::compile_error( std::move( message ), impl::source_location{ a->line, 0, a->file } );
						error.located = true;
						throw error;
					}
				};
				fail_if( name == c.name or name == "self" or name == "Type",
				         std::format( "CLASS {}: an ALIAS in it cannot be called {}", c.name, name ) );
				fail_if( std::find( c.type_params.begin( ), c.type_params.end( ), name ) != c.type_params.end( ),
				         std::format( "CLASS {}: {} is already the name of one of its types", c.name, name ) );
				bool const declared =
				  std::any_of( c.aliases.begin( ), c.aliases.end( ),
				               [&]( auto const &other ) { return other != a and other->identifier->identifier == name; } ) or
				  std::any_of( c.variables.begin( ), c.variables.end( ),
				               [&]( auto const &v ) { return v->identifier->identifier_name == name; } ) or
				  std::any_of( c.functions.begin( ), c.functions.end( ), [&]( auto const &f ) { return f->name == name; } ) or
				  std::any_of( c.constants.begin( ), c.constants.end( ), [&]( auto const &k ) { return k->name == name; } );
				fail_if( declared, std::format( "CLASS {}: {} is declared twice", c.name, name ) );
			}
		}

		/// CLASS name ... ENDCLASS.  CLASS has been consumed
		[[nodiscard]] constexpr ast::ASTNodeStatementClassPtr
		parse_statement_class( lexer_range &lex_parts, parser_state &state ) {
			auto const scope_of_locals = locals_scope( state );
			auto name = expect_identifier( lex_parts, "Expected class name" );
			state.enter_class( name );
			auto number_params = std::vector<std::string>( );
			auto type_params = parse_type_names( lex_parts, state, number_params );
			daw_fail_if( type_params.empty( ) and lex_parts[0].type == LexTypes::LeftBracket,
			             "Expected of and a name for a type after ( in a CLASS declaration, e.g. CLASS " +
			               std::string( name ) + "( of T )" );
			auto layout = ast::ClassLayout::Compiler;
			if( is_word( lex_parts[0], "LAYOUT" ) ) {
				lex_parts.remove_prefix( );
				bool const is_union = is_word( lex_parts[0], "UNION" );
				daw_fail_if( not is_union and not is_word( lex_parts[0], "C" ),
				             "Expected c or union after LAYOUT" );
				lex_parts.remove_prefix( );
				layout = is_union ? ast::ClassLayout::Union : ast::ClassLayout::C;
			}
			bool is_sendable = false;
			if( accept( lex_parts, LexTypes::Unsafe ) ) {
				daw_fail_if( not is_word( lex_parts[0], "SENDABLE" ), "Expected SENDABLE after UNSAFE" );
				lex_parts.remove_prefix( );
				is_sendable = true;
			}
			daw_fail_if( is_word( lex_parts[0], "SENDABLE" ),
			             "Write UNSAFE SENDABLE, as the compiler cannot check that several threads can use what "
			             "the class's Handles refer to" );
			auto where = ast::ASTNodeExpressionPtr( );
			parse_where( lex_parts, state, where );
			daw_fail_if( where and type_params.empty( ),
			             "Only a generic CLASS can have a WHERE, as it is about the class's types" );
			expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after CLASS" );
			auto result = daw::make_unique<ast::ASTNodeStatementClass>( name );
			result->type_params = std::move( type_params );
			result->number_params = std::move( number_params );
			result->where = std::move( where );
			result->layout = layout;
			result->is_sendable = is_sendable;
			while( not accept( lex_parts, LexTypes::EndClass ) ) {
				if( accept( lex_parts, LexTypes::EndOfLine ) ) {
					continue;
				}
				daw_fail_if( lex_parts[0].type == LexTypes::EndOfFile,
				             "This CLASS is not ended: the file ends before its endclass" );
				state.statement_line = lex_parts[0].line;
				auto access = ast::Access::Default;
				if( accept( lex_parts, LexTypes::Private ) ) {
					access = ast::Access::Private;
				} else if( accept( lex_parts, LexTypes::Public ) ) {
					access = ast::Access::Public;
				}
				bool const is_cache = accept( lex_parts, LexTypes::Cache );
				// A prelude function that is rarely called
				bool const is_cold = ( ast::is_system( state.file ) or state.allow_reserved ) and is_word( lex_parts[0], "COLD" );
				if( is_cold ) {
					lex_parts.remove_prefix( );
				}
				bool const is_noinline = is_word( lex_parts[0], "NOINLINE" );
				if( is_noinline ) {
					lex_parts.remove_prefix( );
				}
				bool const is_unsafe = accept( lex_parts, LexTypes::Unsafe );
				daw_fail_if( is_noinline and lex_parts[0].type != LexTypes::Function and
				               lex_parts[0].type != LexTypes::Operator,
				             "NOINLINE is only for a FUNCTION or an OPERATOR with a body" );
				daw_fail_if( is_noinline and is_macro_keyword( lex_parts[0] ),
				             "A MACRO cannot be NOINLINE, as it is always expanded" );
				daw_fail_if( lex_parts[0].type == LexTypes::Let,
				             "LET is reserved.  Use VAR to declare a variable" );
				daw_fail_if( is_cache and lex_parts[0].type != LexTypes::Var,
				             "CACHE only applies to member variables: PRIVATE CACHE VAR" );
				if( accept( lex_parts, LexTypes::Var ) ) {
					daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
					daw_fail_if( is_cache and access != ast::Access::Private,
					             "A CACHE VAR must be PRIVATE: PRIVATE CACHE VAR" );
					auto const line = lex_parts[0].line;
					auto var = parse_statement_var( lex_parts, state );
					locate( var, line, state );
					daw_fail_if( var->alignment, "ALIGN on a VAR declaration is only supported for locals" );
					var->access = access;
					var->is_cache = is_cache;
					expect_end_of_statement( lex_parts );
					result->append_variable( std::move( var ) );
				} else if( lex_parts[0].type == LexTypes::Function ) {
					bool const is_macro = is_macro_keyword( lex_parts.pop_front( ) );
					auto func =
					  parse_statement_function( lex_parts, state, access, is_unsafe, is_macro );
					func->is_cold = is_cold;
					func->is_noinline = is_noinline;
					if( func->name.starts_with( '~' ) ) {
						daw_fail_if( daw::string_view( func->name ).substr( 1 ) != name,
						             "A destructor must be named after its class" );
						daw_fail_if( not func->params.empty( ),
						             "A destructor has no parameters" );
					}
					result->append_function( std::move( func ) );
				} else if( accept( lex_parts, LexTypes::Operator ) ) {
					auto op =
					  parse_statement_operator( lex_parts, state, false, is_unsafe, true );
					op->m_func->access = access;
					op->m_func->is_noinline = is_noinline;
					result->append_operator( std::move( op ) );
				} else if( lex_parts[0].type == LexTypes::Const ) {
					daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
					auto const line = lex_parts[0].line;
					lex_parts.remove_prefix( );
					auto constant = parse_statement_const( lex_parts, state );
					locate( constant, line, state );
					constant->access = access;
					result->constants.push_back( std::move( constant ) );
				} else if( lex_parts[0].type == LexTypes::Alias ) {
					daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
					auto const line = lex_parts[0].line;
					lex_parts.remove_prefix( );
					auto alias = parse_statement_alias( lex_parts, state );
					locate( alias, line, state );
					alias->access = access;
					result->aliases.push_back( std::move( alias ) );
				} else if( is_word( lex_parts[0], "INVARIANT" ) and lex_parts[1].type == LexTypes::LeftBracket ) {
					daw_fail_if( access != ast::Access::Default or is_cache or is_unsafe or is_cold,
					             "Invariant does not take access, CACHE, COLD or UNSAFE modifiers" );
					auto const line = lex_parts[0].line;
					lex_parts.remove_prefix( 2 );
					ast::ASTNodeExpressionPtr condition{ };
					std::string cond_text{ };
					ast::ASTNodeExpressionPtr message{ };
					std::vector<ast::ASTNodeExpressionPtr> message_args{ };
					{
						auto const in_brackets = bracket_scope( state );
						skip_newlines( lex_parts );
						auto const before_cond = lex_parts;
						condition = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
						cond_text = tokens_text( before_cond, lex_parts );
						locate( condition, line, state );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							skip_newlines( lex_parts );
							message = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
							locate( message, line, state );
							while( accept( lex_parts, LexTypes::Comma ) ) {
								skip_newlines( lex_parts );
								auto arg = parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
								locate( arg, line, state );
								message_args.push_back( std::move( arg ) );
							}
						}
						expect( lex_parts, LexTypes::RightBracket, "Expected ) after invariant condition" );
					}
					expect_end_of_statement( lex_parts );
					if( not result->invariant_fn ) {
						result->invariant_fn = daw::make_unique<ast::ASTNodeStatementFunctionUser>( "$invariant" );
						result->invariant_fn->access = ast::Access::Private;
						result->invariant_fn->line = line;
						result->invariant_fn->file = state.file;
					}
					result->invariant_fn->contracts.push_back(
					  { std::move( condition ), true, std::move( message ), std::move( message_args ),
					    std::move( cond_text ) } );
				} else {
					impl::do_error(
					  "Only VAR, CONST, ALIAS, FUNCTION, OPERATOR and INVARIANT are allowed in a CLASS" );
				}
			}
			expect_end_of_statement( lex_parts );
			check_class_aliases( *result );
			state.exit_class( name );
			return result;
		}

		/// DECLARE FUNCTION ...  DECLARE has been consumed
		[[nodiscard]] constexpr ast::ASTNodeStatementDeclarePtr
		parse_statement_declare( lexer_range &lex_parts, parser_state &state ) {
			daw_fail_if( is_macro_keyword( lex_parts[0] ), "A MACRO needs a body" );
			expect( lex_parts, LexTypes::Function, "Expected FUNCTION after DECLARE" );
			auto name = expect_identifier( lex_parts, "Expected function name" );
			auto result = [&] {
				if( accept( lex_parts, LexTypes::Lib ) ) {
					auto decl = daw::make_unique<ast::ASTNodeStatementDeclare>(
					  name, ast::DeclareSource::Lib,
					  expect_string( lex_parts, "Expected library name after LIB" ) );
					if( accept( lex_parts, LexTypes::Alias ) ) {
						decl->c_name =
						  expect_string( lex_parts, "Expected C function name after ALIAS" );
					}
					return decl;
				}
				expect( lex_parts, LexTypes::Intrinsic,
				        "Expected LIB or INTRINSIC in DECLARE" );
				auto intrinsic = expect_string( lex_parts, "Expected intrinsic name after INTRINSIC" );
				// A program can declare LLVM's intrinsics; the compiler's own are the
				// prelude's
				daw_fail_if( not ast::is_system( state.file ) and not state.allow_reserved and
				               not std::string_view( intrinsic ).starts_with( "llvm." ),
				             std::format( "INTRINSIC \"{}\" is not an LLVM intrinsic, whose names start with "
				                          "llvm.; the compiler's own intrinsics are for the prelude",
				                          intrinsic ) );
				return daw::make_unique<ast::ASTNodeStatementDeclare>( name, ast::DeclareSource::Intrinsic,
				                                                       std::move( intrinsic ) );
			}( );
			expect( lex_parts, LexTypes::LeftBracket, "Expected ( before parameters" );
			{
				auto const in_brackets = bracket_scope( state );
				skip_newlines( lex_parts );
				if( not accept( lex_parts, LexTypes::RightBracket ) ) {
					while( true ) {
						skip_newlines( lex_parts );
						auto const param_line = lex_parts[0].line;
						auto param = daw::make_unique<ast::ASTNodeDeclareParam>(
						  expect_identifier( lex_parts, "Expected parameter name" ) );
						locate( param, param_line, state );
						skip_newlines( lex_parts );
						// An INTRINSIC's untyped parameter is generic, as in a FUNCTION.  A
						// LIB function's parameters need types
						if( accept( lex_parts, LexTypes::As ) ) {
							skip_newlines( lex_parts );
							if( lex_parts.size( ) > 1 and is_word( lex_parts[0], "CFUNCTION" ) and
							    lex_parts[1].type == LexTypes::LeftBracket ) {
								// A C function pointer: its parameters and result
								auto const line = lex_parts[0].line;
								lex_parts.remove_prefix( );
								auto signature = daw::make_unique<ast::ASTNodeStatementFunctionUser>( "cfunction" );
								locate( signature, line, state );
								signature->params = parse_parameters( lex_parts, state );
								skip_newlines( lex_parts );
								if( accept( lex_parts, LexTypes::As ) ) {
									skip_newlines( lex_parts );
									signature->result_type = parse_type( lex_parts, state );
								}
								signature->body = daw::make_unique<ast::ASTNodeBlock>( );
								param->callback = std::move( signature );
							} else {
								param->type = parse_type( lex_parts, state );
							}
							skip_newlines( lex_parts );
						} else {
							daw_fail_if( result->source != ast::DeclareSource::Intrinsic,
							             "A parameter of a DECLAREd LIB function needs a type" );
						}
						while( true ) {
							if( accept( lex_parts, LexTypes::Mutable ) ) {
								param->is_mutable = true;
							} else if( result->source == ast::DeclareSource::Intrinsic and param->type and
							           param->type->identifier == "Type" and accept( lex_parts, LexTypes::Const ) ) {
								param->is_type = true;
								state.type_names.insert( param->name );
							} else if( is_word( lex_parts[0], "BYVALUE" ) ) {
								lex_parts.remove_prefix( );
								param->by_value = true;
							} else if( is_word( lex_parts[0], "LENGTH" ) ) {
								lex_parts.remove_prefix( );
								skip_newlines( lex_parts );
								param->length_param = expect_identifier(
								  lex_parts, "Expected parameter name after LENGTH" );
							} else if( is_word( lex_parts[0], "CAPACITY" ) ) {
								lex_parts.remove_prefix( );
								skip_newlines( lex_parts );
								param->capacity_param = expect_identifier(
								  lex_parts, "Expected parameter name after CAPACITY" );
							} else {
								break;
							}
							skip_newlines( lex_parts );
						}
						if( accept( lex_parts, LexTypes::Equal ) ) {
							skip_newlines( lex_parts );
							param->default_value =
							  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts, state );
							skip_newlines( lex_parts );
						}
						result->params.push_back( std::move( param ) );
						if( accept( lex_parts, LexTypes::Comma ) ) {
							continue;
						}
						expect( lex_parts, LexTypes::RightBracket,
						        "Expected , or ) after parameter" );
						break;
					}
				}
			}
			if( accept( lex_parts, LexTypes::As ) ) {
				result->result_type = parse_type( lex_parts, state );
				if( is_word( lex_parts[0], "LENGTH" ) ) {
					daw_fail_if( result->source != ast::DeclareSource::Lib,
					             "LENGTH only applies to LIB functions" );
					lex_parts.remove_prefix( );
					result->result_length =
					  expect_identifier( lex_parts, "Expected parameter name after LENGTH" );
				}
				if( is_word( lex_parts[0], "FREE" ) ) {
					daw_fail_if( result->source != ast::DeclareSource::Lib,
					             "FREE only applies to LIB functions" );
					lex_parts.remove_prefix( );
					result->free_function =
					  expect_identifier( lex_parts, "Expected function name after FREE" );
					result->free_function = state.in_namespace( result->free_function );
				}
			}
			expect_end_of_statement( lex_parts );
			return result;
		}

		/// The declarations at the top level of a program, or of the prelude.
		[[nodiscard]] std::size_t after_function( lexer_range lex_parts, std::size_t n );

		/// The names of the ALIASes of the class whose body n is in, and not of
		/// those in its functions
		[[nodiscard]] std::vector<std::string> names_of_class_aliases( lexer_range lex_parts, std::size_t n ) {
			auto result = std::vector<std::string>( );
			bool at_start = false;
			while( n + 1 < lex_parts.size( ) and lex_parts[n].type != LexTypes::EndClass ) {
				auto const type = lex_parts[n].type;
				if( type == LexTypes::EndOfLine ) {
					at_start = true;
				} else if( at_start and type == LexTypes::Function ) {
					n = after_function( lex_parts, n + 1 );
					at_start = false;
					continue;
				} else if( at_start and type == LexTypes::Operator ) {
					while( n < lex_parts.size( ) and lex_parts[n].type != LexTypes::EndOperator ) {
						++n;
					}
					at_start = false;
				} else if( at_start and type != LexTypes::Private and type != LexTypes::Public and type != LexTypes::Unsafe and
				           type != LexTypes::Cache and not is_word( lex_parts[n], "COLD" ) and
				           not is_word( lex_parts[n], "NOINLINE" ) ) {
					if( type == LexTypes::Alias and lex_parts[n + 1].type == LexTypes::Identifier ) {
						result.push_back( lex_parts[n + 1].part );
					}
					at_start = false;
				}
				++n;
			}
			return result;
		}

		/// Operators in the prelude are registered with their definitions
		/// Finds every namespace before parsing, so that a name can be used
		/// before its namespace, and so that a dotted name that starts with one
		/// is known to be a single name
		void collect_namespaces( lexer_range lex_parts, parser_state &state ) {
			auto stack = std::vector<std::string>( );
			// The class being read, and whether in one of its functions, for its
			// CONSTs
			auto in_class = std::string( );
			bool in_function = false;
			for( std::size_t n = 0; n < lex_parts.size( ); ++n ) {
				auto const type = lex_parts[n].type;
				if( type == LexTypes::Class and n + 1 < lex_parts.size( ) and
				    lex_parts[n + 1].type == LexTypes::Identifier ) {
					in_class = ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
					           std::string( lex_parts[n + 1].part );
					for( auto const &alias : names_of_class_aliases( lex_parts, n + 2 ) ) {
						state.class_aliases.insert( in_class + "." + alias );
					}
					continue;
				}
				if( type == LexTypes::EndClass ) {
					in_class.clear( );
					continue;
				}
				if( type == LexTypes::Enum and n + 1 < lex_parts.size( ) and
				    lex_parts[n + 1].type == LexTypes::Identifier ) {
					// The values of an ENUM are CONSTs too, each at the start of a line
					auto const in_enum = ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
					                     std::string( lex_parts[n + 1].part ) + ".";
					for( ++n; n + 1 < lex_parts.size( ) and lex_parts[n].type != LexTypes::EndEnum; ++n ) {
						if( lex_parts[n].type == LexTypes::EndOfLine and
						    lex_parts[n + 1].type == LexTypes::Identifier ) {
							state.class_constants.insert( in_enum + std::string( lex_parts[n + 1].part ) );
						}
					}
					continue;
				}
				if( not in_class.empty( ) ) {
					if( type == LexTypes::Function or type == LexTypes::Operator ) {
						in_function = true;
					} else if( type == LexTypes::EndFunction or type == LexTypes::EndOperator ) {
						in_function = false;
					} else if( type == LexTypes::Const and not in_function and n + 1 < lex_parts.size( ) and
					           lex_parts[n + 1].type == LexTypes::Identifier ) {
						state.class_constants.insert( in_class + "." + std::string( lex_parts[n + 1].part ) );
					}
					continue;
				}
				if( lex_parts[n].type == LexTypes::EndNamespace and not stack.empty( ) ) {
					stack.pop_back( );
					continue;
				}
				if( lex_parts[n].type != LexTypes::Namespace or n + 1 >= lex_parts.size( ) or
				    lex_parts[n + 1].type != LexTypes::Identifier ) {
					continue;
				}
				auto full = stack.empty( ) ? std::string( ) : stack.back( ) + ".";
				++n;
				full += std::string( lex_parts[n].part );
				state.namespaces.insert( full );
				while( n + 2 < lex_parts.size( ) and lex_parts[n + 1].type == LexTypes::Dot and
				       lex_parts[n + 2].type == LexTypes::Identifier ) {
					n += 2;
					full += "." + std::string( lex_parts[n].part );
					state.namespaces.insert( full );
				}
				stack.push_back( full );
			}
		}

		/// The place after a FUNCTION's body, which starts at n, after the word
		/// FUNCTION.  A lambda in it has an ENDFUNCTION of its own when its
		/// parameters and result type are all of its line
		[[nodiscard]] std::size_t after_function( lexer_range lex_parts, std::size_t n ) {
			auto after_brackets = [&]( std::size_t at ) {
				auto depth = 0;
				for( ; at < lex_parts.size( ); ++at ) {
					auto const type = lex_parts[at].type;
					depth += type == LexTypes::LeftBracket ? 1 : type == LexTypes::RightBracket ? -1 : 0;
					if( depth == 0 ) {
						return at + 1;
					}
				}
				return at;
			};
			auto depth = 1;
			while( n < lex_parts.size( ) and depth > 0 ) {
				auto const type = lex_parts[n].type;
				++n;
				if( type == LexTypes::EndFunction ) {
					--depth;
				} else if( type == LexTypes::Function and n < lex_parts.size( ) and
				           lex_parts[n].type == LexTypes::LeftBracket ) {
					auto at = after_brackets( n );
					if( at < lex_parts.size( ) and lex_parts[at].type == LexTypes::As ) {
						// AS Type
						++at;
						while( at + 1 < lex_parts.size( ) and lex_parts[at].type == LexTypes::Identifier and
						       lex_parts[at + 1].type == LexTypes::Dot ) {
							at += 2;
						}
						++at;
						if( at + 1 < lex_parts.size( ) and lex_parts[at].type == LexTypes::LeftBracket ) {
							auto of_at = at + 1;
							while( of_at < lex_parts.size( ) and lex_parts[of_at].type == LexTypes::EndOfLine ) {
								++of_at;
							}
							if( of_at < lex_parts.size( ) and is_word( lex_parts[of_at], "OF" ) ) {
								at = after_brackets( at );
							}
						}
						while( at < lex_parts.size( ) and lex_parts[at].type == LexTypes::LeftSquareBracket ) {
							while( at < lex_parts.size( ) and lex_parts[at].type != LexTypes::RightSquareBracket ) {
								++at;
							}
							++at;
						}
					}
					if( at < lex_parts.size( ) and lex_parts[at].type == LexTypes::EndOfLine ) {
						++depth;
					}
				}
			}
			return n;
		}

		/// What a file declares at its top level
		struct file_names {
			std::set<std::string> declared{ };
			std::set<std::string> private_names{ };
		};

		/// Finds the names a file declares before it is parsed, so that they can
		/// be used first and in the other files compiled with it.  Mistakes are
		/// left for the parser to find
		void collect_names( lexer_range lex_parts, file_names &result ) {
			auto stack = std::vector<std::string>( );
			auto const size = lex_parts.size( );
			auto skip_to = [&]( std::size_t n, LexTypes end ) {
				while( n < size and lex_parts[n].type != end ) {
					++n;
				}
				return n;
			};
			auto at_start = true;
			for( std::size_t n = 0; n < size; ++n ) {
				auto type = lex_parts[n].type;
				if( type == LexTypes::StartOfFile or type == LexTypes::EndOfLine ) {
					at_start = true;
					continue;
				}
				if( not std::exchange( at_start, false ) ) {
					continue;
				}
				bool is_private = false;
				while( n + 1 < size and ( type == LexTypes::Private or type == LexTypes::Public or type == LexTypes::Unsafe or
				                          is_word( lex_parts[n], "NOINLINE" ) ) ) {
					is_private = is_private or type == LexTypes::Private;
					type = lex_parts[++n].type;
				}
				if( type == LexTypes::EndNamespace ) {
					if( not stack.empty( ) ) {
						stack.pop_back( );
					}
					continue;
				}
				if( type == LexTypes::Namespace ) {
					auto full = stack.empty( ) ? std::string( ) : stack.back( ) + ".";
					for( ++n; n < size and lex_parts[n].type != LexTypes::EndOfLine; ++n ) {
						full += lex_parts[n].type == LexTypes::Dot ? std::string( "." ) : lex_parts[n].part;
					}
					stack.push_back( std::move( full ) );
					at_start = true;
					continue;
				}
				if( type == LexTypes::Operator ) {
					n = skip_to( n, LexTypes::EndOperator );
					continue;
				}
				bool const is_declare = type == LexTypes::Declare;
				if( is_declare and n + 1 < size ) {
					++n;
				}
				if( not is_declare and type != LexTypes::Function and type != LexTypes::Class and type != LexTypes::Const and
				    type != LexTypes::Alias and type != LexTypes::Enum ) {
					continue;
				}
				if( n + 1 >= size or lex_parts[n + 1].type != LexTypes::Identifier ) {
					continue;
				}
				auto name = ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) + lex_parts[n + 1].part;
				if( is_private != result.private_names.contains( name ) and result.declared.contains( name ) ) {
					impl::error_location.line = lex_parts[n].line;
					impl::do_error( name + " is declared both with and without PRIVATE" );
				}
				if( is_private ) {
					result.private_names.insert( name );
				}
				result.declared.insert( std::move( name ) );
				if( type == LexTypes::Function ) {
					n = after_function( lex_parts, n + 1 ) - 1;
				} else if( type == LexTypes::Class ) {
					n = skip_to( n, LexTypes::EndClass );
				} else if( type == LexTypes::Enum ) {
					n = skip_to( n, LexTypes::EndEnum );
				}
			}
		}

		/// The names of a class's members, which hide those in its namespace.
		/// CLASS has been consumed
		void add_class_locals( lexer_range lex_parts, parser_state &state ) {
			auto const own = lex_parts[0].part;
			for( std::size_t n = 1; n + 1 < lex_parts.size( ) and lex_parts[n].type != LexTypes::EndClass; ++n ) {
				auto const type = lex_parts[n].type;
				if( ( type == LexTypes::Var or type == LexTypes::Function or type == LexTypes::Const ) and
				    lex_parts[n + 1].type == LexTypes::Identifier and lex_parts[n + 1].part != own ) {
					state.add_local( lex_parts[n + 1].part );
				}
			}
			for( auto const &alias : names_of_class_aliases( lex_parts, 1 ) ) {
				state.add_local( alias );
				state.type_names.insert( alias );
			}
		}

		/// A name declared in a namespace has its name as a prefix.  A class's
		/// constructors are named after it, so they are too
		void add_prefix( ast::ASTNode &node, parser_state const &state ) {
			auto const prefix = state.prefix( );
			if( prefix.empty( ) ) {
				return;
			}
			if( auto *c = dynamic_cast<ast::ASTNodeStatementClass *>( &node ); c ) {
				for( auto &f : c->functions ) {
					if( f->name == c->name ) {
						f->name = prefix + f->name;
					}
				}
				c->name = prefix + c->name;
			} else if( auto *f = dynamic_cast<ast::ASTNodeStatementFunction *>( &node ); f ) {
				f->name = prefix + f->name;
			} else if( auto *d = dynamic_cast<ast::ASTNodeStatementDeclare *>( &node ); d ) {
				// The C function keeps its own name
				if( d->source == ast::DeclareSource::Lib and d->c_name.empty( ) ) {
					d->c_name = d->name;
				}
				d->name = prefix + d->name;
			} else if( auto *k = dynamic_cast<ast::ASTNodeStatementConst *>( &node ); k ) {
				k->name = prefix + k->name;
				if( not k->owner.empty( ) ) {
					k->owner = prefix + k->owner;
				}
			} else if( auto *a = dynamic_cast<ast::ASTNodeStatementAlias *>( &node ); a ) {
				a->identifier->identifier = prefix + a->identifier->identifier;
			} else if( auto *e = dynamic_cast<ast::ASTNodeStatementEnum *>( &node ); e ) {
				e->name = prefix + e->name;
			}
		}

		/// ALIAS name = a namespace, which is not a statement: name then stands
		/// for the namespace in the rest of the source.  Gives whether it was one
		bool parse_namespace_alias( lexer_range &lex_parts, parser_state &state ) {
			if( lex_parts[0].type != LexTypes::Identifier or lex_parts[1].type != LexTypes::Equal or
			    lex_parts[2].type != LexTypes::Identifier ) {
				return false;
			}
			auto target = std::string( lex_parts[2].part );
			if( auto it = state.namespace_aliases.find( target ); it != state.namespace_aliases.end( ) ) {
				target = it->second;
			}
			std::size_t n = 2;
			while( state.namespaces.contains( target ) and lex_parts[n + 1].type == LexTypes::Dot and
			       lex_parts[n + 2].type == LexTypes::Identifier and
			       state.namespaces.contains( target + "." + std::string( lex_parts[n + 2].part ) ) ) {
				n += 2;
				target += "." + std::string( lex_parts[n].part );
			}
			if( not state.namespaces.contains( target ) or
			    ( lex_parts[n + 1].type != LexTypes::EndOfLine and lex_parts[n + 1].type != LexTypes::EndOfFile ) ) {
				return false;
			}
			auto name = std::string( lex_parts[0].part );
			daw_fail_if( state.namespaces.contains( name ), name + " is already a namespace" );
			state.namespace_aliases[name] = target;
			for( std::size_t i = 0; i <= n; ++i ) {
				lex_parts.remove_prefix( );
			}
			return true;
		}

		constexpr void parse_top_level( lexer_range &lex_parts, parser_state &state,
		                                ast::ASTNodeBlock &result,
		                                bool is_prelude, bool in_namespace = false ) {
			auto add_operator = [&]( bool is_unsafe, bool is_noinline = false ) {
				daw_fail_if( in_namespace,
				             "An OPERATOR must be global or in a CLASS, not in a namespace" );
				auto op =
				  parse_statement_operator( lex_parts, state, is_prelude, is_unsafe, false );
				op->m_func->is_noinline = is_noinline;
				if( is_prelude ) {
					// Prelude operators are registered here, user operators by
					// parse_statement_operator.  Both are kept, so that their
					// definitions can be checked and compiled
					state.register_operator_def( *op );
				}
				result.append( std::move( op ) );
			};
			auto line = std::uint32_t{ 0 };
			auto add = [&]( auto node ) {
				if( node->line == 0 ) {
					locate( node, line, state );
				}
				add_prefix( *node, state );
				result.append( std::move( node ) );
			};
			auto check_place = [&] {
				daw_fail_if( not state.library.empty( ) and not in_namespace,
				             std::format( "Everything in library {0} is in NAMESPACE {0}, except OPERATORs and an "
				                          "ALIAS of a namespace",
				                          state.library ) );
			};
			while( lex_parts[0].type != LexTypes::EndOfFile ) {
				line = lex_parts[0].line;
				state.statement_line = line;
				state.locals.clear( );
				state.type_names.clear( );
				if( lex_parts[0].type == LexTypes::Private or lex_parts[0].type == LexTypes::Public ) {
					// What it applies to was found by collect_names
					lex_parts.remove_prefix( );
					auto const next = lex_parts[0].type;
					daw_fail_if( next != LexTypes::Class and next != LexTypes::Const and next != LexTypes::Declare and
					               next != LexTypes::Function and next != LexTypes::Unsafe and next != LexTypes::Alias and
					               next != LexTypes::Enum and not is_word( lex_parts[0], "NOINLINE" ),
					             "PRIVATE and PUBLIC only apply to a CLASS, ENUM, FUNCTION, CONST, ALIAS or DECLARE here" );
				}
				if( is_word( lex_parts[0], "IMPORT" ) ) {
					daw_fail_if( in_namespace or state.imports_ended,
					             "An IMPORT has to be before everything else in its file" );
					lex_parts.remove_prefix( );
					(void)expect_identifier( lex_parts, "Expected a library's name after import, which cannot be a keyword" );
					while( accept( lex_parts, LexTypes::Dot ) ) {
						(void)expect_identifier( lex_parts, "Expected a library's name after ., which cannot be a keyword" );
					}
					expect_end_of_statement( lex_parts );
					continue;
				}
				if( lex_parts[0].type != LexTypes::StartOfFile and lex_parts[0].type != LexTypes::EndOfLine ) {
					state.imports_ended = true;
				}
				if( is_word( lex_parts[0], "NOINLINE" ) ) {
					lex_parts.remove_prefix( );
					bool const is_unsafe = accept( lex_parts, LexTypes::Unsafe );
					if( accept( lex_parts, LexTypes::Operator ) ) {
						add_operator( is_unsafe, true );
						continue;
					}
					check_place( );
					daw_fail_if( lex_parts[0].type != LexTypes::Function,
					             "NOINLINE is only for a FUNCTION or an OPERATOR with a body" );
					daw_fail_if( is_macro_keyword( lex_parts.pop_front( ) ),
					             "A MACRO cannot be NOINLINE, as it is always expanded" );
					auto f = parse_statement_function( lex_parts, state, ast::Access::Default, is_unsafe );
					f->is_noinline = true;
					add( std::move( f ) );
					continue;
				}
				auto const keyword = lex_parts.pop_front( );
				switch( keyword.type ) {
				case LexTypes::StartOfFile:
				case LexTypes::EndOfLine:
					break;
				case LexTypes::Namespace: {
					auto name = std::string( expect_identifier( lex_parts, "Expected a namespace name" ) );
					while( accept( lex_parts, LexTypes::Dot ) ) {
						name += "." + std::string( expect_identifier( lex_parts, "Expected a namespace name" ) );
					}
					if( not in_namespace and not is_prelude ) {
						auto const root = name.substr( 0, name.find( '.' ) );
						daw_fail_if( root == "std" and not state.allow_reserved,
						             "NAMESPACE std is the standard library's, so nothing else can add names to it" );
						daw_fail_if( not state.library.empty( ) and root != state.library,
						             std::format( "Library {0} can only have names in NAMESPACE {0}, not {1}", state.library, root ) );
						daw_fail_if( root != state.library and state.libraries.contains( root ),
						             std::format( "NAMESPACE {0} is library {0}'s", root ) );
					}
					expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after NAMESPACE" );
					state.namespace_stack.push_back( state.prefix( ) + name );
					parse_top_level( lex_parts, state, result, is_prelude, true );
					state.namespace_stack.pop_back( );
					break;
				}
				case LexTypes::EndNamespace:
					daw_fail_if( not in_namespace, "ENDNAMESPACE without a NAMESPACE" );
					expect_end_of_statement( lex_parts );
					return;
				case LexTypes::Alias:
					if( not parse_namespace_alias( lex_parts, state ) ) {
						check_place( );
						add( parse_statement_alias( lex_parts, state ) );
					}
					break;
				case LexTypes::Class: {
					check_place( );
					add_class_locals( lex_parts, state );
					auto c = parse_statement_class( lex_parts, state );
					auto constants = std::move( c->constants );
					auto const class_name = c->name;
					add( std::move( c ) );
					// A class's CONSTs are at the top level, named Class.name
					for( auto &k : constants ) {
						k->owner = class_name;
						k->name = class_name + "." + k->name;
						add( std::move( k ) );
					}
					break;
				}
				case LexTypes::Enum: {
					check_place( );
					auto e = parse_statement_enum( lex_parts, state );
					auto names = std::vector<std::pair<std::string, std::uint32_t>>( );
					for( auto const &v : e->values ) {
						names.emplace_back( v.name, v.line );
					}
					auto const enum_name = e->name;
					add( std::move( e ) );
					// Its values are CONSTs at the top level, named Enum.name
					for( std::size_t n = 0; n < names.size( ); ++n ) {
						auto value =
						  daw::make_unique<ast::ASTNodeExpressionValueEnum>( state.prefix( ) + enum_name, n );
						locate( value, names[n].second, state );
						auto k = daw::make_unique<ast::ASTNodeStatementConst>( enum_name + "." + names[n].first,
						                                                       std::move( value ) );
						locate( k, names[n].second, state );
						add( std::move( k ) );
					}
					break;
				}
				case LexTypes::Const:
					check_place( );
					add( parse_statement_const( lex_parts, state ) );
					break;
				case LexTypes::Declare:
					check_place( );
					add( parse_statement_declare( lex_parts, state ) );
					break;
				case LexTypes::Function:
					check_place( );
					add( parse_statement_function( lex_parts, state, ast::Access::Default, false,
					                               is_macro_keyword( keyword ) ) );
					break;
				case LexTypes::Operator:
					add_operator( false );
					break;
				case LexTypes::Unsafe:
					if( lex_parts[0].type == LexTypes::Function ) {
						bool const is_macro = is_macro_keyword( lex_parts.pop_front( ) );
						check_place( );
						add( parse_statement_function( lex_parts, state, ast::Access::Default, true, is_macro ) );
					} else {
						expect( lex_parts, LexTypes::Operator,
						        "UNSAFE must be followed by FUNCTION or OPERATOR" );
						add_operator( true );
					}
					break;
				case LexTypes::Var:
					impl::do_error(
					  "There are no global variables; VAR is not allowed at the top "
					  "level.  Use CONST for constants" );
				case LexTypes::Let:
					impl::do_error( "LET is reserved.  Use VAR to declare a variable" );
				case LexTypes::Cache:
					impl::do_error( "CACHE only applies to class members" );
				case LexTypes::Unknown:
				case LexTypes::As:
				case LexTypes::Block:
				case LexTypes::Break:
				case LexTypes::Case:
				case LexTypes::Catch:
				case LexTypes::Comma:
				case LexTypes::Continue:
				case LexTypes::Default:
				case LexTypes::Dot:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
				case LexTypes::EndEnum:
				case LexTypes::EndFunction:
				case LexTypes::EndIf:
				case LexTypes::EndLoop:
				case LexTypes::EndOfFile:
				case LexTypes::EndOperator:
				case LexTypes::EndScope:
				case LexTypes::EndSwitch:
				case LexTypes::EndTry:
								case LexTypes::Equal:
				case LexTypes::False:
				case LexTypes::Finally:
				case LexTypes::For:
				case LexTypes::ForEach:
				case LexTypes::Identifier:
				case LexTypes::If:
				case LexTypes::In:
				case LexTypes::Inf:
				case LexTypes::Integer:
				case LexTypes::Intrinsic:
				case LexTypes::Is:
				case LexTypes::LeftBracket:
				case LexTypes::LeftCurlyBracket:
				case LexTypes::LeftSquareBracket:
				case LexTypes::Lib:
				case LexTypes::Loop:
				case LexTypes::Mutable:
				case LexTypes::NaN:
				case LexTypes::Next:
				case LexTypes::Number:
				case LexTypes::OperatorPrecedence:
				case LexTypes::Private:
				case LexTypes::Public:
				case LexTypes::Repeat:
				case LexTypes::Return:
				case LexTypes::RightBracket:
				case LexTypes::RightCurlyBracket:
				case LexTypes::RightSquareBracket:
				case LexTypes::Step:
				case LexTypes::String:
				case LexTypes::Switch:
				case LexTypes::Then:
				case LexTypes::Throw:
				case LexTypes::To:
				case LexTypes::True:
				case LexTypes::Try:
				case LexTypes::Until:
				case LexTypes::WEnd:
				case LexTypes::While:
				default:
					impl::do_error( "Only CLASS, ENUM, FUNCTION, OPERATOR, ALIAS, CONST, DECLARE and "
					                "NAMESPACE are allowed at the top level" );
				}
			}
			daw_fail_if( in_namespace, "Expected ENDNAMESPACE" );
		}

		/// An error while parsing is at the token parsing stopped at
		template<typename F>
		constexpr void at_token( lexer_range const &lex_parts, ast::SourceFile file, F &&parse_them ) {
			try {
				parse_them( );
				// Later passes set their own locations
				impl::error_location = { };
			} catch( impl::compile_error &e ) {
				if( not e.located ) {
					if( not lex_parts.empty( ) ) {
						e.where = impl::source_location{ lex_parts[0].line, lex_parts[0].column, file };
					}
					e.where.file = file;
					e.located = true;
				}
				throw;
			}
		}

		/// What parsing a file needs of the prelude and the libraries it imports
		struct unit_names {
			std::set<std::string> namespaces{ };
			std::set<std::string> class_constants{ };
			std::set<std::string> class_aliases{ };
			file_names names{ };
			std::vector<operator_reg_item> operators{ };
		};

		void add_operators( parser_state &state, std::vector<operator_reg_item> const &operators ) {
			for( auto const &op : operators ) {
				state.register_operator_def( op.name, op.type, op.precedence );
			}
		}

		/// Parses the files of a unit.  parsed has the units before it, which
		/// include all that it imports
		void parse_unit( sources &all, std::size_t unit, std::map<std::size_t, unit_names> &parsed,
		                 parser_state &state, ast::ASTNodeBlock &result ) {
			auto const &files = all.units[unit].files;
			// The libraries that come with the compiler are as the prelude is, and only
			// differ in having to be imported
			bool const is_prelude = all.units[unit].is_system;
			auto &own = parsed[unit];
			auto tokens_of = [&]( ast::SourceFile f ) {
				auto &tokens = all.files[static_cast<std::size_t>( f )].tokens;
				return lexer_range( tokens.data( ), tokens.size( ) );
			};
			state.library = is_prelude ? std::string( ) : all.units[unit].name;
			state.namespaces.clear( );
			state.class_constants.clear( );
			state.class_aliases.clear( );
			for( auto const f : files ) {
				auto tokens = tokens_of( f );
				collect_namespaces( tokens, state );
				at_token( lexer_range( ), f, [&] { collect_names( tokens, own.names ); } );
			}
			own.namespaces = state.namespaces;
			own.class_constants = state.class_constants;
			own.class_aliases = state.class_aliases;
			state.own_namespaces = own.namespaces;
			state.declared = is_prelude ? std::set<std::string>( ) : own.names.declared;
			if( is_prelude ) {
				state.own_namespaces.clear( );
			}
			for( auto const f : files ) {
				// Each file sees what it imports
				state.namespaces = own.namespaces;
				state.class_constants = own.class_constants;
				state.class_aliases = own.class_aliases;
				state.namespace_aliases.clear( );
				state.private_names.clear( );
				state.libraries.clear( );
				state.imports_ended = false;
				for( auto const n : all.libraries ) {
					state.libraries[all.units[n].name] = false;
				}
				auto see = [&]( std::size_t n ) {
					auto const &other = parsed.at( n );
					state.namespaces.insert( other.namespaces.begin( ), other.namespaces.end( ) );
					state.class_constants.insert( other.class_constants.begin( ), other.class_constants.end( ) );
					state.class_aliases.insert( other.class_aliases.begin( ), other.class_aliases.end( ) );
					for( auto const &name : other.names.private_names ) {
						state.private_names[name] = all.units[n].name;
					}
					add_operators( state, other.operators );
				};
				if( unit != sources::prelude_unit ) {
					see( sources::prelude_unit );
				}
				for( auto const &import : all.file( f ).imports ) {
					state.libraries[import.name] = true;
					see( import.unit );
				}
				if( not state.library.empty( ) ) {
					state.libraries[state.library] = true;
				}
				state.file = f;
				auto lex_parts = tokens_of( f );
				at_token( lex_parts, f, [&] { parse_top_level( lex_parts, state, result, is_prelude ); } );
			}
			for( auto const &op : state.operators ) {
				own.operators.push_back( op.reg_item );
			}
		}

		/// The operators provided by the compiler.  The rest are defined in the
		/// prelude
		constexpr void register_builtin_operators( parser_state &state ) {
			state.register_operator_def( "!", operator_type::Prefix, 2 );
			state.register_operator_def( "*", operator_type::Infix, 3 );
			state.register_operator_def( "/", operator_type::Infix, 3 );
			state.register_operator_def( "%", operator_type::Infix, 3 );
			state.register_operator_def( "+", operator_type::Infix, 4 );
			state.register_operator_def( "-", operator_type::Infix, 4 );
			state.register_operator_def( "<<", operator_type::Infix, 5 );
			state.register_operator_def( ">>", operator_type::Infix, 5 );
			state.register_operator_def( "&", operator_type::Infix, 6 );
			state.register_operator_def( "^", operator_type::Infix, 7 );
			state.register_operator_def( "|", operator_type::Infix, 8 );
			state.register_operator_def( "=", operator_type::Infix, 10 );
			state.register_operator_def( "<>", operator_type::Infix, 10 );
			state.register_operator_def( "<", operator_type::Infix, 10 );
			state.register_operator_def( "<=", operator_type::Infix, 10 );
			state.register_operator_def( ">", operator_type::Infix, 10 );
			state.register_operator_def( ">=", operator_type::Infix, 10 );
			state.register_operator_def( "NOT", operator_type::Prefix, 11 );
			state.register_operator_def( "AND", operator_type::Infix, 12 );
			state.register_operator_def( "AND_NSS", operator_type::Infix, 12 );
			state.register_operator_def( "XOR", operator_type::Infix, 13 );
			state.register_operator_def( "OR", operator_type::Infix, 14 );
			state.register_operator_def( "OR_NSS", operator_type::Infix, 14 );
		}
	} // namespace

	DAW_IMPL_CX
	ast::ASTNodeBlockPtr parse( sources &all, bool allow_reserved ) {
		if( not allow_reserved ) {
			// Names starting with __ are the prelude's, such as its utf8proc
			// intrinsics
			for( std::size_t n = 0; n < all.files.size( ); ++n ) {
				auto const file = static_cast<ast::SourceFile>( n );
				if( ast::is_system( file ) ) {
					continue;
				}
				for( auto const &part : all.file( file ).tokens ) {
					impl::error_location = impl::source_location{ part.line, part.column, file };
					daw_fail_if( part.type == LexTypes::Identifier and part.part.starts_with( "__" ),
					             "Names starting with __ are reserved for the prelude: " + part.part );
				}
			}
			impl::error_location = { };
		}
		auto result = daw::make_unique<ast::ASTNodeBlock>( );
		auto parsed = std::map<std::size_t, unit_names>( );
		auto generated = daw::vector<ast::ASTNodePtr>( );
		auto asm_count = std::size_t{ 0 };
		auto parse_one = [&]( std::size_t unit ) {
			// Its own state, so that it only sees what it imports
			auto state = parser::parser_state( );
			state.allow_reserved = allow_reserved;
			state.asm_count = asm_count;
			register_builtin_operators( state );
			parse_unit( all, unit, parsed, state, *result );
			all.warnings.insert( all.warnings.end( ), state.warnings.begin( ), state.warnings.end( ) );
			asm_count = state.asm_count;
			for( auto &node : state.generated ) {
				generated.push_back( std::move( node ) );
			}
		};
		parse_one( sources::prelude_unit );
		for( auto const library : all.libraries ) {
			parse_one( library );
		}
		parse_one( sources::program_unit );
		for( auto &node : generated ) {
			result->append( std::move( node ) );
		}
		std::ranges::sort( all.warnings, { }, []( parse_warning const &w ) {
			return std::tuple( w.where.file, w.where.line, w.where.column );
		} );
		// A FOR loop parses its TO and STEP twice, which finds what is in them twice
		auto const repeats = std::ranges::unique( all.warnings, []( parse_warning const &l, parse_warning const &r ) {
			return std::tuple( l.where.file, l.where.line, l.where.column ) ==
			         std::tuple( r.where.file, r.where.line, r.where.column ) and
			       l.message == r.message;
		} );
		all.warnings.erase( repeats.begin( ), repeats.end( ) );
		return result;
	}
} // namespace daw::basically::parser
