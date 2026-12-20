// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/builtins.ipp"
#include "daw/basically/defines.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/parser.h"
#include "daw/basically/parser/parse_float_impl.h"
#include "daw/basically/parser/parser_state.h"

#include <daw/daw_parser_helper_sv.h>
#include <daw/daw_unique_ptr.h>

namespace daw::basically::parser {
	namespace {
		template<LexTypes... LastItems>
		constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state );

		template<LexTypes... LastItems>
		constexpr ast::ASTNodeStatementFunctionParamPtr
		parse_statement_function_parameter( lexer_range &lex_parts,
		                                    parser_state &state );

		constexpr ast::ASTNodeExpressionFunctionCallPtr
		parse_expression_function_call( lexer_range &lex_parts,
		                                parser_state &state );

		constexpr ast::ASTNodeExpressionPtr
		parse_next_expression( lexer_range &lex_parts, parser_state &state,
		                       std::vector<ast::ASTNodeExpressionPtr> &expr_stack,
		                       bool is_rhs ) {
			bool do_again = true;
			while( do_again ) {
#if defined( DEBUG ) or not defined( NDEBUG )
				auto cur_part = lex_parts[0];
				(void)cur_part;
#endif
				do_again = false;
				switch( lex_parts[0].type ) {
				case LexTypes::LeftBracket: {
					// Bracketed expression
					lex_parts.remove_prefix( );
					auto result =
					  parse_expression<LexTypes::RightBracket>( lex_parts, state );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
					             "Expected closing bracket" );
					return daw::make_unique<ast::ASTNodeExpressionBracketed>(
					  std::move( result ) );
				}
				case LexTypes::Equal:
				case LexTypes::Identifier:
					if( lex_parts[1].type == LexTypes::LeftBracket ) {
						return parse_expression_function_call( lex_parts, state );
					} else if( lex_parts[1].type == LexTypes::Equal and
					           lex_parts[0].type == LexTypes::Identifier and
					           std::prev( lex_parts.begin( ) )->type ==
					             LexTypes::EndOfLine ) {
						// We know prev is valid as we always start with StartOfFile
						// Assignment
						auto identifier = daw::make_unique<ast::ASTNodeIdentifier>(
						  lex_parts.pop_front( ).part );
						lex_parts.remove_prefix( ); // = equal
						auto expr =
						  parse_expression<LexTypes::EndOfLine>( lex_parts, state );
						daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
						             "Expected end of line at end of assignment" );
						return daw::make_unique<
						  ast::ASTNodeExpressionOperatorBuiltinAssignment>(
						  std::move( identifier ), std::move( expr ) );
					} else if( auto op = state.find_op( lex_parts[0].part,
					                                    expr_stack.empty( ) or is_rhs
					                                      ? operator_type::Prefix
					                                      : operator_type::Infix );
					           op ) {

						if( op->type == operator_type::Prefix ) {
							lex_parts.remove_prefix( );
							return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
							  op->name,
							  op->precedence,
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
						}
						daw_fail_if( expr_stack.empty( ),
						             "Infix operator without preceding expression" );
						lex_parts.remove_prefix( );
						if( expr_stack.back( )->expression_type( ) ==
						    ast::ASTNodeExpressionType::Value ) {
							auto lhs = std::move( expr_stack.back( ) );
							expr_stack.pop_back( );
							return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
							  op->name,
							  op->precedence,
							  std::move( lhs ),
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
						}
						if( expr_stack.back( )->precedence( ) >= op->precedence ) {
							auto tmp = ast::ASTNodeExpressionOperatorCallPtr(
							  static_cast<ast::ASTNodeExpressionOperatorCall *>(
							    expr_stack.back( ).release( ) ) );
							expr_stack.pop_back( );
							tmp->right = daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
							  op->name,
							  op->precedence,
							  std::move( tmp->right ),
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
							return tmp;
						}
						auto lhs = ast::ASTNodeExpressionOperatorCallPtr(
						  static_cast<ast::ASTNodeExpressionOperatorCall *>(
						    expr_stack.back( ).release( ) ) );
						expr_stack.pop_back( );
						return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
						  op->name,
						  op->precedence,
						  std::move( lhs ),
						  parse_next_expression( lex_parts, state, expr_stack, true ) );
					}
					{
						auto pstr = lex_parts[0].part;
						auto p = daw::string_view( pstr );
						auto const is_all_symbol = [&]( daw::string_view haystack ) {
							auto pos = haystack.find_first_not_of_if( lexer::is_symbol_char );
							return pos == daw::string_view::npos;
						}( p );
						if( not is_all_symbol ) {
							// it's either all symbol or none
							return daw::make_unique<ast::ASTNodeIdentifier>(
							  lex_parts.pop_front( ).part );
						}
						bool found = false;
						while( not p.empty( ) ) {
							p.remove_suffix( );
							if( state.find_op( p ) ) {
								lex_parts.add_prefix( );
								lex_parts[0] = LexValue{ LexTypes::Identifier, p };
								lex_parts[1].part = lex_parts[1].part.substr( p.size( ) );
								found = true;
								do_again = true;
								break;
							}
						}
						daw_fail_if( not found, "Unknown operator" );
						daw_fail_if( not do_again, "Unknown operator" );
						break;
					}
				case LexTypes::String:
					return daw::make_unique<ast::ASTNodeExpressionValueString>(
					  lex_parts.pop_front( ).part, ast::IsConstant::Yes );
				case LexTypes::Integer: {
					// Integer Literal
					// Fits into uint64 for parsing
					constexpr daw::string_view max_uint64_str = "18446744073709551615";
					auto const num_s = lex_parts.pop_front( ).part;
					auto const num_str = daw::string_view( num_s );
					if( num_str.size( ) < max_uint64_str.size( ) or
					    ( num_str.size( ) == max_uint64_str.size( ) and
					      num_str <= max_uint64_str ) ) {
						auto const u =
						  daw::parser::parse_unsigned_int<std::uint64_t>( num_str );
						if( u <= 4294967295 ) {
							return daw::make_unique<ast::ASTNodeExpressionValueUInt32>(
							  static_cast<std::uint32_t>( u ), ast::IsConstant::Yes );
						}
						return daw::make_unique<ast::ASTNodeExpressionValueUInt64>(
						  u, ast::IsConstant::Yes );
					}
					auto const u =
					  daw::parser::parse_unsigned_int<daw::uint128_t>( num_str );
					return daw::make_unique<ast::ASTNodeExpressionValueUInt128>(
					  u, ast::IsConstant::Yes );
				}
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
				case LexTypes::LeftCurlyBracket:
					not_implemented( );
				case LexTypes::Unknown:
				case LexTypes::Alias:
				case LexTypes::As:
				case LexTypes::Block:
				case LexTypes::Break:
				case LexTypes::Catch:
				case LexTypes::Class:
				case LexTypes::Comma:
				case LexTypes::Do:
				case LexTypes::Dot:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
				case LexTypes::EndFunction:
				case LexTypes::EndIf:
				case LexTypes::EndLoop:
				case LexTypes::EndOfFile:
				case LexTypes::EndOfLine:
				case LexTypes::EndOperator:
				case LexTypes::EndTry:
				case LexTypes::Finally:
				case LexTypes::For:
				case LexTypes::ForEach:
				case LexTypes::Function:
				case LexTypes::If:
				case LexTypes::LeftSquareBracket:
				case LexTypes::Let:
				case LexTypes::Loop:
				case LexTypes::Next:
				case LexTypes::Operator:
				case LexTypes::OperatorPrecedence:
				case LexTypes::Return:
				case LexTypes::RightBracket:
				case LexTypes::RightCurlyBracket:
				case LexTypes::RightSquareBracket:
				case LexTypes::StartOfFile:
				case LexTypes::Step:
				case LexTypes::Then:
				case LexTypes::To:
				case LexTypes::Try:
				case LexTypes::TypeOf:
				case LexTypes::WEnd:
				case LexTypes::While:
				default:
					impl::do_error( "Unexpected token" );
				}
			}
			impl::do_error( "How did I get here" );
		}

		template<LexTypes... LastItems>
		constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state ) {
			static_assert( sizeof...( LastItems ) > 0,
			               "Must specify stop condition" );
			auto expr_stack = std::vector<ast::ASTNodeExpressionPtr>( );
			while( ( ( lex_parts[0].type != LastItems ) and ... ) ) {
#if defined( DEBUG ) or not defined( NDEBUG )
				auto cur_part = lex_parts[0];
				(void)cur_part;
#endif
				expr_stack.emplace_back(
				  parse_next_expression( lex_parts, state, expr_stack, false ) );
			}
			daw_fail_if( expr_stack.size( ) != 1, "Unexpected expression stack" );
			return std::move( expr_stack.back( ) );
		}

		constexpr ast::ASTNodeStatementFunctionParamPtr
		parse_statement_function_parameter( lexer_range &lex_parts,
		                                    parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Missing identifier" );
			auto result = daw::make_unique<ast::ASTNodeStatementFunctionParam>(
			  lex_parts.pop_front( ).part );
			switch( lex_parts[0].type ) {
			case LexTypes::As: {
				// As does not imply defaulted values
				lex_parts.remove_prefix( );
				// Non-casting As is like  = Type()
				daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
				             "Expected type name after AS in param" );
				result->type = daw::make_unique<ast::ASTNodeExpressionTypeName>(
				  lex_parts.pop_front( ).part );
				daw_fail_if( not( any_of<LexTypes::Comma, LexTypes::RightBracket>(
				               lex_parts[0].type ) ),
				             "Expected comma or right bracket after parameter" );
				break;
			}
			case LexTypes::Equal: {
				lex_parts.remove_prefix( );
				result->type_value =
				  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts,
					                                                           state );
				daw_fail_if( not( any_of<LexTypes::Comma, LexTypes::RightBracket>(
				               lex_parts[0].type ) ),
				             "Expected comma or right bracket after parameter" );
				break;
			}
			case LexTypes::Comma:
			case LexTypes::RightBracket:
				break;
			case LexTypes::Unknown:
			case LexTypes::Alias:
			case LexTypes::Block:
			case LexTypes::Break:
			case LexTypes::Catch:
			case LexTypes::Class:
			case LexTypes::Do:
			case LexTypes::Dot:
			case LexTypes::Else:
			case LexTypes::ElseIf:
			case LexTypes::EndBlock:
			case LexTypes::EndClass:
			case LexTypes::EndFunction:
			case LexTypes::EndIf:
			case LexTypes::EndLoop:
			case LexTypes::EndOfFile:
			case LexTypes::EndOfLine:
			case LexTypes::EndOperator:
			case LexTypes::EndTry:
			case LexTypes::False:
			case LexTypes::Finally:
			case LexTypes::For:
			case LexTypes::ForEach:
			case LexTypes::Function:
			case LexTypes::Identifier:
			case LexTypes::If:
			case LexTypes::Inf:
			case LexTypes::Integer:
			case LexTypes::LeftBracket:
			case LexTypes::LeftCurlyBracket:
			case LexTypes::LeftSquareBracket:
			case LexTypes::Let:
			case LexTypes::Loop:
			case LexTypes::NaN:
			case LexTypes::Next:
			case LexTypes::Number:
			case LexTypes::Operator:
			case LexTypes::OperatorPrecedence:
			case LexTypes::Return:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::StartOfFile:
			case LexTypes::Step:
			case LexTypes::String:
			case LexTypes::Then:
			case LexTypes::To:
			case LexTypes::True:
			case LexTypes::Try:
			case LexTypes::TypeOf:
			case LexTypes::WEnd:
			case LexTypes::While:
			default:
				impl::do_error( "Expected AS or = or end or next parameter" );
			}
			return result;
		}

		constexpr ast::ASTNodeExpressionFunctionCallPtr
		parse_expression_function_call( lexer_range &lex_parts,
		                                parser_state &state ) {

			auto name = lex_parts.pop_front( ).part;
			auto result =
			  daw::make_unique<ast::ASTNodeExpressionFunctionCall>( name );
			lex_parts.remove_prefix( ); // (
			while( not any_of<LexTypes::RightBracket,
			                  LexTypes::EndOfLine,
			                  LexTypes::EndOfFile>( lex_parts[0].type ) ) {
				result->add_param(
				  parse_expression<LexTypes::Comma, LexTypes::RightBracket>( lex_parts,
					                                                           state ) );
				if( lex_parts[0].type == LexTypes::Comma ) {
					lex_parts.remove_prefix( );
				}
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Missing right bracket" );
			assert( result );
			state.register_function_call( *result );
			return result;
		}

		constexpr ast::ASTNodeStatementLetPtr
		parse_statement_let( lexer_range &lex_parts, parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto ident =
			  daw::make_unique<ast::ASTNodeIdentifier>( lex_parts.pop_front( ).part );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal,
			             "Missing assignment = in LET statement" );
			return daw::make_unique<ast::ASTNodeStatementLet>(
			  std::move( ident ),
			  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) );
		}

		constexpr ast::ASTNodePtr parse_statement_alias( lexer_range &lex_parts,
		                                                 parser_state &state ) {
			// ALIAS identifier = type
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );

			auto name = daw::make_unique<ast::ASTNodeExpressionTypeName>(
			  lex_parts.pop_front( ).part );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal,
			             "Expected = in ALIAS statement" );
			auto aliased_to = [&]( ) -> ast::ASTNodeExpressionTypeIdPtr {
				if( lex_parts[0].type == LexTypes::Identifier ) {
					auto result = daw::make_unique<ast::ASTNodeExpressionTypeName>(
					  lex_parts.pop_front( ).part );
					return result;
				}
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::TypeOf,
				             "Expected identifier or typeof" );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket,
				             "Expected a (" );
				auto result =
				  parse_expression<LexTypes::RightBracket>( lex_parts, state );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
				             "Expected ) at end of TYPEOF statement" );
				return daw::make_unique<ast::ASTNodeStatementTypeOf>(
				  std::move( result ) );
			}( );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			return daw::make_unique<ast::ASTNodeStatementAlias>(
			  std::move( name ), std::move( aliased_to ) );
		}

		constexpr ast::ASTNodePtr parse_statement_if( lexer_range &lex_parts,
		                                              parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop_do_while( lexer_range &lex_parts,
		                               parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopForPtr
		parse_statement_loop_for( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] /*constexpr*/ ast::ASTNodeStatementLoopForEachPtr
		parse_statement_loop_for_each( lexer_range &lex_parts,
		                               parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop_while_wend( lexer_range &lex_parts,
		                                 parser_state &state );

		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_block( lexer_range &lex_parts, parser_state &state,
		             bool in_loop = false, ast::ASTNodeBlockPtr block = { } ) {
			static_assert( sizeof...( EndOfBlock ) > 0,
			               "Must specify at least one end of block tokens" );
			if( not block ) {
				block = daw::make_unique<ast::ASTNodeBlock>( );
			}
			while( ( ( lex_parts[0].type != EndOfBlock ) and ... ) and
			       lex_parts[0].type != LexTypes::EndOfFile ) {

#if defined( DEBUG ) or not defined( NDEBUG )
				auto cur_part = lex_parts[0];
				(void)cur_part;
#endif
				switch( lex_parts[0].type ) {
					// *****************************************
				case LexTypes::Alias:
					// *****************************************
					lex_parts.remove_prefix( );
					block->append( parse_statement_alias( lex_parts, state ) );
					break;
				case LexTypes::Break:
					daw_fail_if( not in_loop, "Break statement found outside a loop" );
					lex_parts.remove_prefix( );
					block->append( daw::make_unique<ast::ASTNodeStatementBreak>( ) );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Expected end of line at end of assignment" );
					break;
				case LexTypes::Identifier:
					if( std::prev( lex_parts.begin( ) )->type == LexTypes::EndOfLine and
					    lex_parts[1].type == LexTypes::Equal ) {
						// We know prev is valid as we always start with StartOfFile
						// Assignment
						auto identifier = daw::make_unique<ast::ASTNodeIdentifier>(
						  lex_parts.pop_front( ).part );
						lex_parts.remove_prefix( ); // = equal
						auto expr =
						  parse_expression<LexTypes::EndOfLine>( lex_parts, state );
						daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
						             "Expected end of line at end of assignment" );
						block->append(
						  daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
						    std::move( identifier ), std::move( expr ) ) );
						break;
					}
					block->append( parse_expression<LexTypes::EndOfLine, EndOfBlock...>(
					  lex_parts, state ) );
					break;
					// *****************************************
				case LexTypes::Do: {
					// DO ... WHILE expression
					lex_parts.remove_prefix( );
					block->append( parse_statement_loop_do_while( lex_parts, state ) );
					break;
				}
					// *****************************************
				case LexTypes::For:
					// For identifier {AS Type} = init_value TO last_value_inclusive
					// {STEP count_by = 1} ... NEXT
					lex_parts.remove_prefix( );
					block->append( parse_statement_loop_for( lex_parts, state ) );
					break;
					// *****************************************
				case LexTypes::ForEach:
					// ForEach item_name IN list_of_things ... NEXT
					lex_parts.remove_prefix( );
					block->append( parse_statement_loop_for_each( lex_parts, state ) );
					break;
					// *****************************************
				case LexTypes::If:
					// If expression THEN ... {ELSEIF expression THEN}... {ELSE}...ENDIF
					lex_parts.remove_prefix( );
					block->append( parse_statement_if( lex_parts, state ) );
					break;
					// *****************************************
				case LexTypes::Let:
					lex_parts.remove_prefix( );
					block->append( parse_statement_let( lex_parts, state ) );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Expected end of line" );
					break;
					// *****************************************
				case LexTypes::Loop:
					lex_parts.remove_prefix( );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Unexpected text after LOOP statement" );
					block->append( parse_statement_loop( lex_parts, state ) );
					break;
				case LexTypes::Return:
					lex_parts.remove_prefix( );
					block->append( daw::make_unique<ast::ASTNodeStatementReturn>(
					  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) ) );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Expected end of line" );
					break;
					// *****************************************
				case LexTypes::Try:
					// Try ... {CATCH|CATCH identifier}...FINALLY...ENDTRY
					not_implemented( );
					// *****************************************
				case LexTypes::While:
					// While expression ... WEND
					lex_parts.remove_prefix( );
					block->append( parse_statement_loop_while_wend( lex_parts, state ) );
					break;
					// *****************************************
				case LexTypes::Unknown:
				case LexTypes::As:
				case LexTypes::Block:
				case LexTypes::Catch:
				case LexTypes::Class:
				case LexTypes::Comma:
				case LexTypes::Dot:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
				case LexTypes::EndFunction:
				case LexTypes::EndIf:
				case LexTypes::EndLoop:
				case LexTypes::EndOfFile:
				case LexTypes::EndOfLine:
				case LexTypes::EndOperator:
				case LexTypes::EndTry:
				case LexTypes::Equal:
				case LexTypes::False:
				case LexTypes::Finally:
				case LexTypes::Function:
				case LexTypes::Inf:
				case LexTypes::Integer:
				case LexTypes::LeftBracket:
				case LexTypes::LeftCurlyBracket:
				case LexTypes::LeftSquareBracket:
				case LexTypes::NaN:
				case LexTypes::Next:
				case LexTypes::Number:
				case LexTypes::Operator:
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
				case LexTypes::TypeOf:
				case LexTypes::WEnd:
				default:
					impl::do_error( "Unexpected token" );
				}
			}
			return block;
		}

		[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
		negate_expression( ast::ASTNodeExpressionPtr expr,
		                   parser_state & /*state*/ ) {
			return expr;
		}

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop_do_while( lexer_range &lex_parts,
		                               parser_state &state ) {
			auto loop_body = parse_block<LexTypes::While>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::While,
			             "Expected WHILE statement" );
			auto exit_condition =
			  parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line after WHILE condition" );

			auto cond_body = daw::make_unique<ast::ASTNodeBlock>( );
			cond_body->append( daw::make_unique<ast::ASTNodeStatementBreak>( ) );
			auto if_state = daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  negate_expression( std::move( exit_condition ), state ),
			  std::move( cond_body ) );
			loop_body->append( std::move( if_state ) );
			loop_body = parse_block<LexTypes::WEnd>(
			  lex_parts, state, true, std::move( loop_body ) );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop( lexer_range &lex_parts, parser_state &state ) {
			auto loop_body = parse_block<LexTypes::EndLoop>( lex_parts, state, true );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndLoop,
			             "Expected NEXT statement after FOR loop block" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopForPtr
		parse_statement_loop_for( lexer_range &lex_parts, parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );

			auto counter_param_name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal,
			             "Missing assignment = in FOR loop counter" );
			auto counter_param =
			  daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
			    new ast::ASTNodeIdentifier( counter_param_name ),
			    parse_expression<LexTypes::To>( lex_parts, state ) );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::To,
			             "Missing assignment TO in FOR loop" );
			auto last_expr = parse_expression<LexTypes::Step, LexTypes::EndOfLine>(
			  lex_parts, state );
			// Build exit condition
			auto step_expr = [&]( ) -> ast::ASTNodeExpressionPtr {
				if( lex_parts[0].type == LexTypes::Step ) {
					auto result =
					  parse_expression<LexTypes::EndOfLine>( lex_parts, state );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Expected end of line at end of FOR statement" );
					return result;
				}
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
				             "Expected end of line at end of FOR statement" );
				return daw::make_unique<ast::ASTNodeExpressionValueInt32>(
				  1, ast::IsConstant::Yes );
			}( );
			auto loop_body = parse_block<LexTypes::Next>( lex_parts, state, true );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Next,
			             "Expected NEXT statement after FOR loop block" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line after NEXT statement" );

			return new ast::ASTNodeStatementLoopFor( std::move( counter_param ),
			                                         std::move( last_expr ),
			                                         std::move( step_expr ),
			                                         std::move( loop_body ) );
		}

		[[nodiscard]] /*constexpr*/ ast::ASTNodeStatementLoopForEachPtr
		parse_statement_loop_for_each( lexer_range & /*lex_parts*/,
		                               parser_state & /*state*/ ) {
			//`FOREACH element IN group`...`NEXT`
			not_implemented( );
		}

		[[nodiscard]] constexpr ast::ASTNodeStatementLoopLoopEndLoopPtr
		parse_statement_loop_while_wend( lexer_range &lex_parts,
		                                 parser_state &state ) {
			auto condition = negate_expression(
			  parse_expression<LexTypes::EndOfLine>( lex_parts, state ), state );
			auto cond_body = daw::make_unique<ast::ASTNodeBlock>( );
			cond_body->append( daw::make_unique<ast::ASTNodeStatementBreak>( ) );
			auto if_state = daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  std::move( condition ), std::move( cond_body ) );
			auto loop_body = daw::make_unique<ast::ASTNodeBlock>( );
			loop_body->append( std::move( if_state ) );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line after WHILE condition" );
			loop_body = parse_block<LexTypes::WEnd>(
			  lex_parts, state, true, std::move( loop_body ) );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::WEnd,
			             "Expected WHILE loop to end with WEND statement" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line after WHILE condition" );
			return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
			  std::move( loop_body ) );
		}

		constexpr ast::ASTNodePtr parse_statement_if( lexer_range &lex_parts,
		                                              parser_state &state ) {
			// IF expression THEN...{ELSE}...ENDIF
			auto condition = parse_expression<LexTypes::Then>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Then,
			             "Expected THEN in IF statement" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			auto block_true =
			  parse_block<LexTypes::Else, LexTypes::ElseIf, LexTypes::EndIf>(
			    lex_parts, state );
			if( lex_parts[0].type == LexTypes::EndIf ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
				             "Expected end of line" );
				return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
				  std::move( condition ), std::move( block_true ) );
			}
			auto block_false = [&]( ) -> ast::ASTNodeBlockPtr {
				if( lex_parts[0].type == LexTypes::ElseIf ) {
					lex_parts.remove_prefix( );
					auto elseif_block = daw::make_unique<ast::ASTNodeBlock>( );
					elseif_block->append( parse_statement_if( lex_parts, state ) );
					return elseif_block;
				}
				auto result = parse_block<LexTypes::EndIf>( lex_parts, state );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndIf,
				             "Expected ENDIF" );
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
				             "Expected end of line" );
				return result;
			}( );

			return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
			  std::move( condition ),
			  std::move( block_true ),
			  std::move( block_false ) );
		}

		constexpr ast::ASTNodeStatementOperatorPtr
		parse_statement_operator( lexer_range &lex_parts, parser_state &state,
		                          bool is_builtin ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket,
			             "Expected ( token" );
			auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>( name );
			// For prefix operators, they are only unary
			// For infix operators, they are only binary
			// Parse Params, identifier = expression,
			int param_count = 0;
			while( lex_parts[0].type == LexTypes::Identifier ) {

				auto ident = lex_parts.pop_front( ).part;
				if( lex_parts[0].type == LexTypes::Equal ) {
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal,
					             "Expected = token" );
					auto param = daw::make_unique<ast::ASTNodeStatementFunctionParam>(
					  ident, parse_expression<LexTypes::EndOfLine>( lex_parts, state ) );
					func->params.push_back( std::move( param ) );
				} else {
					daw_fail_if( ( not any_of<LexTypes::RightBracket, LexTypes::Comma>(
					               lex_parts[0].type ) ),
					             "Unexpected token" );
					if( lex_parts[0].type == LexTypes::Comma ) {
						lex_parts.remove_prefix( );
					}
					func->params.push_back(
					  daw::make_unique<ast::ASTNodeStatementFunctionParam>( ident,
						                                                      nullptr ) );
				}
				++param_count;
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) token" );
			daw_fail_if( param_count < 1 or param_count > 2,
			             "Operators are either prefix unary or infix binary.  "
			             "Incorrect number of parameters" );
			auto param_type =
			  param_count == 1 ? operator_type::Prefix : operator_type::Infix;
			unsigned const precedence = [&] {
				if( lex_parts[0].type == LexTypes::OperatorPrecedence ) {
					lex_parts.remove_prefix( );
					daw_fail_if( lex_parts[0].type != LexTypes::Integer,
					             "Expected number" );
					auto u = daw::parser::parse_unsigned_int<unsigned>(
					  daw::string_view( lex_parts.pop_front( ).part ) );
					return u;
				} else {
					return param_type == operator_type::Prefix ? 3U : 7U;
				}
			}( );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
				             "Expected identifier" );
				func->set_result_type( lex_parts[0].part );
				lex_parts.remove_prefix( );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			auto block = parse_block<LexTypes::EndOperator>( lex_parts, state );

			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOperator,
			             "Expected end of operator" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of operator" );
			func->body = std::move( block );
			if( not is_builtin ) {
				state.register_operator_def( name, param_type, precedence );
			}
			return daw::make_unique<ast::ASTNodeStatementOperator>( std::move( func ),
			                                                        precedence );
		}

		constexpr ast::ASTNodeStatementFunctionPtr
		parse_statement_function( lexer_range &lex_parts, parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket,
			             "Expected ( token" );
			auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>( name );
			// Parse Params, identifier = expression,
			while( lex_parts[0].type == LexTypes::Identifier ) {
				auto param = parse_statement_function_parameter( lex_parts, state );
				daw_fail_if( not( any_of<LexTypes::Comma, LexTypes::RightBracket>(
				               lex_parts[0].type ) ),
				             "Expected comma or right bracket after parameter" );
				if( lex_parts[0].type == LexTypes::Comma ) {
					lex_parts.remove_prefix( );
				}
				func->params.emplace_back( std::move( param ) );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) token" );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
				             "Expected identifier" );
				func->set_result_type( lex_parts.pop_front( ).part );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			auto block = parse_block<LexTypes::EndFunction>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndFunction,
			             "Expected end of function" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of function" );
			func->body = std::move( block );
			state.register_function_definition( *func );
			return func;
		}

		constexpr ast::ASTNodeStatementClassPtr
		parse_statement_class( lexer_range &lex_parts, parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			state.enter_class( name );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );

			auto result = daw::make_unique<ast::ASTNodeStatementClass>( name );
			auto functions = daw::vector<ast::ASTNodePtr>( );

			while( lex_parts[0].type != LexTypes::EndClass ) {
				switch( lex_parts[0].type ) {
				case LexTypes::Let:
					lex_parts.remove_prefix( );
					result->append_variable( parse_statement_let( lex_parts, state ) );
					break;
				case LexTypes::Function:
					lex_parts.remove_prefix( );
					result->append_function(
					  parse_statement_function( lex_parts, state ) );
					break;
				case LexTypes::Unknown:
				case LexTypes::Alias:
				case LexTypes::As:
				case LexTypes::Block:
				case LexTypes::Break:
				case LexTypes::Catch:
				case LexTypes::Class:
				case LexTypes::Comma:
				case LexTypes::Do:
				case LexTypes::Dot:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
				case LexTypes::EndFunction:
				case LexTypes::EndIf:
				case LexTypes::EndLoop:
				case LexTypes::EndOfFile:
				case LexTypes::EndOfLine:
				case LexTypes::EndOperator:
				case LexTypes::EndTry:
				case LexTypes::Equal:
				case LexTypes::False:
				case LexTypes::Finally:
				case LexTypes::For:
				case LexTypes::ForEach:
				case LexTypes::Identifier:
				case LexTypes::If:
				case LexTypes::Inf:
				case LexTypes::Integer:
				case LexTypes::LeftBracket:
				case LexTypes::LeftCurlyBracket:
				case LexTypes::LeftSquareBracket:
				case LexTypes::Loop:
				case LexTypes::NaN:
				case LexTypes::Next:
				case LexTypes::Number:
				case LexTypes::Operator:
				case LexTypes::OperatorPrecedence:
				case LexTypes::Return:
				case LexTypes::RightBracket:
				case LexTypes::RightCurlyBracket:
				case LexTypes::RightSquareBracket:
				case LexTypes::StartOfFile:
				case LexTypes::Step:
				case LexTypes::String:
				case LexTypes::Then:
				case LexTypes::To:
				case LexTypes::True:
				case LexTypes::Try:
				case LexTypes::TypeOf:
				case LexTypes::WEnd:
				case LexTypes::While:
				default:
					// Error, only Let and Functions are allowed in classes
					impl::do_error( "Only LET and FUNCTION's are allowed in CLASSes" );
				}
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndClass,
			             "Expected ENDCLASS" );

			state.exit_class( name );
			return result;
		}
		template<LexTypes LexType>
		constexpr auto parse_builtin( daw::string_view source,
		                              parser_state &state ) {
			auto lex_parts_data =
			  daw::vector( daw::basically::lexer::lex_iter( source ),
				             daw::basically::lexer::lex_iter{ } );
			auto lex_parts = lexer_range( lex_parts_data );
			lex_parts.remove_prefix( ); // Strip start of file
			if constexpr( LexType == LexTypes::Operator ) {
				daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Operator,
				             "Expected Operator type" );
				auto result = parse_statement_operator( lex_parts, state, true );
				daw_fail_if( lex_parts.front( ).type != LexTypes::EndOfFile,
				             "Expected end of file" );
				return result;
			} else {
				static_assert( LexType == LexTypes::Operator );
				not_implemented( );
			}
		}

		constexpr void register_builtin_operators( parser_state &state ) {
			state.register_operator_def( "*", operator_type::Infix, 4 );
			state.register_operator_def( "/", operator_type::Infix, 4 );
			state.register_operator_def( "%", operator_type::Infix, 4 );
			state.register_operator_def( "+", operator_type::Infix, 5 );
			state.register_operator_def( "-", operator_type::Infix, 5 );
			state.register_operator_def( "<<", operator_type::Infix, 6 );
			state.register_operator_def( ">>", operator_type::Infix, 6 );
			state.register_operator_def( "=", operator_type::Infix, 7 );
			state.register_operator_def( "<>", operator_type::Infix, 7 );
			state.register_operator_def( "<", operator_type::Infix, 7 );
			state.register_operator_def( "<=", operator_type::Infix, 7 );
			state.register_operator_def( ">", operator_type::Infix, 7 );
			state.register_operator_def( ">=", operator_type::Infix, 7 );
			state.register_operator_def( "NOT", operator_type::Infix, 8 );
			state.register_operator_def( "!", operator_type::Infix, 8 );
			state.register_operator_def( "AND", operator_type::Infix, 8 );
			state.register_operator_def( "&", operator_type::Infix, 8 );
			state.register_operator_def( "OR", operator_type::Infix, 8 );
			state.register_operator_def( "|", operator_type::Infix, 8 );
			state.register_operator_def( "XOR", operator_type::Infix, 8 );
			state.register_operator_def( "^", operator_type::Infix, 8 );
			daw::string_view cur_op = builtins::basic_operator_sv<"+rhs">;
			state.register_operator_def(
			  parse_builtin<LexTypes::Operator>( cur_op, state ) );
			cur_op = builtins::basic_operator_sv<"-rhs">;
			state.register_operator_def(
			  parse_builtin<LexTypes::Operator>( cur_op, state ) );
			cur_op = builtins::basic_operator_sv<"lhs**rhs">;
			state.register_operator_def(
			  parse_builtin<LexTypes::Operator>( cur_op, state ) );
			cur_op = builtins::basic_operator_sv<"lhs<=>rhs">;
			state.register_operator_def(
			  parse_builtin<LexTypes::Operator>( cur_op, state ) );
			cur_op = builtins::basic_operator_sv<"lhs cmp rhs">;
			state.register_operator_def(
			  parse_builtin<LexTypes::Operator>( cur_op, state ) );
		}
	} // namespace

	/// \brief Parse the lexed range
	/// \p lex_parts A contiguous collection of LexValues
	DAW_IMPL_CX
	ast::ASTNodeBlockPtr parse( lexer_range lex_parts ) {
		auto state = parser::parser_state( );
		register_builtin_operators( state );
		auto result = daw::make_unique<ast::ASTNodeBlock>( );
		while( lex_parts[0].type != LexTypes::EndOfFile ) {
			switch( lex_parts.pop_front( ).type ) {
			case LexTypes::Alias:
				result->append( parse_statement_alias( lex_parts, state ) );
				break;
			case LexTypes::Let:
				result->append( parse_statement_let( lex_parts, state ) );
				break;
			case LexTypes::Class:
				result->append( parse_statement_class( lex_parts, state ) );
				break;
			case LexTypes::Function:
				result->append( parse_statement_function( lex_parts, state ) );
				break;
			case LexTypes::Operator:
				result->append( parse_statement_operator( lex_parts, state, false ) );
				break;
			case LexTypes::StartOfFile:
			case LexTypes::EndOfLine:
				break;
			case LexTypes::Unknown:
			case LexTypes::As:
			case LexTypes::Block:
			case LexTypes::Break:
			case LexTypes::Catch:
			case LexTypes::Comma:
			case LexTypes::Do:
			case LexTypes::Dot:
			case LexTypes::Else:
			case LexTypes::ElseIf:
			case LexTypes::EndBlock:
			case LexTypes::EndClass:
			case LexTypes::EndFunction:
			case LexTypes::EndIf:
			case LexTypes::EndLoop:
			case LexTypes::EndOfFile:
			case LexTypes::EndOperator:
			case LexTypes::EndTry:
			case LexTypes::Equal:
			case LexTypes::False:
			case LexTypes::Finally:
			case LexTypes::For:
			case LexTypes::ForEach:
			case LexTypes::Identifier:
			case LexTypes::If:
			case LexTypes::Inf:
			case LexTypes::Integer:
			case LexTypes::LeftBracket:
			case LexTypes::LeftCurlyBracket:
			case LexTypes::LeftSquareBracket:
			case LexTypes::Loop:
			case LexTypes::NaN:
			case LexTypes::Next:
			case LexTypes::Number:
			case LexTypes::OperatorPrecedence:
			case LexTypes::Return:
			case LexTypes::RightBracket:
			case LexTypes::RightCurlyBracket:
			case LexTypes::RightSquareBracket:
			case LexTypes::Step:
			case LexTypes::String:
			case LexTypes::Then:
			case LexTypes::To:
			case LexTypes::True:
			case LexTypes::Try:
			case LexTypes::TypeOf:
			case LexTypes::WEnd:
			case LexTypes::While:
			default:
				// Syntax Error
				impl::do_error( "Unsupported token" );
			}
		}
		return result;
	}
} // namespace daw::basically::parser