// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "parser_internal.h"

namespace daw::basically::parser::detail {
	/// The words that end blocks, for errors
	[[nodiscard]] std::string_view block_word( LexTypes t ) {
		struct entry {
			LexTypes type;
			std::string_view word;
		};
		constexpr entry words[] = { { LexTypes::Else, "else" },
		                            { LexTypes::ElseIf, "elseif" },
		                            { LexTypes::EndClass, "endclass" },
		                            { LexTypes::EndVariant, "endvariant" },
		                            { LexTypes::EndEnum, "endenum" },
		                            { LexTypes::EndFunction, "endfunction" },
		                            { LexTypes::EndIf, "endif" },
		                            { LexTypes::EndLoop, "endloop" },
		                            { LexTypes::EndOperator, "endoperator" },
		                            { LexTypes::EndScope, "endscope" },
		                            { LexTypes::EndSwitch, "endswitch" },
		                            { LexTypes::EndTry, "endtry" },
		                            { LexTypes::EndNamespace, "endnamespace" },
		                            { LexTypes::Next, "next" },
		                            { LexTypes::Until, "until" },
		                            { LexTypes::WEnd, "wend" },
		                            { LexTypes::Case, "case" },
		                            { LexTypes::Catch, "catch" },
		                            { LexTypes::Default, "default" },
		                            { LexTypes::Finally, "finally" } };
		for( auto const &w : words ) {
			if( w.type == t ) {
				return w.word;
			}
		}
		return "the end of the block";
	}
	/// Remembers a VAR or parameter, to warn if nothing uses it.  Those of the
	/// prelude and the libraries that come with the compiler are not looked at
	void note_local( parser_state &state, std::string name, LexValue const &token,
	                 lexer_range const &after, bool is_parameter ) {
		if( not ast::is_system( state.file ) and name != "_" and
		    not name.starts_with( "$" ) ) {
			state.unchecked_locals.push_back(
			  { std::move( name ),
			    is_parameter,
			    impl::source_location{ token.line, token.column, state.file },
			    after.data( ) } );
		}
	}
	/// VAR ident = expression, or VAR ident AS Type.  VAR has been consumed
	[[nodiscard]] ast::ASTNodeStatementVarPtr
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
			bool const is_pack = accept_ellipsis( lex_parts );
			result = daw::make_unique<ast::ASTNodeStatementVar>(
			  std::move( ident ), parse_type( lex_parts, state ) );
			result->is_pack = is_pack;
			result->alignment = parse_alignment( lex_parts, state );
		} else {
			expect( lex_parts, LexTypes::Equal, "Expected = or AS in VAR statement" );
			result = daw::make_unique<ast::ASTNodeStatementVar>(
			  std::move( ident ),
			  parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>( lex_parts,
			                                                              state ) );
		}
		state.add_local( name );
		note_local( state, name, token, lex_parts, false );
		return result;
	}
	/// CONST ident [ALIGN(N)] = expression.  CONST has been consumed
	[[nodiscard]] ast::ASTNodeStatementConstPtr
	parse_statement_const( lexer_range &lex_parts, parser_state &state ) {
		auto name =
		  expect_identifier( lex_parts, "Expected identifier after CONST" );
		auto alignment = parse_alignment( lex_parts, state );
		expect( lex_parts, LexTypes::Equal, "Expected = in CONST statement" );
		auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
		  lex_parts, state );
		expect_end_of_statement( lex_parts );
		state.add_local( std::string( name ) );
		auto result =
		  daw::make_unique<ast::ASTNodeStatementConst>( name, std::move( value ) );
		result->alignment = std::move( alignment );
		return result;
	}
	/// ALIAS identifier {( of T{, U...} )} = Type, or ALIAS identifier =
	/// TYPEOF( expression ).  ALIAS has been consumed
	[[nodiscard]] ast::ASTNodeStatementAliasPtr
	parse_statement_alias( lexer_range &lex_parts, parser_state &state,
	                       bool can_be_generic ) {
		auto name = daw::make_unique<ast::ASTNodeExpressionTypeName>(
		  expect_identifier( lex_parts, "Expected identifier after ALIAS" ) );
		auto number_params = std::vector<std::string>( );
		auto type_params = parse_type_names( lex_parts, state, number_params );
		daw_fail_if( not type_params.empty( ) and not can_be_generic,
		             std::format( "ALIAS {}: only one at the top level or in a "
		                          "NAMESPACE can have ( of ... )",
		                          name->identifier ) );
		expect( lex_parts, LexTypes::Equal, "Expected = in ALIAS statement" );
		// Each name in ( of ... ) has to be used, or it could never be worked out
		// from a type made with the ALIAS
		for( auto const &param : type_params ) {
			bool used = false;
			for( std::size_t n = 0; n < lex_parts.size( ) and
			                        lex_parts[n].type != LexTypes::EndOfLine and
			                        lex_parts[n].type != LexTypes::EndOfFile;
			     ++n ) {
				used = used or ( lex_parts[n].type == LexTypes::Identifier and
				                 lex_parts[n].part == param and
				                 ( n == 0 or lex_parts[n - 1].type != LexTypes::Dot ) );
			}
			daw_fail_if(
			  not used,
			  std::format( "ALIAS {}: {} is not used in what it stands for",
			               name->identifier,
			               param ) );
		}
		auto aliased_to = parse_type( lex_parts, state );
		expect_end_of_statement( lex_parts );
		// One in a function hides what has the same name in the namespaces around
		// it.  One at the top level or in a namespace is what they declare
		if( not can_be_generic ) {
			state.add_local( std::string( name->identifier ) );
		}
		state.alias_names.insert( state.prefix( ) + name->identifier );
		state.alias_names.insert( name->identifier );
		auto result = daw::make_unique<ast::ASTNodeStatementAlias>(
		  std::move( name ), std::move( aliased_to ) );
		result->type_params = std::move( type_params );
		result->number_params = std::move( number_params );
		return result;
	}
	/// IF expression THEN ... {ELSEIF expression THEN ...} {ELSE ...} ENDIF.
	/// IF or ELSEIF has been consumed
	[[nodiscard]] ast::ASTNodePtr parse_statement_if( lexer_range &lex_parts,
	                                                  parser_state &state ) {
		auto condition = parse_expression<LexTypes::Then>( lex_parts, state );
		expect( lex_parts, LexTypes::Then, "Expected THEN in IF statement" );
		expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after THEN" );
		auto block_true =
		  parse_block<LexTypes::Else, LexTypes::ElseIf, LexTypes::EndIf>( lex_parts,
		                                                                  state );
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
			expect(
			  lex_parts, LexTypes::EndOfLine, "Expected end of line after ELSE" );
			block_false = parse_block<LexTypes::EndIf>( lex_parts, state );
			expect( lex_parts, LexTypes::EndIf, "Expected ENDIF" );
			expect_end_of_statement( lex_parts );
		}
		return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
		  std::move( condition ),
		  std::move( block_true ),
		  std::move( block_false ) );
	}
	/// The statements of one branch of a WHEN.  They are not a block of their
	/// own, so what they declare is looked for in the block around the WHEN
	[[nodiscard]] ast::ASTNodeBlockPtr parse_when_branch( lexer_range &lex_parts,
	                                                      parser_state &state,
	                                                      std::uint32_t start ) {
		auto block = daw::make_unique<ast::ASTNodeBlock>( );
		// So that a word that ends another block says that endwhen is missing
		state.open_blocks.emplace_back( "endwhen", start );
		while( lex_parts[0].type != LexTypes::Else and
		       not is_word( lex_parts[0], "ENDWHEN" ) and
		       not is_when_start( lex_parts, "ELSEWHEN" ) ) {
			if( lex_parts[0].type == LexTypes::EndOfFile ) {
				auto error = impl::compile_error(
				  "This block is not ended: the file ends before its endwhen",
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
	/// WHEN expression THEN ... {ELSEWHEN expression THEN ...} {ELSE ...}
	/// ENDWHEN.  WHEN or ELSEWHEN has been consumed
	[[nodiscard]] ast::ASTNodePtr parse_statement_when( lexer_range &lex_parts,
	                                                    parser_state &state ) {
		auto const start = state.statement_line;
		auto condition = parse_expression<LexTypes::Then>( lex_parts, state );
		expect( lex_parts, LexTypes::Then, "Expected THEN in WHEN statement" );
		expect( lex_parts, LexTypes::EndOfLine, "Expected end of line after THEN" );
		auto block_true = parse_when_branch( lex_parts, state, start );
		auto block_false = ast::ASTNodeBlockPtr( );
		if( is_word( lex_parts[0], "ELSEWHEN" ) ) {
			auto const line = lex_parts[0].line;
			lex_parts.remove_prefix( );
			state.statement_line = line;
			// The nested WHEN consumes the ENDWHEN
			auto nested = parse_statement_when( lex_parts, state );
			locate( nested, line, state );
			block_false = daw::make_unique<ast::ASTNodeBlock>( );
			locate( block_false, line, state );
			block_false->append( std::move( nested ) );
		} else {
			if( accept( lex_parts, LexTypes::Else ) ) {
				expect(
				  lex_parts, LexTypes::EndOfLine, "Expected end of line after ELSE" );
				block_false = parse_when_branch( lex_parts, state, start );
			}
			daw_fail_if( not is_word( lex_parts[0], "ENDWHEN" ), "Expected ENDWHEN" );
			lex_parts.remove_prefix( );
			expect_end_of_statement( lex_parts );
		}
		return daw::make_unique<ast::ASTNodeStatementWhen>(
		  std::move( condition ),
		  std::move( block_true ),
		  std::move( block_false ) );
	}
	/// A block followed by IF condition THEN BREAK, for loops that test at the
	/// start or end
	[[nodiscard]] ast::ASTNodePtr
	make_break_if( ast::ASTNodeExpressionPtr condition ) {
		auto cond_body = daw::make_unique<ast::ASTNodeBlock>( );
		cond_body->append( daw::make_unique<ast::ASTNodeStatementBreak>( ) );
		return daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
		  std::move( condition ), std::move( cond_body ) );
	}
	/// An infix operator call, lhs op rhs, using the registered operator
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_infix( daw::string_view name, ast::ASTNodeExpressionPtr lhs,
	            ast::ASTNodeExpressionPtr rhs, parser_state &state ) {
		auto op = state.find_op( name, operator_type::Infix );
		daw_fail_if( not op, "Required infix operator is not defined" );
		return daw::make_unique<ast::ASTNodeExpressionOperatorCall>(
		  op->name, op->precedence, std::move( lhs ), std::move( rhs ) );
	}
	/// A call to a function by name, such as one defined in the prelude
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_call( daw::string_view name, daw::vector<ast::ASTNodeExpressionPtr> args,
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
	/// steps past last.  __WithinBoundary and __CrossesBoundary are in the
	/// prelude. CONST evaluates last or step once, before the loop, into $last or
	/// $step, which the loop then uses.
	/// Every use of last and step is written $Counter( ... ), where $Counter is
	/// an ALIAS of the counter's type.  That converts them implicitly to it, and
	/// gives a literal the counter's type
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_for( lexer_range &lex_parts, parser_state &state ) {
		auto const scope_of_locals = locals_scope( state );
		constexpr daw::string_view last_var = "$last";
		constexpr daw::string_view step_var = "$step";
		constexpr daw::string_view counter_type = "$Counter";
		auto ident = []( daw::string_view name ) -> ast::ASTNodeExpressionPtr {
			return daw::make_unique<ast::ASTNodeIdentifier>( name );
		};

		bool const counter_is_readonly = accept( lex_parts, LexTypes::ReadOnly );
		auto counter_text = std::string(
		  expect_identifier( lex_parts, "Expected counter name after FOR" ) );
		if( counter_text == "_" ) {
			// The loop itself uses its counter, under a name nothing else can
			counter_text = state.ignored_name( );
		}
		auto const counter_name =
		  daw::string_view( counter_text.data( ), counter_text.size( ) );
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
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line at end of FOR statement" );

		auto scope = daw::make_unique<ast::ASTNodeBlock>( );
		auto counter = [&] {
			return ident( counter_name );
		};
		auto args = []( auto... exprs ) {
			auto result = daw::vector<ast::ASTNodeExpressionPtr>( );
			( result.push_back( std::move( exprs ) ), ... );
			return result;
		};

		auto counter_var = daw::make_unique<ast::ASTNodeStatementVar>(
		  daw::make_unique<ast::ASTNodeIdentifier>( counter_name ),
		  std::move( first_expr ) );
		counter_var->is_readonly = counter_is_readonly;
		counter_var->is_loop_counter = true;
		scope->append( std::move( counter_var ) );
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
		auto step_assign =
		  daw::make_unique<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
		    counter( ), make_infix( "+", counter( ), ident( step_var ), state ) );
		step_assign->is_loop_step = true;
		step_body->append( std::move( step_assign ) );

		auto loop_block = daw::make_unique<ast::ASTNodeBlock>( );
		loop_block->append( daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
		  std::move( loop_body ), std::move( step_body ) ) );

		scope->append( daw::make_unique<ast::ASTNodeStatementIfElseEndIf>(
		  make_call( "__WithinBoundary",
		             args( counter( ), last_before( ), step_before( ) ),
		             state ),
		  std::move( loop_block ) ) );
		return scope;
	}
	/// FOREACH element IN group ... NEXT.  FOREACH has been consumed
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_for_each( lexer_range &lex_parts, parser_state &state ) {
		auto const scope_of_locals = locals_scope( state );
		auto const scope_of_unused = unused_scope( state, lex_parts );
		bool const is_readonly = accept( lex_parts, LexTypes::ReadOnly );
		auto const token = lex_parts[0];
		auto const element = std::string(
		  expect_identifier( lex_parts, "Expected element name after FOREACH" ) );
		expect( lex_parts, LexTypes::In, "Expected IN in FOREACH loop" );
		auto group = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
		state.add_local( element );
		note_local( state, element, token, lex_parts, false );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line at end of FOREACH statement" );
		auto loop_body = parse_loop_body<LexTypes::Next>( lex_parts, state );
		expect( lex_parts, LexTypes::Next, "Expected NEXT at end of FOREACH loop" );
		expect_end_of_statement( lex_parts );
		auto result = daw::make_unique<ast::ASTNodeStatementLoopForEach>(
		  element, std::move( group ), std::move( loop_body ) );
		result->is_readonly = is_readonly;
		return result;
	}
	/// WHILE condition ... WEND becomes LOOP IF NOT condition THEN BREAK ...
	/// ENDLOOP.  WHILE has been consumed
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_while_wend( lexer_range &lex_parts,
	                                 parser_state &state ) {
		auto condition = parse_expression<LexTypes::EndOfLine>( lex_parts, state );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line after WHILE condition" );
		auto loop_body = daw::make_unique<ast::ASTNodeBlock>( );
		loop_body->append(
		  make_break_if( negate_expression( std::move( condition ), state ) ) );
		loop_body = parse_loop_body<LexTypes::WEnd>(
		  lex_parts, state, std::move( loop_body ) );
		expect( lex_parts, LexTypes::WEnd, "Expected WEND at end of WHILE loop" );
		expect_end_of_statement( lex_parts );
		return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
		  std::move( loop_body ) );
	}
	/// REPEAT ... UNTIL condition becomes LOOP ... IF condition THEN BREAK
	/// ENDLOOP.  REPEAT has been consumed
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_repeat_until( lexer_range &lex_parts,
	                                   parser_state &state ) {
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Unexpected text after REPEAT statement" );
		auto loop_body = parse_loop_body<LexTypes::Until>( lex_parts, state );
		expect(
		  lex_parts, LexTypes::Until, "Expected UNTIL at end of REPEAT loop" );
		auto exit_condition =
		  parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>( lex_parts,
		                                                              state );
		expect_end_of_statement( lex_parts );
		loop_body->append( make_break_if( std::move( exit_condition ) ) );
		return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
		  std::move( loop_body ) );
	}
	/// LOOP ... ENDLOOP.  LOOP has been consumed
	[[nodiscard]] ast::ASTNodePtr parse_statement_loop( lexer_range &lex_parts,
	                                                    parser_state &state ) {
		expect(
		  lex_parts, LexTypes::EndOfLine, "Unexpected text after LOOP statement" );
		auto loop_body = parse_loop_body<LexTypes::EndLoop>( lex_parts, state );
		expect( lex_parts, LexTypes::EndLoop, "Expected ENDLOOP at end of LOOP" );
		expect_end_of_statement( lex_parts );
		return daw::make_unique<ast::ASTNodeStatementLoopLoopEndLoop>(
		  std::move( loop_body ) );
	}
	/// SWITCH expression ... ENDSWITCH.  SWITCH has been consumed
	[[nodiscard]] ast::ASTNodePtr parse_statement_switch( lexer_range &lex_parts,
	                                                      parser_state &state ) {
		auto result = [&] {
			if( peek_reflection( lex_parts, state ) == "typeof" ) {
				// SWITCH std.refl.typeof( expression ): the CASEs are types
				(void)qualified_name(
				  lex_parts, state, std::string( lex_parts.pop_front( ).part ) );
				expect( lex_parts,
				        LexTypes::LeftBracket,
				        "Expected ( after std.refl.typeof" );
				auto sw = daw::make_unique<ast::ASTNodeStatementSwitch>(
				  parse_expression<LexTypes::RightBracket>( lex_parts, state ) );
				expect( lex_parts,
				        LexTypes::RightBracket,
				        "Expected ) at end of std.refl.typeof" );
				sw->on_type = true;
				return sw;
			}
			return daw::make_unique<ast::ASTNodeStatementSwitch>(
			  parse_expression<LexTypes::EndOfLine>( lex_parts, state ) );
		}( );
		expect( lex_parts,
		        LexTypes::EndOfLine,
		        "Expected end of line after SWITCH expression" );
		while( not accept( lex_parts, LexTypes::EndSwitch ) ) {
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			if( accept( lex_parts, LexTypes::Case ) ) {
				auto values = daw::vector<ast::ASTNodeSwitchCaseValuePtr>( );
				std::string binding_name{ };
				bool binding_mutable = false;
				while( true ) {
					// An array type, e.g. Int64[], in a SWITCH on types.  Other types
					// are names, which parse as identifiers
					auto const query = peek_reflection( lex_parts, state );
					bool const array_type =
					  ( lex_parts[0].type == LexTypes::Identifier and
					    lex_parts[1].type == LexTypes::LeftSquareBracket and
					    ( lex_parts[2].type == LexTypes::RightSquareBracket or
					      lex_parts[2].type == LexTypes::Comma ) ) or
					  query == "typeof" or query == "elementtype" or
					  query == "underlying_type" or query == "result_type" or
					  query == "customized_type";
					auto first = ast::ASTNodeExpressionPtr( );
					// CASE V.Alt( x mutable ) is not an expression.  CASE V.Alt( x )
					// reads as a call, which the checking pass takes apart for a VARIANT
					auto const is_mutable_binding = [&]( ) -> bool {
						for( std::size_t k = 0; k + 3 < lex_parts.size( ) and
						                        lex_parts[k].type != LexTypes::EndOfLine;
						     ++k ) {
							if( lex_parts[k].type == LexTypes::LeftBracket and
							    lex_parts[k + 1].type == LexTypes::Identifier and
							    lex_parts[k + 2].type == LexTypes::Mutable and
							    lex_parts[k + 3].type == LexTypes::RightBracket ) {
								return true;
							}
						}
						return false;
					};
					if( array_type ) {
						first = ast::ASTNodeExpressionPtr( parse_type( lex_parts, state ) );
					} else if( values.empty( ) and is_mutable_binding( ) ) {
						first = ast::ASTNodeExpressionPtr( parse_type( lex_parts, state ) );
						expect( lex_parts, LexTypes::LeftBracket, "Expected (" );
						binding_name =
						  expect_identifier( lex_parts, "Expected binding variable name" );
						expect( lex_parts, LexTypes::Mutable, "Expected mutable" );
						binding_mutable = true;
						expect( lex_parts,
						        LexTypes::RightBracket,
						        "Expected ) after binding in CASE" );
					} else {
						first = parse_expression<LexTypes::Comma,
						                         LexTypes::To,
						                         LexTypes::EndOfLine>( lex_parts, state );
					}
					if( accept( lex_parts, LexTypes::To ) ) {
						values.push_back( daw::make_unique<ast::ASTNodeSwitchCaseValue>(
						  std::move( first ),
						  parse_expression<LexTypes::Comma, LexTypes::EndOfLine>(
						    lex_parts, state ) ) );
					} else {
						values.push_back( daw::make_unique<ast::ASTNodeSwitchCaseValue>(
						  std::move( first ) ) );
					}
					if( not accept( lex_parts, LexTypes::Comma ) ) {
						break;
					}
				}
				expect( lex_parts,
				        LexTypes::EndOfLine,
				        "Expected end of line after CASE values" );
				auto body =
				  parse_block<LexTypes::Case, LexTypes::Default, LexTypes::EndSwitch>(
				    lex_parts, state );
				daw_fail_if( body->body.empty( ),
				             "An empty CASE is not allowed.  There is no fallthrough; "
				             "list the values together in one CASE" );
				auto sw_case = daw::make_unique<ast::ASTNodeSwitchCase>(
				  std::move( values ), std::move( body ) );
				sw_case->binding_name = std::move( binding_name );
				sw_case->binding_mutable = binding_mutable;
				result->cases.push_back( std::move( sw_case ) );
				continue;
			}
			if( accept( lex_parts, LexTypes::Default ) ) {
				daw_fail_if( static_cast<bool>( result->default_body ),
				             "A SWITCH can only have one DEFAULT" );
				expect( lex_parts,
				        LexTypes::EndOfLine,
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
	[[nodiscard]] ast::ASTNodePtr parse_statement_try( lexer_range &lex_parts,
	                                                   parser_state &state ) {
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
				c->variable =
				  expect_identifier( lex_parts, "Expected error variable in CATCH" );
				state.add_local( std::string( c->variable ) );
				note_local(
				  state, std::string( c->variable ), token, lex_parts, false );
				if( accept( lex_parts, LexTypes::As ) ) {
					c->type = parse_type( lex_parts, state );
				}
				expect( lex_parts, LexTypes::RightBracket, "Expected ) in CATCH" );
			}
			expect(
			  lex_parts, LexTypes::EndOfLine, "Expected end of line after CATCH" );
			++state.catch_depth;
			c->body =
			  parse_block<LexTypes::Catch, LexTypes::Finally, LexTypes::EndTry>(
			    lex_parts, state );
			--state.catch_depth;
			result->catches.push_back( std::move( c ) );
		}
		if( accept( lex_parts, LexTypes::Finally ) ) {
			expect(
			  lex_parts, LexTypes::EndOfLine, "Expected end of line after FINALLY" );
			result->finally_body = parse_block<LexTypes::EndTry>( lex_parts, state );
		}
		daw_fail_if( result->catches.empty( ) and not result->finally_body,
		             "A TRY needs a CATCH or a FINALLY" );
		expect( lex_parts, LexTypes::EndTry, "Expected ENDTRY" );
		expect_end_of_statement( lex_parts );
		return result;
	}
	/// THROW value, or THROW alone inside a CATCH.  THROW has been consumed
	[[nodiscard]] ast::ASTNodePtr parse_statement_throw( lexer_range &lex_parts,
	                                                     parser_state &state ) {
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
	[[nodiscard]] ast::ASTNodePtr parse_statement_return( lexer_range &lex_parts,
	                                                      parser_state &state ) {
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
	/// TAIL_RETURN call.  TAIL_RETURN has been consumed
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_tail_return( lexer_range &lex_parts, parser_state &state ) {
		daw_fail_if( lex_parts[0].type == LexTypes::EndOfLine or
		               lex_parts[0].type == LexTypes::EndOfFile,
		             "TAIL_RETURN needs a call expression" );
		auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
		  lex_parts, state );
		expect_end_of_statement( lex_parts );
		value->is_musttail_call = true;
		return daw::make_unique<ast::ASTNodeStatementReturn>( std::move( value ),
		                                                      true );
	}
	/// An assignment, target = expression, or an expression such as a call
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_expression( lexer_range &lex_parts, parser_state &state ) {
		// _ = value evaluates it and ignores it
		if( lex_parts.size( ) > 1 and is_word( lex_parts[0], "_" ) and
		    lex_parts[1].type == LexTypes::Equal ) {
			lex_parts.remove_prefix( 2 );
			auto value = parse_expression<LexTypes::EndOfLine, LexTypes::EndOfFile>(
			  lex_parts, state );
			expect_end_of_statement( lex_parts );
			value->is_discarded = true;
			return value;
		}
		auto lhs = parse_unary( lex_parts, state );
		if( accept( lex_parts, LexTypes::Equal ) ) {
			daw_fail_if(
			  not is_assignable( lhs.get( ) ),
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
		auto const raw = is_raw_string( lex_parts[0] );
		auto const text =
		  expect_string( lex_parts, "Expected the assembly after ASM" );
		auto const name = std::format( "__asm.{}", state.asm_count++ );
		auto declare = daw::make_unique<ast::ASTNodeStatementDeclare>(
		  name, ast::DeclareSource::Intrinsic, "asm" );
		// The escapes that separate instructions, and quotes.  Raw text has none
		for( std::size_t n = 0; n < text.size( ); ++n ) {
			if( not raw and text[n] == '\\' and n + 1 < text.size( ) ) {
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
					impl::do_error( std::format(
					  "ASM text knows the escapes \\n, \\t, \\\" and \\\\, not "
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
		while( not lex_parts.empty( ) and
		       lex_parts[0].type == LexTypes::Identifier ) {
			if( is_word( lex_parts[0], "OUTPUTS" ) ) {
				daw_fail_if( not outputs.empty( ) or seen_inputs or
				               not clobbers.empty( ),
				             "OUTPUTS comes first in an ASM statement, once" );
				lex_parts.remove_prefix( );
				expect( lex_parts, LexTypes::LeftBracket, "Expected ( after OUTPUTS" );
				while( true ) {
					auto const variable = expect_identifier(
					  lex_parts, "Expected the variable of an ASM output" );
					expect( lex_parts,
					        LexTypes::Equal,
					        "Expected = after the variable of an ASM output" );
					outputs.push_back( expect_string(
					  lex_parts, "Expected the constraint of an ASM output" ) );
					auto param = daw::make_unique<ast::ASTNodeDeclareParam>(
					  std::format( "out{}", outputs.size( ) ) );
					param->is_mutable = true;
					declare->params.push_back( std::move( param ) );
					call->params.push_back(
					  daw::make_unique<ast::ASTNodeIdentifier>( variable ) );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						continue;
					}
					expect( lex_parts,
					        LexTypes::RightBracket,
					        "Expected , or ) after an ASM output" );
					break;
				}
			} else if( is_word( lex_parts[0], "INPUTS" ) ) {
				daw_fail_if( seen_inputs or not clobbers.empty( ),
				             "INPUTS comes after OUTPUTS in an ASM statement, once" );
				seen_inputs = true;
				lex_parts.remove_prefix( );
				expect( lex_parts, LexTypes::LeftBracket, "Expected ( after INPUTS" );
				while( true ) {
					inputs.push_back( expect_string(
					  lex_parts, "Expected the constraint of an ASM input" ) );
					expect( lex_parts,
					        LexTypes::Equal,
					        "Expected = after the constraint of an ASM input" );
					call->params.push_back(
					  parse_expression<LexTypes::Comma, LexTypes::RightBracket>(
					    lex_parts, state ) );
					declare->params.push_back( daw::make_unique<ast::ASTNodeDeclareParam>(
					  std::format( "in{}", inputs.size( ) ) ) );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						continue;
					}
					expect( lex_parts,
					        LexTypes::RightBracket,
					        "Expected , or ) after an ASM input" );
					break;
				}
			} else if( is_word( lex_parts[0], "CLOBBERS" ) ) {
				daw_fail_if( not clobbers.empty( ),
				             "CLOBBERS comes last in an ASM statement, once" );
				lex_parts.remove_prefix( );
				expect( lex_parts, LexTypes::LeftBracket, "Expected ( after CLOBBERS" );
				while( true ) {
					clobbers.push_back(
					  expect_string( lex_parts, "Expected a name in CLOBBERS" ) );
					if( accept( lex_parts, LexTypes::Comma ) ) {
						continue;
					}
					expect( lex_parts,
					        LexTypes::RightBracket,
					        "Expected , or ) after a CLOBBERS name" );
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
	[[nodiscard]] ast::ASTNodePtr parse_statement( lexer_range &lex_parts,
	                                               parser_state &state ) {
		if( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Identifier and
		    is_word( lex_parts[0], "ASM" ) and
		    lex_parts[1].type == LexTypes::String ) {
			return parse_statement_asm( lex_parts, state );
		}
		if( lex_parts.size( ) > 1 and lex_parts[0].type == LexTypes::Identifier and
		    is_word( lex_parts[0], "SCOPE" ) and
		    ( lex_parts[1].type == LexTypes::EndOfLine or
		      lex_parts[1].type == LexTypes::EndOfFile ) ) {
			lex_parts.remove_prefix( );
			expect_end_of_statement( lex_parts );
			auto block = parse_block<LexTypes::EndScope>( lex_parts, state );
			expect( lex_parts, LexTypes::EndScope, "Expected ENDSCOPE" );
			expect_end_of_statement( lex_parts );
			return block;
		}
		if( is_when_start( lex_parts ) ) {
			lex_parts.remove_prefix( );
			return parse_statement_when( lex_parts, state );
		}
		daw_fail_if( is_when_start( lex_parts, "ELSEWHEN" ),
		             "ELSEWHEN without a WHEN" );
		daw_fail_if( is_word( lex_parts[0], "ENDWHEN" ) and
		               ( lex_parts[1].type == LexTypes::EndOfLine or
		                 lex_parts[1].type == LexTypes::EndOfFile ),
		             "ENDWHEN without a WHEN" );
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
		case LexTypes::ReadOnly: {
			lex_parts.remove_prefix( );
			expect( lex_parts,
			        LexTypes::Var,
			        "READONLY only applies to VAR declarations: READONLY VAR" );
			auto result = parse_statement_var( lex_parts, state );
			daw_fail_if( result->is_pack,
			             "Only a member of a CLASS can be a pack, AS ...Ts" );
			result->is_readonly = true;
			expect_end_of_statement( lex_parts );
			return result;
		}
		case LexTypes::Var: {
			lex_parts.remove_prefix( );
			auto result = parse_statement_var( lex_parts, state );
			daw_fail_if( result->is_pack,
			             "Only a member of a CLASS can be a pack, AS ...Ts" );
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
		case LexTypes::TailReturn:
			lex_parts.remove_prefix( );
			return parse_statement_tail_return( lex_parts, state );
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
		case LexTypes::Variant:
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
		case LexTypes::EndVariant:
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
				impl::do_error( std::format(
				  "{} does not end the block that starts on line {}, which "
				  "needs {} first",
				  block_word( lex_parts[0].type ),
				  state.open_blocks.back( ).second,
				  state.open_blocks.back( ).first ) );
			}
			impl::do_error( std::format( "{} has no block to end",
			                             block_word( lex_parts[0].type ) ) );
		case LexTypes::Unknown:
		case LexTypes::As:
		case LexTypes::At:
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
		case LexTypes::InterpolatedString:
		case LexTypes::InterpolationEnd:
		case LexTypes::InterpolationHole:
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
} // namespace daw::basically::parser::detail
