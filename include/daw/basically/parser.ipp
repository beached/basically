// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/ast/ast_node_class.h"
#include "daw/basically/ast/ast_node_function.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/parser.h"
#include "daw/basically/parser/parser_state.h"

#include <daw/daw_unique_ptr.h>

namespace daw::basically::parser {
	namespace {
		constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state ) {
			if( lex_parts.empty( ) or lex_parts[0].type == LexTypes::EndOfFile ) {
				return { };
			}
			auto result = ast::ASTNodeExpressionPtr{ };
			switch( lex_parts[0].type ) {
			case LexTypes::CharRange:

				break;
			case LexTypes::String:
				// String Literal
				break;
			case LexTypes::Number:
				// Number literal
				break;
			case LexTypes::LeftCurlyBracket:
				// Array creation
				break;
			default:
				std::terminate( );
			}
			return result;
		}

		constexpr ast::ASTNodeLetPtr parse_let_statement( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto ident = lex_parts.pop_front( ).part;
			return daw::make_unique<ast::ASTNodeLet>(
			  ident, parse_expression( lex_parts, state ) );
		}

		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_block( lexer_range &lex_parts, parser_state &state ) {
			auto block = daw::make_unique<ast::ASTNodeBlock>( );
			while( ( ( lex_parts[0].type != EndOfBlock ) and ... ) and
			       lex_parts[0].type != LexTypes::EndOfFile ) {
				switch( lex_parts[0].type ) {
				case LexTypes::CharRange:
					// Expression
					break;
				case LexTypes::Do:
					// Do...While expression
					break;
				case LexTypes::For:
					// For name {AS Type} = init_value TO last_value_inclusive {STEP
					// count_by = 1} ... NEXT
					break;
				case LexTypes::ForEach:
					// ForEach item_name IN list_of_things ... NEXT
					break;
				case LexTypes::If:
					// If expression THEN ... {ELSEIF expression THEN}... {ELSE}...ENDIF
					break;
				case LexTypes::Let:
					lex_parts.remove_prefix( );
					block->append( parse_let_statement( lex_parts, state ) );
					break;
				case LexTypes::Return:
					// Return expression
					break;
				case LexTypes::Try:
					// Try ... {CATCH|CATCH name}...FINALLY...ENDTRY
					break;
				case LexTypes::While:
					// While expression ... WEND
					break;
				default:
					std::terminate( );
				}
			}
			return block;
		}

		constexpr ast::ASTNodeFunctionPtr parse_operator( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket );
			auto func = daw::make_unique<ast::ASTNodeFunction>( name );
			// For prefix operators, they are only unary
			// For infix operators, they are only binary
			// Parse Params, name = expression,
			int param_count = 0;
			while( lex_parts[0].type == LexTypes::CharRange ) {
				auto ident = lex_parts.pop_front( ).part;
				daw_fail_if( lex_parts[0].type != LexTypes::Equal );
				func->append_param( ident, parse_expression( lex_parts, state ) );
				++param_count;
			}
			daw_fail_if( param_count < 1 or param_count > 2 );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts.empty( ) );
				daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
				func->set_result_type( lex_parts[0].part );
				lex_parts.remove_prefix( );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine );
			auto block = parse_block<LexTypes::EndOperator>( lex_parts, state );

			daw_fail_if( lex_parts[0].type != LexTypes::EndOperator );
			lex_parts.remove_prefix( );
			return func;
		}

		constexpr ast::ASTNodeFunctionPtr parse_function( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket );
			auto func = daw::make_unique<ast::ASTNodeFunction>( name );
			// Parse Params, name = expression,
			while( lex_parts[0].type == LexTypes::CharRange ) {
				auto ident = lex_parts.pop_front( ).part;
				daw_fail_if( lex_parts[0].type != LexTypes::Equal );
				func->append_param( ident, parse_expression( lex_parts, state ) );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts.empty( ) );
				daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
				func->set_result_type( lex_parts[0].part );
				lex_parts.remove_prefix( );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine );
			auto block = parse_block<LexTypes::EndFunction>( lex_parts, state );
			daw_fail_if( lex_parts[0].type != LexTypes::EndFunction );
			lex_parts.remove_prefix( );
			return func;
		}

		constexpr ast::ASTNodePtr parse_alias_statement( lexer_range &lex_parts,
		                                                 parser_state &state ) {
			// ALIAS name = type
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal );
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto aliased_to = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine );
			// TODO
			(void)name;
			(void)aliased_to;
			return { };
		}

		constexpr ast::ASTNodeClassPtr parse_class( lexer_range &lex_parts,
		                                            parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::CharRange );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine );

			auto result = daw::make_unique<ast::ASTNodeClass>( name );
			auto functions = daw::vector<ast::ASTNodePtr>( );

			while( lex_parts[0].type != LexTypes::EndClass ) {
				switch( lex_parts[0].type ) {
				case LexTypes::Let:
					lex_parts.remove_prefix( );
					result->append_variable( parse_let_statement( lex_parts, state ) );
					break;
				case LexTypes::Function:
					lex_parts.remove_prefix( );
					result->append_function( parse_function( lex_parts, state ) );
					break;
				default:
					// Error, only Let and Functions are allowed in classes
					std::terminate( );
				}
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndClass );
			return result;
		}
	} // namespace

	/// \brief Parse the lexed range
	/// \p lex_parts A contiguous collection of LexValues
	constexpr ast::ASTNodeBlock parse( lexer_range lex_parts ) {
		auto state = parser::parser_state( );
		auto result = ast::ASTNodeBlock( );
		while( lex_parts[0].type != LexTypes::EndOfFile ) {
			switch( lex_parts.pop_front( ).type ) {
			case LexTypes::Alias:
				result.append( parse_alias_statement( lex_parts, state ) );
				break;
			case LexTypes::Let:
				result.append( parse_let_statement( lex_parts, state ) );
				break;
			case LexTypes::Class:
				result.append( parse_class( lex_parts, state ) );
				break;
			case LexTypes::Function:
				result.append( parse_function( lex_parts, state ) );
				break;
			case LexTypes::Operator:
				result.append( parse_operator( lex_parts, state ) );
				break;
			default:
				// Syntax Error
				std::terminate( );
			}
		}
		return result;
	}
} // namespace daw::basically::parser