// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "parser_internal.h"

namespace daw::basically::parser::detail {
	/// ( of T{, U...} ) in a declaration: the names of its types.  Empty when
	/// it is not next
	/// ( of T, N AS Int64 CONST ).  numbers gets those that are numbers
	[[nodiscard]] std::vector<std::string>
	parse_type_names( lexer_range &lex_parts, parser_state &state,
	                  std::vector<std::string> &numbers, std::string *pack ) {
		auto result = std::vector<std::string>( );
		if( not starts_type_arguments( lex_parts ) ) {
			return result;
		}
		lex_parts.remove_prefix( );
		skip_newlines( lex_parts );
		lex_parts.remove_prefix( );
		do {
			skip_newlines( lex_parts );
			daw_fail_if( pack and not pack->empty( ),
			             "A ...pack is the last name in ( of ... )" );
			bool const is_pack = accept_ellipsis( lex_parts );
			daw_fail_if( is_pack and not pack,
			             "Only a CLASS can have a pack of types, ( of ...Ts )" );
			result.emplace_back(
			  expect_identifier( lex_parts, "Expected a name for a type after of" ) );
			state.add_local( result.back( ) );
			state.type_names.insert( result.back( ) );
			if( is_pack ) {
				*pack = result.back( );
			}
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::As ) ) {
				skip_newlines( lex_parts );
				auto const type = qualified_name(
				  lex_parts,
				  state,
				  expect_identifier( lex_parts,
					                   "Expected Int64 after AS in ( of ... )" ) );
				skip_newlines( lex_parts );
				daw_fail_if( type != "Int64" or
				               not accept( lex_parts, LexTypes::Const ),
				             "A number in ( of ... ) is written " + result.back( ) +
				               " as Int64 const" );
				numbers.push_back( result.back( ) );
				skip_newlines( lex_parts );
			}
		} while( accept( lex_parts, LexTypes::Comma ) );
		expect( lex_parts,
		        LexTypes::RightBracket,
		        "Expected , or ) after a type's name in ( of ... )" );
		return result;
	}
	/// ( {{READONLY} ident {AS Type} {MUTABLE} {= default}{, ...}} )
	[[nodiscard]] daw::vector<ast::ASTNodeStatementFunctionParamPtr>
	parse_parameters( lexer_range &lex_parts, parser_state &state,
	                  bool allow_by_value ) {
		// ( parameters ), or |parameters| of a short lambda
		bool const in_bars = is_bar( lex_parts[0] );
		if( in_bars ) {
			// || has no parameters
			if( lex_parts[0].part.starts_with( "||" ) ) {
				consume_symbols( lex_parts, 2 );
				return daw::vector<ast::ASTNodeStatementFunctionParamPtr>( );
			}
			consume_symbols( lex_parts, 1 );
		} else {
			expect(
			  lex_parts, LexTypes::LeftBracket, "Expected ( before parameters" );
		}
		auto const in_brackets = bracket_scope( state );
		auto params = daw::vector<ast::ASTNodeStatementFunctionParamPtr>( );
		skip_newlines( lex_parts );
		auto const accept_end = [&] {
			if( not in_bars ) {
				return accept( lex_parts, LexTypes::RightBracket );
			}
			if( not is_bar( lex_parts[0] ) ) {
				return false;
			}
			consume_symbols( lex_parts, 1 );
			return true;
		};
		if( accept_end( ) ) {
			return params;
		}
		while( true ) {
			skip_newlines( lex_parts );
			auto const param_line = lex_parts[0].line;
			bool const is_readonly = accept( lex_parts, LexTypes::ReadOnly );
			// ...name is a pack: the rest of the arguments
			bool const is_pack = lex_parts.size( ) > 3 and
			                     lex_parts[0].type == LexTypes::Dot and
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
			param->is_readonly = is_readonly;
			skip_newlines( lex_parts );
			if( accept( lex_parts, LexTypes::As ) ) {
				skip_newlines( lex_parts );
				param->type = parse_type( lex_parts, state );
				skip_newlines( lex_parts );
			}
			if( accept( lex_parts, LexTypes::Mutable ) ) {
				daw_fail_if( is_readonly, "A READONLY parameter cannot be MUTABLE" );
				param->is_mutable = true;
				skip_newlines( lex_parts );
			}
			if( is_word( lex_parts[0], "BYVALUE" ) ) {
				daw_fail_if( not allow_by_value,
				             "BYVALUE is only allowed on EXPORT FUNCTION or DECLARE "
				             "FUNCTION LIB parameters" );
				daw_fail_if( param->is_mutable,
				             "A BYVALUE parameter cannot be MUTABLE" );
				lex_parts.remove_prefix( );
				param->by_value = true;
				skip_newlines( lex_parts );
			}
			if( accept( lex_parts, LexTypes::Const ) ) {
				param->is_const = true;
				skip_newlines( lex_parts );
			}
			param->is_type = param->type and param->type->identifier == "Type" and
			                 param->type->rank == 0 and
			                 param->type->extent_exprs.empty( );
			if( param->is_type ) {
				state.type_names.insert( param->name );
			}
			daw_fail_if( param->is_type and
			               ( param->is_mutable or is_pack or not param->is_const ),
			             "The parameter " + param->name +
			               " is a type, so it must be CONST: " + param->name +
			               " as Type const" );
			daw_fail_if( param->is_type and lex_parts[0].type == LexTypes::Equal,
			             "The Type parameter " + param->name +
			               " cannot have a default value" );
			daw_fail_if( param->is_const and
			               ( param->is_mutable or is_pack or not param->type ),
			             "The CONST parameter " + param->name +
			               " needs a type, and cannot be MUTABLE or a pack" );
			if( accept( lex_parts, LexTypes::Equal ) ) {
				skip_newlines( lex_parts );
				// In |x = 1| the | ends the parameters, so a bitwise or is bracketed
				param->default_value =
				  in_bars ? parse_binary( lex_parts, state, bitwise_or_precedence - 1 )
				          : parse_expression<LexTypes::Comma,
				                             LexTypes::RightBracket,
				                             LexTypes::EndOfLine>( lex_parts, state );
				skip_newlines( lex_parts );
			}
			daw_fail_if( is_pack and param->is_mutable,
			             "The pack " + param->name + " cannot be MUTABLE" );
			daw_fail_if(
			  is_pack and param->default_value,
			  "The pack " + param->name +
			    " cannot have a default value; with no arguments it is empty" );
			params.push_back( std::move( param ) );
			if( accept( lex_parts, LexTypes::Comma ) ) {
				daw_fail_if( is_pack,
				             "The pack " + params.back( )->name +
				               " must be the last parameter" );
				continue;
			}
			daw_fail_if( not accept_end( ),
			             in_bars ? "Expected , or | after parameter"
			                     : "Expected , or ) after parameter" );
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
	[[nodiscard]] bool is_macro_keyword( LexValue const &token ) {
		return token.type == LexTypes::Function and
		       to_upper_ascii( token.part ) == "MACRO";
	}
	[[nodiscard]] std::string tokens_text( lexer_range const &before,
	                                       lexer_range const &after ) {
		auto const count = before.size( ) - after.size( );
		std::string text;
		LexValue const *prev = nullptr;
		for( std::size_t i = 0; i < count; ++i ) {
			auto const &tok = before[i];
			if( tok.type == LexTypes::EndOfLine ) {
				continue;
			}
			if( prev ) {
				if( tok.line != prev->line or
				    tok.column > prev->column + prev->part.size( ) ) {
					text.push_back( ' ' );
				}
			}
			text += tok.part;
			prev = &tok;
			if( tok.type == LexTypes::InterpolatedString ) {
				// Its text has all of it, so skip what it was expanded to
				for( std::size_t depth = 1; depth > 0; ) {
					auto const type = before[++i].type;
					if( type == LexTypes::InterpolatedString ) {
						++depth;
					} else if( type == LexTypes::InterpolationEnd ) {
						--depth;
					}
				}
			}
		}
		return text;
	}
	void parse_contracts( lexer_range &lex_parts, parser_state &state,
	                      ast::ASTNodeStatementFunctionUser &func ) {
		while( true ) {
			skip_newlines( lex_parts );
			bool const post = is_word( lex_parts[0], "POST" );
			if( ( not post and not is_word( lex_parts[0], "PRE" ) ) or
			    lex_parts[1].type != LexTypes::LeftBracket ) {
				break;
			}
			daw_fail_if( state.in_point or state.in_block,
			             "Pre and Post in a CUSTOMIZABLE CLASS or a CUSTOMIZE block "
			             "are not supported yet" );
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
				condition = parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
				  lex_parts, state );
				cond_text = tokens_text( before_cond, lex_parts );
				locate( condition, line, state );
				if( accept( lex_parts, LexTypes::Comma ) ) {
					skip_newlines( lex_parts );
					message = parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
					  lex_parts, state );
					locate( message, line, state );
					while( accept( lex_parts, LexTypes::Comma ) ) {
						skip_newlines( lex_parts );
						auto arg =
						  parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
						    lex_parts, state );
						locate( arg, line, state );
						message_args.push_back( std::move( arg ) );
					}
				}
				expect( lex_parts,
				        LexTypes::RightBracket,
				        "Expected ) after contract condition" );
			}
			expect_end_of_statement( lex_parts );
			func.contracts.push_back( { std::move( condition ),
			                            post,
			                            std::move( message ),
			                            std::move( message_args ),
			                            std::move( cond_text ) } );
		}
	}
	void parse_function_body( lexer_range &lex_parts, parser_state &state,
	                          ast::ASTNodeStatementFunctionUser &func,
	                          bool is_macro ) {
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
	/// The body of a lambda written on one line
	static void
	parse_lambda_expression( lexer_range &lex_parts, parser_state &state,
	                         ast::ASTNodeStatementFunctionUser &func ) {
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
			statement =
			  daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
			    std::move( lhs ), std::move( rhs ) );
		} else {
			statement =
			  daw::make_unique<ast::ASTNodeStatementReturn>( parse_binary_rest(
			    lex_parts, state, std::move( lhs ), max_precedence ) );
		}
		statement->line = body_line;
		statement->file = state.file;
		func.body = daw::make_unique<ast::ASTNodeBlock>( );
		func.body->append( std::move( statement ) );
		func.end_line = body_line;
	}
	/// |params| expression, the short form of the one line FUNCTION, or
	/// FUNCTION( params ) {AS Type} expression, or FUNCTION( params ) {AS
	/// Type} at the end of a line, then a body and ENDFUNCTION.  In the one
	/// line form, target = value assigns, as a statement does, and anything
	/// else is the result
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_lambda( lexer_range &lex_parts, parser_state &state, bool is_unsafe ) {
		auto const scope_of_locals = locals_scope( state );
		auto const scope_of_unused = unused_scope( state, lex_parts );
		auto const line = lex_parts[0].line;
		bool const is_short = is_bar( lex_parts[0] );
		bool const is_macro = is_macro_keyword( lex_parts[0] );
		if( not is_short ) {
			expect( lex_parts, LexTypes::Function, "Expected FUNCTION" );
		}
		auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>( "()" );
		locate( func, line, state );
		func->is_unsafe = is_unsafe;
		func->is_macro = is_macro;
		func->params = parse_parameters( lex_parts, state );
		if( is_short ) {
			daw_fail_if(
			  lex_parts[0].type == LexTypes::EndOfLine,
			  "The expression of a |x| lambda is on the same line.  A longer one is "
			  "FUNCTION( x ) ... ENDFUNCTION" );
			parse_lambda_expression( lex_parts, state, *func );
		} else {
			if( accept( lex_parts, LexTypes::As ) ) {
				func->set_result_type( parse_type( lex_parts, state ) );
			}
			if( lex_parts[0].type == LexTypes::EndOfLine ) {
				lex_parts.remove_prefix( );
				parse_function_body( lex_parts, state, *func, is_macro );
			} else {
				parse_lambda_expression( lex_parts, state, *func );
			}
		}
		auto result =
		  daw::make_unique<ast::ASTNodeExpressionLambda>( std::move( func ) );
		locate( result, line, state );
		return result;
	}
	/// name( params ) {AS Type} ... ENDFUNCTION.  FUNCTION has been consumed
	/// {WHERE expression} at the end of a declaration.  WHERE is only a keyword
	/// there, so it can be a name elsewhere
	void parse_where( lexer_range &lex_parts, parser_state &state,
	                  ast::ASTNodeExpressionPtr &where ) {
		if( not is_word( lex_parts[0], "WHERE" ) ) {
			return;
		}
		auto const line = lex_parts[0].line;
		lex_parts.remove_prefix( );
		where = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
		locate( where, line, state );
	}
	/// {FROM name, ...} after a result type: what a view result views.  FROM is
	/// only a keyword there, so it can be a name elsewhere
	void parse_view_from( lexer_range &lex_parts,
	                      std::vector<std::string> &view_from ) {
		if( not is_word( lex_parts[0], "FROM" ) ) {
			return;
		}
		lex_parts.remove_prefix( );
		do {
			view_from.push_back( expect_identifier(
			  lex_parts, "Expected a parameter or member name after FROM" ) );
		} while( accept( lex_parts, LexTypes::Comma ) );
	}
	/// Whether what follows a FUNCTION's or MACRO's declaration in a CUSTOMIZABLE
	/// CLASS is its body.  It is not when another member, or the end of the
	/// class, comes before an ENDFUNCTION or ENDMACRO
	static bool has_body( lexer_range const &lex_parts ) {
		bool at_start = true;
		for( std::size_t n = 0; n < lex_parts.size( ); ++n ) {
			auto const type = lex_parts[n].type;
			if( type == LexTypes::EndFunction ) {
				return true;
			}
			if( type == LexTypes::EndClass or type == LexTypes::EndOfFile ) {
				return false;
			}
			if( type == LexTypes::Function and n + 1 < lex_parts.size( ) and
			    lex_parts[n + 1].type == LexTypes::Identifier ) {
				return false;
			}
			if( at_start and type == LexTypes::Operator ) {
				return false;
			}
			at_start = type == LexTypes::EndOfLine;
		}
		return false;
	}
	[[nodiscard]] ast::ASTNodeStatementFunctionUserPtr
	parse_statement_function( lexer_range &lex_parts, parser_state &state,
	                          ast::Access access, bool is_unsafe, bool is_macro,
	                          bool is_exported ) {
		auto const scope_of_locals = locals_scope( state );
		auto const scope_of_unused = unused_scope( state, lex_parts );
		auto const line = lex_parts[0].line;
		auto func = daw::make_unique<ast::ASTNodeStatementFunctionUser>(
		  expect_identifier( lex_parts, "Expected function name" ) );
		locate( func, line, state );
		func->access = access;
		func->is_macro = is_macro;
		func->is_unsafe = is_unsafe;
		func->is_exported = is_exported;
		if( is_exported and accept( lex_parts, LexTypes::Alias ) ) {
			func->export_name =
			  expect_string( lex_parts, "Expected C symbol name after ALIAS" );
		}
		func->type_params =
		  parse_type_names( lex_parts, state, func->number_params );
		func->params = parse_parameters( lex_parts, state, is_exported );
		if( accept( lex_parts, LexTypes::As ) ) {
			func->set_result_type( parse_type( lex_parts, state ) );
			parse_view_from( lex_parts, func->view_from );
		}
		parse_where( lex_parts, state, func->where );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line after FUNCTION declaration" );
		if( state.in_point and not has_body( lex_parts ) ) {
			func->is_required = true;
			func->body = daw::make_unique<ast::ASTNodeBlock>( );
			func->end_line = line;
			// Its parameters have no body to be used in
			state.unchecked_locals.resize( scope_of_unused.first_local );
		} else {
			parse_function_body( lex_parts, state, *func, is_macro );
			expect_end_of_statement( lex_parts );
		}
		state.register_function_definition( *func );
		return func;
	}
	/// The name of an operator being declared: a symbol such as + or <=>, a
	/// word such as CONCAT, [] and []=, or () for a call
	[[nodiscard]] std::string parse_operator_name( lexer_range &lex_parts ) {
		if( lex_parts[0].type == LexTypes::LeftBracket and
		    lex_parts[1].type == LexTypes::RightBracket ) {
			// OPERATOR ()( params ): an object of the class can be called
			lex_parts.remove_prefix( 2 );
			return "()";
		}
		if( accept( lex_parts, LexTypes::LeftSquareBracket ) ) {
			expect( lex_parts,
			        LexTypes::RightSquareBracket,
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
		daw_fail_if( lex_parts[0].type == LexTypes::InterpolatedString or
		               ( lex_parts[0].type == LexTypes::Identifier and
		                 lex_parts[0].part.find( '$' ) != std::string::npos ),
		             "An OPERATOR cannot have a $ in its name, as $ starts an "
		             "interpolated string, $\"...\"" );
		return canonical_operator_name(
		  expect_identifier( lex_parts, "Expected operator name" ) );
	}
	/// name( params ) {PRECEDENCE N} {AS Type} ... ENDOPERATOR.  OPERATOR has
	/// been consumed.  Builtin operators are registered by the caller, with
	/// their definition
	[[nodiscard]] ast::ASTNodeStatementOperatorPtr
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
			daw_fail_if(
			  not in_class,
			  "OPERATOR AS is declared in a CLASS, and converts it to another "
			  "type.  Conversions to a CLASS are its constructors" );
			daw_fail_if(
			  lex_parts[0].type == LexTypes::LeftBracket,
			  "OPERATOR AS takes no parameters: OPERATOR AS Type converts self to "
			  "Type.  Conversions to a CLASS are its constructors" );
			func->set_result_type( parse_type( lex_parts, state ) );
			expect( lex_parts,
			        LexTypes::EndOfLine,
			        "Expected end of line after OPERATOR AS Type" );
			parse_contracts( lex_parts, state, *func );
			func->body = parse_body<LexTypes::EndOperator>( lex_parts, state );
			func->end_line = lex_parts[0].line;
			expect( lex_parts, LexTypes::EndOperator, "Expected ENDOPERATOR" );
			expect_end_of_statement( lex_parts );
			return daw::make_unique<ast::ASTNodeStatementOperator>( std::move( func ),
			                                                        max_precedence );
		}
		func->type_params =
		  parse_type_names( lex_parts, state, func->number_params );
		func->params = parse_parameters( lex_parts, state );
		auto const param_count = func->params.size( );
		bool const is_index = name == "[]" or name == "[]=";
		bool const is_call = name == "()";
		if( is_call ) {
			daw_fail_if( not in_class,
			             "OPERATOR () is declared in a CLASS, so that its objects "
			             "can be called" );
		} else if( is_index ) {
			daw_fail_if( not in_class,
			             "The index operators [] and []= are declared in a CLASS" );
			daw_fail_if( name == "[]" and param_count < 1,
			             "The [] operator needs at least one index parameter" );
			daw_fail_if( name == "[]=" and param_count < 2,
			             "The []= operator needs index parameters and a value" );
		} else {
			daw_fail_if(
			  in_class,
			  "Only the index operators [] and []=, OPERATOR () and OPERATOR AS "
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
				daw_fail_if( is_index or is_call,
				             "Index and call operators do not have a precedence" );
				daw_fail_if( lex_parts[0].type != LexTypes::Integer,
				             "Expected a number after PRECEDENCE" );
				auto digits = daw::string_view( lex_parts[0].part );
				daw_fail_if( split_numeric_suffix( digits ) != NumericSuffix::None,
				             "The number after PRECEDENCE cannot have a suffix" );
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
		// Here, so that a mistake is reported at the declaration
		if( not is_builtin and not is_index and not is_call ) {
			state.register_operator_def( name, op_type, precedence );
		}
		daw_fail_if(
		  not is_builtin and op_type == operator_type::Prefix and
		    name.starts_with( '|' ),
		  "A prefix operator cannot start with |, which starts a |x| lambda" );
		if( accept( lex_parts, LexTypes::As ) ) {
			func->set_result_type( parse_type( lex_parts, state ) );
			parse_view_from( lex_parts, func->view_from );
		}
		parse_where( lex_parts, state, func->where );
		daw_fail_if( func->where and is_index,
		             "OPERATOR [] and OPERATOR []= cannot have a WHERE" );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line after OPERATOR declaration" );
		parse_contracts( lex_parts, state, *func );
		func->body = parse_body<LexTypes::EndOperator>( lex_parts, state );
		func->end_line = lex_parts[0].line;
		expect( lex_parts, LexTypes::EndOperator, "Expected ENDOPERATOR" );
		expect_end_of_statement( lex_parts );
		return daw::make_unique<ast::ASTNodeStatementOperator>( std::move( func ),
		                                                        precedence );
	}
	/// ENUM name {AS Type}, then a line for each value, name {= number}, and
	// Parses zero or more @expr annotations before a declaration.  Multiple
	// annotations may appear on the same line (with optional \ continuation)
	// or stacked on preceding lines.
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionPtr>
	parse_annotations( lexer_range &lex_parts, parser_state &state ) {
		auto result = daw::vector<ast::ASTNodeExpressionPtr>( );
		while( true ) {
			if( lex_parts[0].type == LexTypes::At ) {
				auto const line = lex_parts[0].line;
				lex_parts.remove_prefix( );
				auto expr = parse_binary( lex_parts, state, max_precedence );
				locate( expr, line, state );
				result.push_back( std::move( expr ) );
				continue;
			}
			if( not result.empty( ) and lex_parts[0].type == LexTypes::EndOfLine ) {
				lex_parts.remove_prefix( );
				continue;
			}
			break;
		}
		return result;
	}
	/// ENDENUM.  ENUM has been consumed
	[[nodiscard]] ast::ASTNodeStatementEnumPtr
	parse_statement_enum( lexer_range &lex_parts, parser_state &state ) {
		auto const enum_name = std::string(
		  expect_identifier( lex_parts, "Expected a name after ENUM" ) );
		auto result = daw::make_unique<ast::ASTNodeStatementEnum>( enum_name );
		if( accept( lex_parts, LexTypes::As ) ) {
			result->underlying = std::string( expect_identifier(
			  lex_parts,
			  "Expected an integer type after AS in an ENUM, e.g. as UInt8" ) );
		}
		expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after ENUM" );
		while( not accept( lex_parts, LexTypes::EndEnum ) ) {
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			auto annotations = parse_annotations( lex_parts, state );
			daw_fail_if(
			  not annotations.empty( ) and
			    ( lex_parts[0].type == LexTypes::EndEnum or
			      lex_parts[0].type == LexTypes::EndOfFile ),
			  "An @annotation in an ENUM must be followed by an enum value" );
			auto value = ast::enumerator{ };
			value.line = lex_parts[0].line;
			value.annotations = std::move( annotations );
			daw_fail_if( lex_parts[0].type != LexTypes::Identifier,
			             std::format( "Expected endenum, or the name of a value of "
			                          "ENUM {}, which cannot be a keyword",
			                          enum_name ) );
			value.name = std::string( lex_parts.pop_front( ).part );
			if( accept( lex_parts, LexTypes::Equal ) ) {
				value.value = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
			}
			expect(
			  lex_parts,
			  LexTypes::EndOfLine,
			  "Each value of an ENUM is on its own line: name, or name = number" );
			result->values.push_back( std::move( value ) );
		}
		expect_end_of_statement( lex_parts );
		daw_fail_if( result->values.empty( ),
		             std::format( "ENUM {} needs at least one value", enum_name ) );
		return result;
	}
	/// Nothing else in a class can have the name of one of its ALIASes
	void check_class_aliases( ast::ASTNodeStatementClass const &c ) {
		for( auto const &a : c.aliases ) {
			auto const &name = a->identifier->identifier;
			auto fail_if = [&]( bool failed, std::string message ) {
				if( failed ) {
					auto error =
					  impl::compile_error( std::move( message ),
					                       impl::source_location{ a->line, 0, a->file } );
					error.located = true;
					throw error;
				}
			};
			fail_if( name == c.name or name == "self" or name == "Type",
			         std::format( "CLASS {}: an ALIAS in it cannot be called {}",
			                      c.name,
			                      name ) );
			fail_if(
			  std::find( c.type_params.begin( ), c.type_params.end( ), name ) !=
			    c.type_params.end( ),
			  std::format( "CLASS {}: {} is already the name of one of its types",
			               c.name,
			               name ) );
			bool const declared =
			  std::any_of( c.aliases.begin( ),
			               c.aliases.end( ),
			               [&]( auto const &other ) {
				               return other != a and
				                      other->identifier->identifier == name;
			               } ) or
			  std::any_of( c.variables.begin( ),
			               c.variables.end( ),
			               [&]( auto const &v ) {
				               return v->identifier->identifier_name == name;
			               } ) or
			  std::any_of( c.functions.begin( ),
			               c.functions.end( ),
			               [&]( auto const &f ) {
				               return f->name == name;
			               } ) or
			  std::any_of(
			    c.constants.begin( ), c.constants.end( ), [&]( auto const &k ) {
				    return k->name == name;
			    } );
			fail_if( declared,
			         std::format( "CLASS {}: {} is declared twice", c.name, name ) );
		}
	}
	/// VARIANT name ... ENDVARIANT.  VARIANT has been consumed
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_variant( lexer_range &lex_parts, parser_state &state ) {
		auto const scope_of_locals = locals_scope( state );
		// The prelude's std.Function has a keyword's name
		auto name =
		  ( ast::is_system( state.file ) or state.allow_reserved ) and
		      lex_parts[0].type == LexTypes::Function and
		      lex_parts[0].part == "Function"
		    ? state.in_namespace( std::string( lex_parts.pop_front( ).part ) )
		    : expect_identifier( lex_parts, "Expected variant name" );
		state.enter_class( name );
		auto number_params = std::vector<std::string>( );
		auto type_params = parse_type_names( lex_parts, state, number_params );
		daw_fail_if( type_params.empty( ) and
		               lex_parts[0].type == LexTypes::LeftBracket,
		             "Expected of and a name for a type after ( in a VARIANT "
		             "declaration, e.g. VARIANT " +
		               std::string( name ) + "( of T )" );
		auto alignment = parse_alignment( lex_parts, state );
		auto where = ast::ASTNodeExpressionPtr( );
		parse_where( lex_parts, state, where );
		daw_fail_if( where and type_params.empty( ),
		             "Only a generic VARIANT can have a WHERE, as it is about the "
		             "variant's types" );
		expect(
		  lex_parts, LexTypes::EndOfLine, "Expected end of line after VARIANT" );
		auto result = daw::make_unique<ast::ASTNodeStatementClass>( name );
		result->type_params = std::move( type_params );
		result->number_params = std::move( number_params );
		result->where = std::move( where );
		result->layout = ast::ClassLayout::Variant;
		result->alignment = std::move( alignment );
		while( not accept( lex_parts, LexTypes::EndVariant ) ) {
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			daw_fail_if(
			  lex_parts[0].type == LexTypes::EndOfFile,
			  "This VARIANT is not ended: the file ends before its endvariant" );
			auto annotations = parse_annotations( lex_parts, state );
			daw_fail_if( not annotations.empty( ) and
			               ( lex_parts[0].type == LexTypes::EndVariant or
			                 lex_parts[0].type == LexTypes::EndOfFile ),
			             "An @annotation in a VARIANT must be followed by an "
			             "alternative or member declaration" );
			state.statement_line = lex_parts[0].line;
			auto access = ast::Access::Default;
			if( accept( lex_parts, LexTypes::Private ) ) {
				access = ast::Access::Private;
			} else if( accept( lex_parts, LexTypes::Public ) ) {
				access = ast::Access::Public;
			}
			if( lex_parts[0].type == LexTypes::At ) {
				for( auto &a : parse_annotations( lex_parts, state ) ) {
					annotations.push_back( std::move( a ) );
				}
			}
			bool const is_noinline = is_word( lex_parts[0], "NOINLINE" );
			if( is_noinline ) {
				lex_parts.remove_prefix( );
			}
			bool const is_implicit = is_word( lex_parts[0], "IMPLICIT" );
			if( is_implicit ) {
				lex_parts.remove_prefix( );
			}
			bool const is_unsafe = accept( lex_parts, LexTypes::Unsafe );
			if( lex_parts[0].type == LexTypes::Function ) {
				bool const is_macro = is_macro_keyword( lex_parts.pop_front( ) );
				auto func = parse_statement_function(
				  lex_parts, state, access, is_unsafe, is_macro );
				func->is_noinline = is_noinline;
				func->is_implicit = is_implicit;
				func->annotations = std::move( annotations );
				result->append_function( std::move( func ) );
			} else if( accept( lex_parts, LexTypes::Operator ) ) {
				auto op =
				  parse_statement_operator( lex_parts, state, false, is_unsafe, true );
				op->m_func->access = access;
				op->m_func->is_noinline = is_noinline;
				op->m_func->is_implicit = is_implicit;
				if( auto *user_fn = dynamic_cast<ast::ASTNodeStatementFunctionUser *>(
				      op->m_func.get( ) );
				    user_fn ) {
					user_fn->annotations = std::move( annotations );
				}
				daw_fail_if( is_implicit and op->m_func->name != "AS",
				             "IMPLICIT on an OPERATOR is only for OPERATOR AS" );
				result->append_operator( std::move( op ) );
			} else if( lex_parts[0].type == LexTypes::Const or
			           lex_parts[0].type == LexTypes::Alias ) {
				daw_fail_if( not annotations.empty( ),
				             "@annotations are not supported on CONST or ALIAS" );
				daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
				auto const line = lex_parts[0].line;
				if( lex_parts.pop_front( ).type == LexTypes::Const ) {
					auto constant = parse_statement_const( lex_parts, state );
					locate( constant, line, state );
					constant->access = access;
					result->constants.push_back( std::move( constant ) );
				} else {
					auto alias = parse_statement_alias( lex_parts, state );
					locate( alias, line, state );
					alias->access = access;
					result->aliases.push_back( std::move( alias ) );
				}
			} else if( lex_parts[0].type == LexTypes::Identifier ) {
				daw_fail_if(
				  is_unsafe or is_noinline or is_implicit or
				    access != ast::Access::Default,
				  "A VARIANT alternative cannot have access or function modifiers" );
				auto const line = lex_parts[0].line;
				auto alt_name =
				  expect_identifier( lex_parts, "Expected alternative name" );
				auto alt_type = ast::ASTNodeExpressionTypeNamePtr( );
				bool is_unit = true;
				if( accept( lex_parts, LexTypes::As ) ) {
					alt_type = parse_type( lex_parts, state );
					is_unit = false;
				}
				auto var = daw::make_unique<ast::ASTNodeStatementVar>(
				  daw::make_unique<ast::ASTNodeIdentifier>( alt_name ),
				  std::move( alt_type ) );
				locate( var, line, state );
				var->is_unit_alternative = is_unit;
				var->annotations = std::move( annotations );
				expect_end_of_statement( lex_parts );
				result->append_variable( std::move( var ) );
			} else {
				impl::do_error(
				  "Expected an alternative (Name or Name AS Type), FUNCTION, OPERATOR, "
				  "CONST, ALIAS or ENDVARIANT" );
			}
		}
		daw_fail_if( result->variables.empty( ),
		             std::format( "VARIANT {} needs at least one alternative",
		                          result->name ) );
		check_class_aliases( *result );
		expect_end_of_statement( lex_parts );
		state.exit_class( name );
		return result;
	}
	/// CONST name {AS Type} {= value}, in a CUSTOMIZABLE CLASS, where it needs
	/// no value if it has a type, or in a CUSTOMIZE block.  CONST has been
	/// consumed
	static ast::ASTNodeStatementConstPtr
	parse_point_const( lexer_range &lex_parts, parser_state &state ) {
		auto name =
		  expect_identifier( lex_parts, "Expected identifier after CONST" );
		auto type = ast::ASTNodeExpressionTypeNamePtr( );
		if( accept( lex_parts, LexTypes::As ) ) {
			type = parse_type( lex_parts, state );
		}
		auto value = ast::ASTNodeExpressionPtr( );
		if( accept( lex_parts, LexTypes::Equal ) ) {
			value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
		} else {
			daw_fail_if( not state.in_point, "Expected = in CONST statement" );
			daw_fail_if(
			  not type,
			  std::format( "CONST {0} needs a type or a value: CONST {0} as Int64",
			               std::string( name ) ) );
		}
		expect_end_of_statement( lex_parts );
		state.add_local( std::string( name ) );
		auto result =
		  daw::make_unique<ast::ASTNodeStatementConst>( name, std::move( value ) );
		result->type = std::move( type );
		return result;
	}
	/// One member of a CLASS, added to result
	void parse_class_member( lexer_range &lex_parts, parser_state &state,
	                         daw::string_view name,
	                         ast::ASTNodeStatementClass &result ) {
		auto annotations = parse_annotations( lex_parts, state );
		daw_fail_if(
		  not annotations.empty( ) and ( lex_parts[0].type == LexTypes::EndClass or
		                                 lex_parts[0].type == LexTypes::EndOfFile ),
		  "An @annotation in a CLASS must be followed by a member declaration" );
		state.statement_line = lex_parts[0].line;
		auto access = ast::Access::Default;
		if( accept( lex_parts, LexTypes::Private ) ) {
			access = ast::Access::Private;
		} else if( accept( lex_parts, LexTypes::Public ) ) {
			access = ast::Access::Public;
		}
		if( lex_parts[0].type == LexTypes::At ) {
			for( auto &a : parse_annotations( lex_parts, state ) ) {
				annotations.push_back( std::move( a ) );
			}
		}
		daw_fail_if(
		  state.in_point and not annotations.empty( ),
		  "@annotations are for CUSTOMIZE blocks, not a CUSTOMIZABLE CLASS" );
		bool is_cache = accept( lex_parts, LexTypes::Cache );
		bool const is_readonly = accept( lex_parts, LexTypes::ReadOnly );
		if( not is_cache ) {
			is_cache = accept( lex_parts, LexTypes::Cache );
		}
		daw_fail_if( is_cache and is_readonly,
		             "A member variable cannot be both CACHE and READONLY" );
		// A prelude function that is rarely called
		bool const is_cold =
		  ( ast::is_system( state.file ) or state.allow_reserved ) and
		  is_word( lex_parts[0], "COLD" );
		if( is_cold ) {
			lex_parts.remove_prefix( );
		}
		bool const is_noinline = is_word( lex_parts[0], "NOINLINE" );
		if( is_noinline ) {
			lex_parts.remove_prefix( );
		}
		bool const is_implicit = is_word( lex_parts[0], "IMPLICIT" );
		if( is_implicit ) {
			lex_parts.remove_prefix( );
		}
		bool const is_unsafe = accept( lex_parts, LexTypes::Unsafe );
		daw_fail_if( is_noinline and lex_parts[0].type != LexTypes::Function and
		               lex_parts[0].type != LexTypes::Operator,
		             "NOINLINE is only for a FUNCTION or an OPERATOR with a body" );
		daw_fail_if( is_noinline and is_macro_keyword( lex_parts[0] ),
		             "A MACRO cannot be NOINLINE, as it is always expanded" );
		daw_fail_if( is_implicit and lex_parts[0].type != LexTypes::Function and
		               lex_parts[0].type != LexTypes::Operator,
		             "IMPLICIT is only for a constructor or OPERATOR AS" );
		daw_fail_if( is_implicit and is_macro_keyword( lex_parts[0] ),
		             "A MACRO cannot be IMPLICIT" );
		daw_fail_if( lex_parts[0].type == LexTypes::Let,
		             "LET is reserved.  Use VAR to declare a variable" );
		daw_fail_if( is_cache and lex_parts[0].type != LexTypes::Var,
		             "CACHE only applies to member variables: PRIVATE CACHE VAR" );
		daw_fail_if( is_readonly and lex_parts[0].type != LexTypes::Var,
		             "READONLY only applies to VAR declarations: READONLY VAR" );
		// member is only a word here: a line that names a member of the type a
		// block is for.  It declares nothing
		if( is_word( lex_parts[0], "MEMBER" ) and
		    lex_parts[1].type == LexTypes::Identifier and
		    ( lex_parts[2].type == LexTypes::EndOfLine or
		      lex_parts[2].type == LexTypes::EndOfFile ) ) {
			daw_fail_if( not state.in_block,
			             "A MEMBER line is only for a CUSTOMIZE block" );
			daw_fail_if( access != ast::Access::Default or is_cache or is_readonly or
			               is_unsafe,
			             "A MEMBER line takes only @annotations" );
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			auto ident =
			  daw::make_unique<ast::ASTNodeIdentifier>( lex_parts.pop_front( ).part );
			auto member = daw::make_unique<ast::ASTNodeStatementVar>(
			  std::move( ident ), ast::ASTNodeExpressionPtr( ) );
			locate( member, line, state );
			member->annotations = std::move( annotations );
			expect_end_of_statement( lex_parts );
			result.member_lines.push_back( std::move( member ) );
			result.member_line_function_at.push_back( result.functions.size( ) );
			return;
		}
		if( accept( lex_parts, LexTypes::Var ) ) {
			daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
			daw_fail_if( is_cache and access != ast::Access::Private,
			             "A CACHE VAR must be PRIVATE: PRIVATE CACHE VAR" );
			auto const line = lex_parts[0].line;
			daw_fail_if( state.in_block and
			               lex_parts[0].type == LexTypes::Identifier and
			               ( lex_parts[1].type == LexTypes::EndOfLine or
			                 lex_parts[1].type == LexTypes::EndOfFile ),
			             "VAR declares a new field, which needs a type or a value. "
			             "To name a member of the type, write MEMBER and its name" );
			auto var = parse_statement_var( lex_parts, state );
			locate( var, line, state );
			var->access = access;
			var->is_cache = is_cache;
			var->is_readonly = is_readonly;
			var->annotations = std::move( annotations );
			expect_end_of_statement( lex_parts );
			result.append_variable( std::move( var ) );
		} else if( lex_parts[0].type == LexTypes::Function ) {
			bool const is_macro = is_macro_keyword( lex_parts.pop_front( ) );
			auto func = parse_statement_function(
			  lex_parts, state, access, is_unsafe, is_macro );
			func->is_cold = is_cold;
			func->is_noinline = is_noinline;
			func->is_implicit = is_implicit;
			func->annotations = std::move( annotations );
			if( func->name.starts_with( '~' ) ) {
				daw_fail_if( is_implicit, "A destructor cannot be IMPLICIT" );
				daw_fail_if( daw::string_view( func->name ).substr( 1 ) != name,
				             "A destructor must be named after its class" );
				daw_fail_if( not func->params.empty( ),
				             "A destructor has no parameters" );
			}
			result.append_function( std::move( func ) );
		} else if( accept( lex_parts, LexTypes::Operator ) ) {
			auto op =
			  parse_statement_operator( lex_parts, state, false, is_unsafe, true );
			op->m_func->access = access;
			op->m_func->is_noinline = is_noinline;
			op->m_func->is_implicit = is_implicit;
			if( auto *user_fn = dynamic_cast<ast::ASTNodeStatementFunctionUser *>(
			      op->m_func.get( ) );
			    user_fn ) {
				user_fn->annotations = std::move( annotations );
			}
			daw_fail_if( is_implicit and op->m_func->name != "AS",
			             "IMPLICIT on an OPERATOR is only for OPERATOR AS" );
			result.append_operator( std::move( op ) );
		} else if( lex_parts[0].type == LexTypes::Const ) {
			daw_fail_if( not annotations.empty( ),
			             "@annotations are not supported on CONST" );
			daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			auto constant = state.in_point or state.in_block
			                  ? parse_point_const( lex_parts, state )
			                  : parse_statement_const( lex_parts, state );
			locate( constant, line, state );
			constant->access = access;
			result.constants.push_back( std::move( constant ) );
		} else if( lex_parts[0].type == LexTypes::Alias ) {
			daw_fail_if( not annotations.empty( ),
			             "@annotations are not supported on ALIAS" );
			daw_fail_if( is_unsafe, "UNSAFE only applies to functions" );
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			auto alias = ast::ASTNodeStatementAliasPtr( );
			if( state.in_point and lex_parts[0].type == LexTypes::Identifier and
			    ( lex_parts[1].type == LexTypes::EndOfLine or
			      lex_parts[1].type == LexTypes::EndOfFile ) ) {
				// Each block has to say what it is
				auto type = daw::make_unique<ast::ASTNodeExpressionTypeName>(
				  lex_parts.pop_front( ).part );
				state.alias_names.insert( type->identifier );
				alias = daw::make_unique<ast::ASTNodeStatementAlias>( std::move( type ),
				                                                      nullptr );
				expect_end_of_statement( lex_parts );
			} else {
				alias = parse_statement_alias( lex_parts, state );
			}
			locate( alias, line, state );
			alias->access = access;
			result.aliases.push_back( std::move( alias ) );
		} else if( is_word( lex_parts[0], "INVARIANT" ) and
		           lex_parts[1].type == LexTypes::LeftBracket ) {
			daw_fail_if( state.in_point or state.in_block,
			             "An Invariant in a CUSTOMIZABLE CLASS or a CUSTOMIZE block "
			             "is not supported yet" );
			daw_fail_if( not annotations.empty( ),
			             "@annotations are not supported on INVARIANT" );
			daw_fail_if(
			  access != ast::Access::Default or is_cache or is_unsafe or is_cold,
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
				condition = parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
				  lex_parts, state );
				cond_text = tokens_text( before_cond, lex_parts );
				locate( condition, line, state );
				if( accept( lex_parts, LexTypes::Comma ) ) {
					skip_newlines( lex_parts );
					message = parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
					  lex_parts, state );
					locate( message, line, state );
					while( accept( lex_parts, LexTypes::Comma ) ) {
						skip_newlines( lex_parts );
						auto arg =
						  parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
						    lex_parts, state );
						locate( arg, line, state );
						message_args.push_back( std::move( arg ) );
					}
				}
				expect( lex_parts,
				        LexTypes::RightBracket,
				        "Expected ) after invariant condition" );
			}
			expect_end_of_statement( lex_parts );
			if( not result.invariant_fn ) {
				result.invariant_fn =
				  daw::make_unique<ast::ASTNodeStatementFunctionUser>( "$invariant" );
				result.invariant_fn->access = ast::Access::Private;
				result.invariant_fn->line = line;
				result.invariant_fn->file = state.file;
			}
			result.invariant_fn->contracts.push_back( { std::move( condition ),
			                                            true,
			                                            std::move( message ),
			                                            std::move( message_args ),
			                                            std::move( cond_text ) } );
		} else {
			impl::do_error(
			  "Only VAR, CONST, ALIAS, FUNCTION, OPERATOR and INVARIANT are allowed "
			  "in a CLASS" );
		}
	}
	void parse_class_member_or_when( lexer_range &lex_parts, parser_state &state,
	                                 daw::string_view name,
	                                 ast::ASTNodeStatementClass &result );
	/// A WHEN among a CLASS's members.  WHEN or ELSEWHEN has been consumed
	void parse_class_when( lexer_range &lex_parts, parser_state &state,
	                       daw::string_view name,
	                       ast::ASTNodeStatementClass &result,
	                       std::uint32_t line ) {
		auto when = ast::class_when{ };
		when.line = line;
		when.file = state.file;
		when.variable_at = result.variables.size( );
		when.function_at = result.functions.size( );
		when.operator_at = result.operators.size( );
		when.condition = parse_expression<LexTypes::Then>( lex_parts, state );
		expect( lex_parts, LexTypes::Then, "Expected THEN in WHEN statement" );
		expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after THEN" );
		auto branch = [&]( ) {
			auto part = daw::make_unique<ast::ASTNodeStatementClass>( name );
			part->layout = result.layout;
			while( lex_parts[0].type != LexTypes::Else and
			       not is_word( lex_parts[0], "ENDWHEN" ) and
			       not is_when_start( lex_parts, "ELSEWHEN" ) ) {
				if( accept( lex_parts, LexTypes::EndOfLine ) ) {
					continue;
				}
				daw_fail_if( lex_parts[0].type == LexTypes::EndOfFile or
				               lex_parts[0].type == LexTypes::EndClass,
				             "Expected ENDWHEN" );
				parse_class_member_or_when( lex_parts, state, name, *part );
				daw_fail_if( not part->constants.empty( ) or
				               not part->aliases.empty( ) or part->invariant_fn,
				             "A WHEN in a CLASS can only have VARs, FUNCTIONs and "
				             "OPERATORs so far" );
			}
			return part;
		};
		when.true_part = branch( );
		if( is_word( lex_parts[0], "ELSEWHEN" ) ) {
			auto const nested_line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			when.false_part = daw::make_unique<ast::ASTNodeStatementClass>( name );
			when.false_part->layout = result.layout;
			// The nested WHEN consumes the ENDWHEN
			parse_class_when( lex_parts, state, name, *when.false_part, nested_line );
		} else {
			if( accept( lex_parts, LexTypes::Else ) ) {
				expect(
				  lex_parts, LexTypes::EndOfLine, "Expected end of line after ELSE" );
				when.false_part = branch( );
			}
			daw_fail_if( not is_word( lex_parts[0], "ENDWHEN" ), "Expected ENDWHEN" );
			lex_parts.remove_prefix( );
			expect_end_of_statement( lex_parts );
		}
		result.whens.push_back( std::move( when ) );
	}
	void parse_class_member_or_when( lexer_range &lex_parts, parser_state &state,
	                                 daw::string_view name,
	                                 ast::ASTNodeStatementClass &result ) {
		if( is_when_start( lex_parts ) ) {
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			parse_class_when( lex_parts, state, name, result, line );
			return;
		}
		parse_class_member( lex_parts, state, name, result );
	}
	/// CLASS name ... ENDCLASS.  CLASS has been consumed
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_class( lexer_range &lex_parts, parser_state &state,
	                       bool is_customizable ) {
		auto const scope_of_locals = locals_scope( state );
		state.in_point = is_customizable;
		auto name = expect_identifier( lex_parts, "Expected class name" );
		state.enter_class( name );
		auto number_params = std::vector<std::string>( );
		auto pack_type = std::string( );
		auto type_params =
		  parse_type_names( lex_parts, state, number_params, &pack_type );
		daw_fail_if( not pack_type.empty( ) and is_customizable,
		             "A CUSTOMIZABLE CLASS cannot have a pack of types" );
		daw_fail_if( type_params.empty( ) and
		               lex_parts[0].type == LexTypes::LeftBracket,
		             "Expected of and a name for a type after ( in a CLASS "
		             "declaration, e.g. CLASS " +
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
			daw_fail_if( not is_word( lex_parts[0], "SENDABLE" ),
			             "Expected SENDABLE after UNSAFE" );
			lex_parts.remove_prefix( );
			is_sendable = true;
		}
		daw_fail_if( is_word( lex_parts[0], "SENDABLE" ),
		             "Write UNSAFE SENDABLE, as the compiler cannot check that "
		             "several threads can use what "
		             "the class's Handles refer to" );
		auto alignment = parse_alignment( lex_parts, state );
		auto where = ast::ASTNodeExpressionPtr( );
		parse_where( lex_parts, state, where );
		daw_fail_if( where and type_params.empty( ),
		             "Only a generic CLASS can have a WHERE, as it is about the "
		             "class's types" );
		expect(
		  lex_parts, LexTypes::EndOfLine, "Expected end of line after CLASS" );
		auto result = daw::make_unique<ast::ASTNodeStatementClass>( name );
		result->type_params = std::move( type_params );
		result->pack_type = std::move( pack_type );
		result->number_params = std::move( number_params );
		result->where = std::move( where );
		result->layout = layout;
		result->is_sendable = is_sendable;
		result->alignment = std::move( alignment );
		result->is_customizable = is_customizable;
		daw_fail_if(
		  is_customizable and result->type_params.empty( ),
		  std::format(
		    "A CUSTOMIZABLE CLASS is for types: CUSTOMIZABLE CLASS {}( of T )",
		    result->name ) );
		while( not accept( lex_parts, LexTypes::EndClass ) ) {
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			daw_fail_if(
			  lex_parts[0].type == LexTypes::EndOfFile,
			  "This CLASS is not ended: the file ends before its endclass" );
			parse_class_member_or_when( lex_parts, state, name, *result );
		}
		expect_end_of_statement( lex_parts );
		check_class_aliases( *result );
		state.exit_class( name );
		state.in_point = false;
		return result;
	}
	/// CUSTOMIZE Point( of Types ) ... ENDCUSTOMIZE.  CUSTOMIZE has been
	/// consumed.  name is what the block is called in the compiler
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_customize( lexer_range &lex_parts, parser_state &state,
	                           std::string const &name ) {
		auto const scope_of_locals = locals_scope( state );
		auto number_params = std::vector<std::string>( );
		auto type_params = parse_type_names( lex_parts, state, number_params );
		auto target = parse_type( lex_parts, state );
		daw_fail_if( target->type_args.empty( ) or target->rank != 0,
		             "Expected a customization point and its types: CUSTOMIZE "
		             "Point( of Type )" );
		auto alternative = std::string( );
		if( accept( lex_parts, LexTypes::As ) ) {
			alternative = std::string(
			  expect_identifier( lex_parts, "Expected a name after AS" ) );
		}
		daw_fail_if(
		  not type_params.empty( ) and not alternative.empty( ),
		  "A generic CUSTOMIZE, customize( of T ), cannot have AS Name yet" );
		auto where = ast::ASTNodeExpressionPtr( );
		parse_where( lex_parts, state, where );
		daw_fail_if(
		  where and type_params.empty( ),
		  "Only a generic CUSTOMIZE, customize( of T ), can have a WHERE" );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line after CUSTOMIZE Point( of Type ) {AS Name}" );
		auto result = daw::make_unique<ast::ASTNodeStatementClass>( name );
		result->customizes = std::move( target );
		result->type_params = std::move( type_params );
		result->number_params = std::move( number_params );
		result->where = std::move( where );
		state.enter_class( name );
		state.in_block = true;
		while( not is_word( lex_parts[0], "ENDCUSTOMIZE" ) ) {
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			daw_fail_if(
			  lex_parts[0].type == LexTypes::EndOfFile,
			  "This CUSTOMIZE is not ended: the file ends before its endcustomize" );
			parse_class_member_or_when( lex_parts, state, name, *result );
		}
		lex_parts.remove_prefix( );
		expect_end_of_statement( lex_parts );
		state.in_block = false;
		check_class_aliases( *result );
		state.exit_class( name );
		if( not alternative.empty( ) ) {
			result->name = alternative;
			result->is_alternative = true;
		}
		return result;
	}
	/// DECLARE FUNCTION ...  DECLARE has been consumed
	[[nodiscard]] ast::ASTNodeStatementDeclarePtr
	parse_statement_declare( lexer_range &lex_parts, parser_state &state ) {
		daw_fail_if( is_macro_keyword( lex_parts[0] ), "A MACRO needs a body" );
		expect( lex_parts, LexTypes::Function, "Expected FUNCTION after DECLARE" );
		auto name = expect_identifier( lex_parts, "Expected function name" );
		auto result = [&] {
			if( accept( lex_parts, LexTypes::Lib ) ) {
				auto decl = daw::make_unique<ast::ASTNodeStatementDeclare>(
				  name,
				  ast::DeclareSource::Lib,
				  expect_string( lex_parts, "Expected library name after LIB" ) );
				if( accept( lex_parts, LexTypes::Alias ) ) {
					decl->c_name =
					  expect_string( lex_parts, "Expected C function name after ALIAS" );
				}
				return decl;
			}
			expect( lex_parts,
			        LexTypes::Intrinsic,
			        "Expected LIB or INTRINSIC in DECLARE" );
			auto intrinsic =
			  expect_string( lex_parts, "Expected intrinsic name after INTRINSIC" );
			// A program can declare LLVM's intrinsics; the compiler's own are the
			// prelude's
			daw_fail_if(
			  not ast::is_system( state.file ) and not state.allow_reserved and
			    not std::string_view( intrinsic ).starts_with( "llvm." ),
			  std::format(
			    "INTRINSIC \"{}\" is not an LLVM intrinsic, whose names start with "
			    "llvm.; the compiler's own intrinsics are for the prelude",
			    intrinsic ) );
			return daw::make_unique<ast::ASTNodeStatementDeclare>(
			  name, ast::DeclareSource::Intrinsic, std::move( intrinsic ) );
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
						if( lex_parts.size( ) > 1 and
						    is_word( lex_parts[0], "CFUNCTION" ) and
						    lex_parts[1].type == LexTypes::LeftBracket ) {
							// A C function pointer: its parameters and result
							auto const line = lex_parts[0].line;
							lex_parts.remove_prefix( );
							auto signature =
							  daw::make_unique<ast::ASTNodeStatementFunctionUser>(
							    "cfunction" );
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
						daw_fail_if(
						  result->source != ast::DeclareSource::Intrinsic,
						  "A parameter of a DECLAREd LIB function needs a type" );
					}
					while( true ) {
						if( accept( lex_parts, LexTypes::Mutable ) ) {
							param->is_mutable = true;
						} else if( result->source == ast::DeclareSource::Intrinsic and
						           param->type and param->type->identifier == "Type" and
						           accept( lex_parts, LexTypes::Const ) ) {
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
						  parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
						    lex_parts, state );
						skip_newlines( lex_parts );
					}
					result->params.push_back( std::move( param ) );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						continue;
					}
					expect( lex_parts,
					        LexTypes::RightBracket,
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
				result->result_length = expect_identifier(
				  lex_parts, "Expected parameter name after LENGTH" );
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
	/// The names of the ALIASes of the class whose body n is in, and not of
	/// those in its functions
	[[nodiscard]] std::vector<std::string>
	names_of_class_aliases( lexer_range lex_parts, std::size_t n ) {
		auto result = std::vector<std::string>( );
		bool at_start = false;
		while( n + 1 < lex_parts.size( ) and
		       lex_parts[n].type != LexTypes::EndClass and
		       lex_parts[n].type != LexTypes::EndVariant ) {
			auto const type = lex_parts[n].type;
			if( type == LexTypes::EndOfLine ) {
				at_start = true;
			} else if( at_start and type == LexTypes::Function ) {
				n = after_function( lex_parts, n + 1 );
				at_start = false;
				continue;
			} else if( at_start and type == LexTypes::Operator ) {
				while( n < lex_parts.size( ) and
				       lex_parts[n].type != LexTypes::EndOperator ) {
					++n;
				}
				at_start = false;
			} else if( at_start and type != LexTypes::Private and
			           type != LexTypes::Public and type != LexTypes::Unsafe and
			           type != LexTypes::Cache and type != LexTypes::ReadOnly and
			           not is_word( lex_parts[n], "COLD" ) and
			           not is_word( lex_parts[n], "NOINLINE" ) ) {
				if( type == LexTypes::Alias and
				    lex_parts[n + 1].type == LexTypes::Identifier ) {
					result.push_back( lex_parts[n + 1].part );
				}
				at_start = false;
			}
			++n;
		}
		return result;
	}
} // namespace daw::basically::parser::detail
