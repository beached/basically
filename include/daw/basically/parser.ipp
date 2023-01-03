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
#include "daw/basically/ast/ast_node_expressions.h"
#include "daw/basically/ast/ast_node_function.h"
#include "daw/basically/ast/ast_node_function_call.h"
#include "daw/basically/ast/ast_node_loops.h"
#include "daw/basically/ast/ast_node_named_value.h"
#include "daw/basically/ast/ast_node_operator.h"
#include "daw/basically/ast/ast_node_statement_alias.h"
#include "daw/basically/ast/ast_node_statement_return.h"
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

		constexpr ast::ASTNodeFunctionCallPtr
		parse_function_call( lexer_range &lex_parts, parser_state &state );

		constexpr ast::ASTNodeExpressionPtr
		parse_next_expression( lexer_range &lex_parts, parser_state &state,
		                       std::vector<ast::ASTNodeExpressionPtr> &expr_stack,
		                       bool is_rhs ) {
			bool do_again = true;
			while( do_again ) {
				do_again = false;
				switch( lex_parts[0].type ) {
				case LexTypes::Identifier:
					if( lex_parts[1].type == LexTypes::LeftBracket ) {
						return parse_function_call( lex_parts, state );
					} else if( auto op = state.find_op( lex_parts[0].part,
					                                    expr_stack.empty( ) or is_rhs
					                                      ? operator_type::Prefix
					                                      : operator_type::Infix );
					           op ) {

						if( op->type == operator_type::Prefix ) {
							lex_parts.remove_prefix( );
							return daw::make_unique<ast::ASTNodeExpressionOp>(
							  op->name, op->precedence,
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
						}
						daw_fail_if( expr_stack.empty( ),
						             "Infix operator without preceding expression" );
						lex_parts.remove_prefix( );
						if( expr_stack.back( )->expression_type( ) ==
						    ast::ASTNodeExpressionType::Value ) {
							auto lhs = std::move( expr_stack.back( ) );
							expr_stack.pop_back( );
							return daw::make_unique<ast::ASTNodeExpressionOp>(
							  op->name, op->precedence, std::move( lhs ),
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
						}
						if( expr_stack.back( )->precedence( ) >= op->precedence ) {
							auto tmp = ast::ASTNodeExpressionOpPtr(
							  static_cast<ast::ASTNodeExpressionOp *>(
							    expr_stack.back( ).release( ) ) );
							expr_stack.pop_back( );
							tmp->right = daw::make_unique<ast::ASTNodeExpressionOp>(
							  op->name, op->precedence, std::move( tmp->right ),
							  parse_next_expression( lex_parts, state, expr_stack, true ) );
							return tmp;
						}
						auto lhs = ast::ASTNodeExpressionOpPtr(
						  static_cast<ast::ASTNodeExpressionOp *>(
						    expr_stack.back( ).release( ) ) );
						expr_stack.pop_back( );
						return daw::make_unique<ast::ASTNodeExpressionOp>(
						  op->name, op->precedence, std::move( lhs ),
						  parse_next_expression( lex_parts, state, expr_stack, true ) );
					}
					{
						auto p = lex_parts[0].part;
						auto const is_all_symbol = [&]( daw::string_view haystack ) {
							auto pos = haystack.find_first_not_of_if( lexer::is_symbol_char );
							return pos == daw::string_view::npos;
						}( p );
						if( not is_all_symbol ) {
							// it's either all symbol or none
							return daw::make_unique<ast::ASTNodeNamedValue>(
							  lex_parts.pop_front( ).part );
						}
						bool found = false;
						while( not p.empty( ) ) {
							p.remove_suffix( );
							if( state.find_op( p ) ) {
								auto const sz = lex_parts[0].part.size( ) - p.size( );
								lex_parts.add_prefix( );
								lex_parts[0] = LexValue{ LexTypes::Identifier, p };
								lex_parts[1].part.remove_prefix( sz );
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
					return daw::make_unique<ast::ASTNodeValueString>(
					  lex_parts.pop_front( ).part, ast::IsConstant::Yes );
				case LexTypes::Integer: {
					// Integer Literal
					// Fits into uint64 for parsing
					constexpr daw::string_view max_uint64_str = "18446744073709551615";
					auto const num_str = lex_parts.pop_front( ).part;
					if( num_str.size( ) < max_uint64_str.size( ) or
					    ( num_str.size( ) == max_uint64_str.size( ) and
					      num_str <= max_uint64_str ) ) {
						auto const u =
						  daw::parser::parse_unsigned_int<std::uint64_t>( num_str );
						if( u <= 4294967295 ) {
							return daw::make_unique<ast::ASTNodeValueUInt32>(
							  static_cast<std::uint32_t>( u ), ast::IsConstant::Yes );
						}
						return daw::make_unique<ast::ASTNodeValueUInt64>(
						  u, ast::IsConstant::Yes );
					}
					auto const u =
					  daw::parser::parse_unsigned_int<daw::uint128_t>( num_str );
					return daw::make_unique<ast::ASTNodeValueUInt128>(
					  u, ast::IsConstant::Yes );
				}
				case LexTypes::Number:
					return daw::make_unique<ast::ASTNodeValueFloat>(
					  details::parse_float( lex_parts.pop_front( ).part ),
					  ast::IsConstant::Yes );
				case LexTypes::NaN:
					lex_parts.remove_prefix( );
					return daw::make_unique<ast::ASTNodeValueFloat>(
					  std::numeric_limits<double>::quiet_NaN( ), ast::IsConstant::Yes );
				case LexTypes::Inf:
					lex_parts.remove_prefix( );
					return daw::make_unique<ast::ASTNodeValueFloat>(
					  std::numeric_limits<double>::infinity( ), ast::IsConstant::Yes );
				case LexTypes::True:
					lex_parts.remove_prefix( );
					return daw::make_unique<ast::ASTNodeValueBoolean>(
					  true, ast::IsConstant::Yes );
				case LexTypes::False:
					lex_parts.remove_prefix( );
					return daw::make_unique<ast::ASTNodeValueBoolean>(
					  false, ast::IsConstant::Yes );
				case LexTypes::LeftCurlyBracket:
					not_implemented( );
				default:
					impl::do_error( "Unexpected token" );
				}
			}
			impl::do_error( "How did I get here" );
		}

		constexpr ast::ASTNodeFunctionCallPtr
		parse_function_call( lexer_range &lex_parts, parser_state &state ) {

			auto name = lex_parts.pop_front( ).part;
			auto result = daw::make_unique<ast::ASTNodeFunctionCall>( name );
			lex_parts.remove_prefix( ); // (
			while( not any_of<LexTypes::RightBracket, LexTypes::EndOfLine,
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
			return result;
		}

		template<LexTypes... LastItems>
		constexpr ast::ASTNodeExpressionPtr
		parse_expression( lexer_range &lex_parts, parser_state &state ) {
			auto expr_stack = std::vector<ast::ASTNodeExpressionPtr>( );
			while( ( ( lex_parts[0].type != LastItems ) and ... ) ) {
				expr_stack.emplace_back(
				  parse_next_expression( lex_parts, state, expr_stack, false ) );
			}
			daw_fail_if( expr_stack.size( ) != 1, "Unexpected expression stack" );
			return std::move( expr_stack.back( ) );
		}

		constexpr ast::ASTNodeLetPtr parse_let_statement( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto ident = lex_parts.pop_front( ).part;
			return daw::make_unique<ast::ASTNodeLet>(
			  ident, parse_expression( lex_parts, state ) );
		}

		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_block( lexer_range &lex_parts, parser_state &state );

		[[nodiscard]] constexpr ast::ASTNodeLoopDoWhilePtr
		parse_loop_do_while( lexer_range &lex_parts, parser_state &state ) {
			auto dw_loop = daw::make_unique<ast::ASTNodeLoopDoWhile>( );
			dw_loop->loop_body = parse_block<LexTypes::While>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::While,
			             "Expected WHILE statement" );
			daw_fail_if( lex_parts.pop_front( ).type == LexTypes::EndOfLine,
			             "Expected end of line" );
			dw_loop->exit_condition =
			  parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			return dw_loop;
		}

		[[nodiscard]] constexpr ast::ASTNodeLoopForPtr
		parse_loop_for( lexer_range &lex_parts, parser_state &state ) {
			return { };
		}

		[[nodiscard]] constexpr ast::ASTNodeLoopForEachPtr
		parse_loop_for_each( lexer_range &lex_parts, parser_state &state ) {
			return { };
		}

		[[nodiscard]] constexpr ast::ASTNodeLoopForEachPtr
		parse_loop_while_wend( lexer_range &lex_parts, parser_state &state ) {
			return { };
		}

		template<LexTypes... EndOfBlock>
		[[nodiscard]] constexpr ast::ASTNodeBlockPtr
		parse_block( lexer_range &lex_parts, parser_state &state ) {
			auto block = daw::make_unique<ast::ASTNodeBlock>( );
			while( ( ( lex_parts[0].type != EndOfBlock ) and ... ) and
			       lex_parts[0].type != LexTypes::EndOfFile ) {
				switch( lex_parts[0].type ) {
				case LexTypes::Identifier:
					block->append(
					  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) );
					break;
				case LexTypes::Do: {
					// DO ... WHILE expression
					lex_parts.remove_prefix( );
					block->append( parse_loop_do_while( lex_parts, state ) );
					break;
				}
				case LexTypes::For:
					// For identifier {AS Type} = init_value TO last_value_inclusive {STEP
					// count_by = 1} ... NEXT
					lex_parts.remove_prefix( );
					block->append( parse_loop_for( lex_parts, state ) );
					break;
				case LexTypes::ForEach:
					// ForEach item_name IN list_of_things ... NEXT
					lex_parts.remove_prefix( );
					block->append( parse_loop_for_each( lex_parts, state ) );
					break;
				case LexTypes::If:
					// If expression THEN ... {ELSEIF expression THEN}... {ELSE}...ENDIF
					not_implemented( );
					break;
				case LexTypes::Let:
					lex_parts.remove_prefix( );
					block->append( parse_let_statement( lex_parts, state ) );
					break;
				case LexTypes::Return:
					lex_parts.remove_prefix( );
					block->append( daw::make_unique<ast::ASTNodeStatementReturn>(
					  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) ) );
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
					             "Expected end of line" );
					break;
				case LexTypes::Try:
					// Try ... {CATCH|CATCH identifier}...FINALLY...ENDTRY
					not_implemented( );
					break;
				case LexTypes::While:
					// While expression ... WEND
					lex_parts.remove_prefix( );
					block->append( parse_loop_while_wend( lex_parts, state ) );
					break;
				default:
					impl::do_error( "Unexpected token" );
				}
			}
			return block;
		}

		constexpr ast::ASTNodeOperatorPtr parse_operator( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket,
			             "Expected ( token" );
			auto func = daw::make_unique<ast::ASTNodeFunctionUser>( name );
			// For prefix operators, they are only unary
			// For infix operators, they are only binary
			// Parse Params, identifier = expression,
			int param_count = 0;
			while( lex_parts[0].type == LexTypes::Identifier ) {
				auto ident = lex_parts.pop_front( ).part;
				daw_fail_if( lex_parts[0].type != LexTypes::Equal, "Expected = token" );
				func->append_param( ident, parse_expression( lex_parts, state ) );
				++param_count;
			}
			daw_fail_if( param_count < 1 or param_count > 2,
			             "Operators are either prefix unary or infix binary.  "
			             "Incorrect number of parameters" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) token" );
			auto param_type =
			  param_count == 1 ? operator_type::Prefix : operator_type::Infix;
			unsigned const precedence = [&] {
				if( lex_parts[0].type == LexTypes::OperatorPrecedence ) {
					lex_parts.remove_prefix( );
					daw_fail_if( lex_parts[0].type != LexTypes::Number,
					             "Expected number" );
					auto u =
					  daw::parser::parse_unsigned_int<unsigned>( lex_parts[0].part );
					lex_parts.remove_prefix( );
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
			state.op_register( name, param_type, precedence );
			return daw::make_unique<ast::ASTNodeOperator>( std::move( func ),
			                                               precedence );
		}

		constexpr ast::ASTNodeFunctionPtr parse_function( lexer_range &lex_parts,
		                                                  parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::LeftBracket,
			             "Expected ( token" );
			auto func = daw::make_unique<ast::ASTNodeFunctionUser>( name );
			// Parse Params, identifier = expression,
			while( lex_parts[0].type == LexTypes::Identifier ) {
				auto ident = lex_parts.pop_front( ).part;
				if( lex_parts[0].type == LexTypes::Equal ) {
					daw_fail_if( lex_parts.pop_front( ).type != LexTypes::Equal,
					             "Expected = token" );
					func->append_param( ident, parse_expression( lex_parts, state ) );
				} else {
					daw_fail_if( ( not any_of<LexTypes::RightBracket, LexTypes::Comma>(
					               lex_parts[0].type ) ),
					             "Unexpected token" );
					if( lex_parts[0].type == LexTypes::Comma ) {
						lex_parts.remove_prefix( );
					}
					func->append_param( ident, nullptr );
				}
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::RightBracket,
			             "Expected ) token" );
			if( lex_parts[0].type == LexTypes::As ) {
				lex_parts.remove_prefix( );
				daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
				             "Expected identifier" );
				func->set_result_type( lex_parts[0].part );
				lex_parts.remove_prefix( );
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			auto block = parse_block<LexTypes::EndFunction>( lex_parts, state );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndFunction,
			             "Expected end of function" );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of function" );
			func->body = std::move( block );
			return func;
		}

		constexpr ast::ASTNodePtr parse_alias_statement( lexer_range &lex_parts,
		                                                 parser_state &state ) {
			// ALIAS identifier = type
			daw_fail_if( lex_parts.size( ) < 4, "Insufficient tokens" );
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			daw_fail_if( lex_parts[1].type != LexTypes::Equal, "Expected = token" );
			daw_fail_if( lex_parts[2].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts[0].part;
			auto aliased_to = lex_parts[2].part;
			lex_parts.remove_prefix( 3 );
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );
			return daw::make_unique<ast::ASTNodeStatementAlias>( name, aliased_to );
		}

		constexpr ast::ASTNodeClassPtr parse_class( lexer_range &lex_parts,
		                                            parser_state &state ) {
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             "Expected identifier" );
			auto name = lex_parts.pop_front( ).part;
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndOfLine,
			             "Expected end of line" );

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
					impl::do_error( "Only LET and FUNCTION's are allowed in CLASSes" );
				}
			}
			daw_fail_if( lex_parts.pop_front( ).type != LexTypes::EndClass,
			             "Expected ENDCLASS" );
			return result;
		}

		constexpr void register_builtin_operators( parser_state &state ) {
			state.op_register( "+", operator_type::Prefix, 1 );
			state.op_register( "-", operator_type::Prefix, 1 );
			state.op_register( "**", operator_type::Infix, 3 );
			state.op_register( "*", operator_type::Infix, 4 );
			state.op_register( "/", operator_type::Infix, 4 );
			state.op_register( "%", operator_type::Infix, 4 );
			state.op_register( "+", operator_type::Infix, 5 );
			state.op_register( "-", operator_type::Infix, 5 );
			state.op_register( "<<", operator_type::Infix, 6 );
			state.op_register( ">>", operator_type::Infix, 6 );
			state.op_register( "=", operator_type::Infix, 7 );
			state.op_register( "<>", operator_type::Infix, 7 );
			state.op_register( "<", operator_type::Infix, 7 );
			state.op_register( "<=", operator_type::Infix, 7 );
			state.op_register( ">", operator_type::Infix, 7 );
			state.op_register( ">=", operator_type::Infix, 7 );
			state.op_register( "NOT", operator_type::Infix, 8 );
			state.op_register( "!", operator_type::Infix, 8 );
			state.op_register( "AND", operator_type::Infix, 8 );
			state.op_register( "&", operator_type::Infix, 8 );
			state.op_register( "OR", operator_type::Infix, 8 );
			state.op_register( "|", operator_type::Infix, 8 );
			state.op_register( "XOR", operator_type::Infix, 8 );
			state.op_register( "^", operator_type::Infix, 8 );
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
				result->append( parse_alias_statement( lex_parts, state ) );
				break;
			case LexTypes::Let:
				result->append( parse_let_statement( lex_parts, state ) );
				break;
			case LexTypes::Class:
				result->append( parse_class( lex_parts, state ) );
				break;
			case LexTypes::Function:
				result->append( parse_function( lex_parts, state ) );
				break;
			case LexTypes::Operator:
				result->append( parse_operator( lex_parts, state ) );
				break;
			case LexTypes::StartOfFile:
			case LexTypes::EndOfLine:
				break;
			default:
				// Syntax Error
				impl::do_error( "Unsupported token" );
			}
		}
		return result;
	}
} // namespace daw::basically::parser