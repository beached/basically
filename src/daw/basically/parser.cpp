// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/parser.h"
#include "daw/basically/ast.h"
#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/parser/parser_state.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <ctre.hpp>

namespace daw::basically::parser {
	namespace {
		inline constexpr auto match_ws = any_of<' ', '\t'>;
		inline constexpr auto match_not_ws = not_fn( match_ws );

		constexpr void skip_ws( daw::string_view &source ) {
			source.remove_prefix_while( match_ws );
		}

		constexpr daw::string_view get_line( daw::string_view &source ) {
			source.trim_prefix( ); // skip all leading whitespace blank lines
			auto cur_line = source.pop_front_until( '\n' ).trim_suffix( );
			// If the line ends in a \ character we are continuing the line to the
			// next
			while( cur_line.ends_with( '\\' ) ) {
				auto tmp = source.pop_front_until( '\n' ).trim_suffix( );
				cur_line.resize( daw::data_end( tmp ) - std::data( cur_line ) );
			}
			return cur_line;
		}

#define DAW_BASICALLY_MAKE_MATCH( keyword )                     \
	constexpr bool match_##keyword( daw::string_view sv ) {       \
		return ctre::starts_with<R"regex("#keyword#"[ |\t]+)regex", \
		                         ctre::case_insensitive>( sv );     \
	}
		DAW_BASICALLY_MAKE_MATCH( LET );
		DAW_BASICALLY_MAKE_MATCH( CLASS );
		DAW_BASICALLY_MAKE_MATCH( ENDCLASS );
		DAW_BASICALLY_MAKE_MATCH( FUNCTION );
		DAW_BASICALLY_MAKE_MATCH( ENDFUNCTION );
		DAW_BASICALLY_MAKE_MATCH( OPERATOR );
		DAW_BASICALLY_MAKE_MATCH( ENDOPERATOR );

#undef DAW_BASICALLY_MAKE_MATCH

		constexpr char to_upper( char c ) {
			if( c >= 'a' and c <= 'z' ) {
				return c + ( 'a' - 'A' );
			}
			return c;
		}

		constexpr ast::ASTNodeExpressionPtr
		parse_expression( daw::string_view source, parser_state &state ) {
			return { };
		}

		constexpr ast::ASTNodePtr parse_let_statement( daw::string_view source,
		                                               parser_state &state ) {
			auto ident = source.pop_front_until( '=' );
			ident.trim_suffix( );
			if( ident.empty( ) ) {
				// TODO: Error
				std::terminate( );
			}
			source.trim_prefix( );
			return new ast::ASTNodeLet( ident, parse_expression( source, state ) );
		}

		constexpr ast::ASTNodePtr parse_function( daw::string_view &source,
		                                          parser_state &state ) {

			return { };
		}

		constexpr ast::ASTNodePtr parse_class( daw::string_view &source,
		                                       parser_state &state ) {
			auto name = get_line( source );
			if( name.empty( ) ) {
				// TODO: Error
				std::terminate( );
			}
			// Classes are variables followed by functions
			auto cur_line = get_line( source );
			// Variables
			auto variables = daw::vector<ast::ASTNodePtr>( );
			while( match_LET( cur_line ) ) {
				variables.push_back(
				  parse_let_statement( cur_line.substr( 3 ).trim_prefix( ), state ) );
				cur_line = get_line( source );
			}
			// Functions
			auto functions = daw::vector<ast::ASTNodePtr>( );
			while( match_FUNCTION( cur_line ) ) {
				functions.push_back(
				  parse_function( cur_line.substr( 8 ).trim_prefix( ), state ) );
				cur_line = get_line( source );
			}
			if( not match_ENDCLASS( cur_line ) ) {
				// TODO: Error
				std::terminate( );
			}
			return { };
		}
	} // namespace

	ast::ASTNodeBlock parse( daw::string_view source ) {
		auto state = parser::parser_state( );
		auto result = ast::ASTNodeBlock( );
		auto cur_line = get_line( source );
		while( not cur_line.empty( ) ) {
			switch( to_upper( cur_line.front( ) ) ) {
			case '\'':
			case '#':
				// Comment Lines
				break;
			case 'C':
				if( match_CLASS( cur_line ) ) {
					cur_line = cur_line.substr( 5 ).trim_prefix( );
					if( cur_line.empty( ) ) {
						// Syntax Error
						std::terminate( );
					}
					auto class_source =
					  daw::string_view( std::data( cur_line ), daw::data_end( source ) );
					result.append( parse_class( class_source, state ) );
					source = class_source;
				}
				// Syntax Error
				break;
			case 'L':
				if( match_LET( cur_line ) ) {
					result.append(
					  parse_let_statement( cur_line.substr( 3 ).trim_prefix( ), state ) );
				}
				// Syntax Error
				break;
			default:
				// Syntax Error
				break;
			}
			cur_line = get_line( source );
		}
		return result;
	}
} // namespace daw::basically::parser