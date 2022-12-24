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
#include "daw/basically/ast/ast_node_class.h"
#include "daw/basically/ast/ast_node_function.h"
#include "daw/basically/parser/parser_state.h"
#include "daw/daw_predicate.h"

#include <daw/daw_contiguous_view.h>
#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <ctre.hpp>

#define daw_fail_if( Condition ) \
	do {                           \
		if( not( Condition ) ) {     \
			std::terminate( );         \
		}                            \
	} while( false )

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

		constexpr char to_upper( char c ) {
			if( c >= 'a' and c <= 'z' ) {
				return c + ( 'a' - 'A' );
			}
			return c;
		}

		constexpr bool match_ascii_nc( daw::string_view upper_lhs,
		                               daw::string_view rhs ) noexcept {
			if( upper_lhs.size( ) != rhs.size( ) ) {
				return false;
			}
			for( std::size_t n = 0; n < upper_lhs.size( ); ++n ) {
				if( upper_lhs[n] != to_upper( rhs[n] ) ) {
					return false;
				}
			}
			return true;
		}

#define DAW_BASICALLY_MAKE_MATCH( keyword )                     \
	constexpr bool match_##keyword( daw::string_view sv ) {       \
		return ctre::starts_with<R"regex("#keyword#"[ |\t]+)regex", \
		                         ctre::case_insensitive>( sv );     \
	}
#define DAW_BASICALLY_MAKE_MATCH_END( keyword )           \
	constexpr bool match_##keyword( daw::string_view sv ) { \
		return match_ascii_nc( "" #keyword, sv );             \
	}

		DAW_BASICALLY_MAKE_MATCH( ALIAS );
		DAW_BASICALLY_MAKE_MATCH( AS );
		DAW_BASICALLY_MAKE_MATCH( CATCH );
		DAW_BASICALLY_MAKE_MATCH( CLASS );
		DAW_BASICALLY_MAKE_MATCH( FOR );
		DAW_BASICALLY_MAKE_MATCH( FOREACH );
		DAW_BASICALLY_MAKE_MATCH( FUNCTION );
		DAW_BASICALLY_MAKE_MATCH( IF );
		DAW_BASICALLY_MAKE_MATCH( LET );
		DAW_BASICALLY_MAKE_MATCH( OPERATOR );
		DAW_BASICALLY_MAKE_MATCH( UNTIL );
		DAW_BASICALLY_MAKE_MATCH( WHILE );
		DAW_BASICALLY_MAKE_MATCH_END( DO );
		DAW_BASICALLY_MAKE_MATCH_END( ENDCLASS );
		DAW_BASICALLY_MAKE_MATCH_END( ENDFUNCTION );
		DAW_BASICALLY_MAKE_MATCH_END( ENDIF );
		DAW_BASICALLY_MAKE_MATCH_END( ENDOPERATOR );
		DAW_BASICALLY_MAKE_MATCH_END( FINALLY );
		DAW_BASICALLY_MAKE_MATCH_END( LOOP );
		DAW_BASICALLY_MAKE_MATCH_END( NEXT );
		DAW_BASICALLY_MAKE_MATCH_END( TRY );

#undef DAW_BASICALLY_MAKE_MATCH
#undef DAW_BASICALLY_MAKE_MATCH_END

		enum class LexTypes {
			Alias,
			As,
			Catch,
			CharRange,
			Comma,
			Do,
			Dot,
			EndClass,
			EndFunction,
			EndIf,
			EndOfFile,
			EndOfLine,
			EndOperator,
			Equal,
			Finally,
			For,
			ForEach,
			If,
			LeftBracket,
			LeftCurlyBracket,
			LeftSquareBracket,
			Let,
			Loop,
			Next,
			Number,
			RightBracket,
			RightCurlyBracket,
			RightSquareBracket,
			String,
			Try,
			Until,
			While,
		};

		struct LexValue {
			LexTypes type;
			daw::string_view part;

			constexpr LexValue( LexTypes t, daw::string_view p ) noexcept
			  : type( t )
			  , part( p ) {}
		};

		constexpr daw::string_view skip_string( daw::string_view &source ) {
			assert( not source.empty( ) );
			std::size_t slash_count = 0;
			char const *const first = std::data( source.pop_front( 1 ) );
			while( not source.empty( ) ) {
				switch( source.front( ) ) {
				case '\\':
					++slash_count;
					break;
				case '"':
					if( slash_count % 2 == 0 ) {
						source.remove_prefix( );
						return daw::string_view( first, std::data( source ) );
					}
					slash_count = 0;
					break;
				default:
					slash_count = 0;
					break;
				}
				source.remove_prefix( );
			}
		}

		constexpr daw::string_view skip_number( daw::string_view &source ) {
			assert( not source.empty( ) );
			char const *first = std::data( source.pop_front( 1 ) );
			source.remove_prefix_while( any_of<'0', '1', '2', '3', '4', '5', '6', '7',
			                                   '8', '9', 'e', '+', '-', '.', '_'> );
			return daw::string_view( first, std::data( source ) );
		}

		daw::vector<LexValue>
		lex_line( daw::string_view &source,
		          daw::vector<LexValue> result = daw::vector<LexValue>{ } ) {
			auto cur_line = get_line( source );
			while( not source.empty( ) and cur_line.empty( ) ) {
				cur_line = get_line( source );
			}

			auto const default_case = [&] {
				result.emplace_back(
				  LexTypes::CharRange,
				  cur_line.pop_front_until( any_of<' ', '\n', '\t', '(', ')', '[', ']',
				                                   '\\', '"', '{', '}', '.'> ) );
			};
			while( not cur_line.empty( ) ) {
				switch( to_upper( cur_line[0] ) ) {
				case '(':
					result.emplace_back( LexTypes::LeftBracket, cur_line.pop_front( 1 ) );
					break;
				case ')':
					result.emplace_back( LexTypes::RightBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '[':
					result.emplace_back( LexTypes::LeftSquareBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case ']':
					result.emplace_back( LexTypes::RightSquareBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '{':
					result.emplace_back( LexTypes::LeftCurlyBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '}':
					result.emplace_back( LexTypes::RightCurlyBracket,
					                     cur_line.pop_front( 1 ) );
					break;
				case '\\':
					cur_line.remove_prefix( );
					break;
				case '=':
					result.emplace_back( LexTypes::Equal, cur_line.pop_front( 1 ) );
					break;
				case ',':
					result.emplace_back( LexTypes::Comma, cur_line.pop_front( 1 ) );
					break;
				case '"':
					result.emplace_back( LexTypes::String, skip_string( cur_line ) );
					break;
				case '.':
					result.emplace_back( LexTypes::Dot, cur_line.pop_front( 1 ) );
					break;
				case '0':
				case '1':
				case '2':
				case '3':
				case '4':
				case '5':
				case '6':
				case '7':
				case '8':
				case '9':
				case '+':
				case '-':
					result.emplace_back( LexTypes::Number, skip_number( cur_line ) );
					break;
				case 'A':
					if( match_ALIAS( cur_line ) ) {
						result.emplace_back( LexTypes::Alias, cur_line.pop_front( 5 ) );
					} else if( match_AS( cur_line ) ) {
						result.emplace_back( LexTypes::As, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'C':
					if( match_CATCH( cur_line ) ) {
						result.emplace_back( LexTypes::Catch, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
				case 'D':
					if( match_DO( cur_line ) ) {
						result.emplace_back( LexTypes::Do, cur_line.pop_front( 2 ) );
					}
				case 'E':
					if( match_ENDFUNCTION( cur_line ) ) {
						result.emplace_back( LexTypes::EndFunction,
						                     cur_line.pop_front( 11 ) );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDCLASS( cur_line ) ) {
						result.emplace_back( LexTypes::EndClass, cur_line.pop_front( 7 ) );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDIF( cur_line ) ) {
						result.emplace_back( LexTypes::EndIf, cur_line.pop_front( 5 ) );
						daw_fail_if( not cur_line.empty( ) );
					} else if( match_ENDOPERATOR( cur_line ) ) {
						result.emplace_back( LexTypes::EndOperator,
						                     cur_line.pop_front( 11 ) );
						daw_fail_if( not cur_line.empty( ) );
					} else {
						default_case( );
					}
					break;
				case 'F':
					if( match_FOR( cur_line ) ) {
						result.emplace_back( LexTypes::For, cur_line.pop_front( 3 ) );
					} else if( match_FOREACH( cur_line ) ) {
						result.emplace_back( LexTypes::ForEach, cur_line.pop_front( 7 ) );
					} else if( match_FINALLY( cur_line ) ) {
						result.emplace_back( LexTypes::Finally, cur_line.pop_front( 7 ) );
					} else {
						default_case( );
					}
					break;
				case 'I':
					if( match_IF( cur_line ) ) {
						result.emplace_back( LexTypes::If, cur_line.pop_front( 2 ) );
					} else {
						default_case( );
					}
					break;
				case 'L':
					if( match_LET( cur_line ) ) {
						result.emplace_back( LexTypes::Let, cur_line.pop_front( 3 ) );
					} else if( match_LOOP( cur_line ) ) {
						result.emplace_back( LexTypes::Loop, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'N':
					if( match_NEXT( cur_line ) ) {
						result.emplace_back( LexTypes::Next, cur_line.pop_front( 4 ) );
					} else {
						default_case( );
					}
					break;
				case 'T':
					if( match_TRY( cur_line ) ) {
						result.emplace_back( LexTypes::Try, cur_line.pop_front( 3 ) );
					} else {
						default_case( );
					}
					break;
				case 'U':
					if( match_UNTIL( cur_line ) ) {
						result.emplace_back( LexTypes::Until, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				case 'W':
					if( match_WHILE( cur_line ) ) {
						result.emplace_back( LexTypes::While, cur_line.pop_front( 5 ) );
					} else {
						default_case( );
					}
					break;
				default:
					default_case( );
					break;
				}
				cur_line.remove_prefix_while( match_ws );
			}
			return result;
		}

		daw::vector<LexValue> lex_file( daw::string_view source ) {
			auto result = daw::vector<LexValue>( );
			while( not source.empty( ) ) {
				result = lex_line( source, daw::move( result ) );
				result.emplace_back( LexTypes::EndOfLine, daw::string_view{ } );
			}
			result.emplace_back( LexTypes::EndOfFile, daw::string_view{ } );
			return result;
		}

		constexpr ast::ASTNodeExpressionPtr
		parse_expression( daw::contiguous_view<LexValue> &lex_parts,
		                  parser_state &state ) {
			return { };
		}

		constexpr ast::ASTNodeExpressionPtr
		parse_expression( daw::string_view source, parser_state &state ) {
			return { };
		}

		constexpr ast::ASTNodeLetPtr parse_let_statement( daw::string_view &source,
		                                                  parser_state &state ) {
			auto ident = source.pop_front_until( '=' );
			ident.trim_suffix( );
			daw_fail_if( ident.empty( ) );
			source.trim_prefix( );
			return daw::make_unique<ast::ASTNodeLet>(
			  ident, parse_expression( source, state ) );
		}

		constexpr ast::ASTNodePtr parse_operator( daw::string_view &source,
		                                          parser_state &state ) {

			return { };
		}

		constexpr ast::ASTNodeFunctionPtr
		parse_function( daw::contiguous_view<LexValue> &lex_parts,
		                parser_state &state ) {
			daw_fail_if( lex_parts.empty( ) );
			auto cur_part = lex_parts.pop_front( );
			daw_fail_if( cur_part.type != LexTypes::CharRange );
			auto name = cur_part.part;
			daw_fail_if( lex_parts.empty( ) );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket );
			daw_fail_if( lex_parts.empty( ) );
			auto func = daw::make_unique<ast::ASTNodeFunction>( name );
			// Parse Params, name = expression,
			cur_part = lex_parts.pop_front( );
			while( cur_part.type == LexTypes::CharRange ) {
				auto ident = lex_parts[0].part;
				daw_fail_if( lex_parts.empty( ) );
				daw_fail_if( ( cur_part = lex_parts.pop_front( ) ).type !=
				             LexTypes::Equal );
				daw_fail_if( lex_parts.empty( ) );
				func->append_param( ident, parse_expression( lex_parts, state ) );
				daw_fail_if( lex_parts.empty( ) );
				cur_part = lex_parts.pop_front( );
			}
			daw_fail_if( cur_part.type != LexTypes::RightBracket );
			lex_parts.remove_prefix( );
			daw_fail_if( lex_parts.empty( ) );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts.empty( ) );
				daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
				func->set_result_type( lex_parts[0].part );
				lex_parts.remove_prefix( );
			}
			daw_fail_if( lex_parts.empty( ) );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine );
			daw_fail_if( lex_parts.empty( ) );
			while( lex_parts[0].type != LexTypes::EndFunction and
			       lex_parts[0].type != LexTypes::EndOfFile ) {
				switch( lex_parts[0].type ) {
				case LexTypes::CharRange:
					// Expression
					break;
				case LexTypes::Do:
					break;
				case LexTypes::For:
					break;
				case LexTypes::ForEach:
					break;
				case LexTypes::If:
					break;
				case LexTypes::Let:
					break;
				case LexTypes::Loop:
					break;
				case LexTypes::Next:
					break;
				case LexTypes::Try:
					break;
				case LexTypes::Until:
					break;
				case LexTypes::While:
					break;
				default:
					break;
				}
			}
			daw_fail_if( lex_parts[0].type != LexTypes::EndFunction );
			lex_parts.pop_front( );
			return func;
		}

		constexpr ast::ASTNodePtr
		parse_alias( daw::contiguous_view<LexValue> &lex_parts,
		             parser_state &state ) {
			return { };
		}

		constexpr ast::ASTNodeClassPtr
		parse_class( daw::contiguous_view<LexValue> &lex_parts,
		             parser_state &state ) {
			daw_fail_if( lex_parts.empty( ) );
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto name = lex_parts.pop_front( ).part;
			// Classes are variables followed by functions
			auto cur_line = get_line( source );

			auto result = daw::make_unique<ast::ASTNodeClass>( name );
			// Variables
			while( match_LET( cur_line ) ) {
				result->append_variable(
				  parse_let_statement( cur_line.substr( 3 ).trim_prefix( ), state ) );
				cur_line = get_line( source );
			}
			// Functions
			auto functions = daw::vector<ast::ASTNodePtr>( );
			while( match_FUNCTION( cur_line ) ) {
				result->append_function(
				  parse_function( cur_line.substr( 8 ).trim_prefix( ), state ) );
				cur_line = get_line( source );
			}
			if( not match_ENDCLASS( cur_line ) ) {
				// TODO: Error
				std::terminate( );
			}
			return result;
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
			case 'A':
				if( match_ALIAS( cur_line ) ) {
					cur_line = cur_line.substr( 5 ).trim_prefix( );
					result.append( parse_alias( cur_line, state ) );
				}
				// Syntax Error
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
			case 'F':
				if( match_FUNCTION( cur_line ) ) {
					result.append(
					  parse_function( cur_line.substr( 8 ).trim_prefix( ), state ) );
				}
				// Syntax error
				break;
			case 'O':
				if( match_OPERATOR( cur_line ) ) {
					result.append(
					  parse_operator( cur_line.substr( 8 ).trim_prefix( ), state ) );
				}
				// Syntax error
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