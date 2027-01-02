// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast.h"
#include "daw/basically/defines.h"
#include "daw/basically/errors.h"
#include "daw/basically/lexer.h"
#include "daw/basically/lexer/lexer_types.h"
#include "daw/basically/parser.h"
#include "daw/basically/parser/parse_float_impl.h"
#include "daw/basically/parser/parser_state.h"

#include <daw/daw_parser_helper_sv.h>
#include <daw/daw_unique_ptr.h>

#include <algorithm>
#include <charconv>
#include <limits>
#include <optional>
#include <string>

namespace daw::basically::parser::detail {
	inline constexpr unsigned prefix_precedence = 2;
	inline constexpr unsigned default_infix_precedence = 4;
	/// That of the binary |
	inline constexpr unsigned bitwise_or_precedence = 8;
	inline constexpr unsigned comparison_precedence = 10;
	inline constexpr unsigned max_precedence =
	  std::numeric_limits<unsigned>::max( );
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
	inline constexpr std::string_view reflection_prefix = "std.refl.";
	inline constexpr std::string_view stack_trace_function =
	  "std.refl.stack_trace";
	/// An OPERATOR of a file, as far as is needed to parse what uses it
	struct operator_declaration {
		std::string name;
		operator_type type;
		std::optional<unsigned> precedence;
	};
	struct file_names {
		std::set<std::string> declared{ };
		std::set<std::string> private_names{ };
		std::vector<operator_declaration> operators{ };
		std::set<std::string> classes{ };
		/// The ALIASes that are only another name, generic and plain
		std::map<std::string, std::pair<std::string, std::string>> type_forwards{ };
		std::map<std::string, std::pair<std::string, std::string>>
		  plain_forwards{ };
	};
	struct unit_names {
		std::set<std::string> namespaces{ };
		std::set<std::string> class_constants{ };
		std::set<std::string> class_aliases{ };
		file_names names{ };
		std::vector<operator_reg_item> operators{ };
	};

	[[nodiscard]] bool is_integer_name( std::string_view name );
	[[nodiscard]] std::string qualified_name( lexer_range &lex_parts,
	                                          parser_state const &state,
	                                          std::string first );
	[[nodiscard]] std::string peek_reflection( lexer_range lex_parts,
	                                           parser_state const &state );
	[[nodiscard]] ast::ASTNodeExpressionReflectionPtr
	parse_reflection( lexer_range &lex_parts, parser_state &state,
	                  std::string const &query );
	[[nodiscard]] bool starts_array_type( lexer_range const &lex_parts );
	[[nodiscard]] bool starts_type_arguments( lexer_range const &lex_parts );
	[[nodiscard]] bool starts_number_argument( lexer_range const &lex_parts );
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionTypeNamePtr>
	parse_type_arguments( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type_suffix( lexer_range &lex_parts, parser_state &state,
	                   ast::ASTNodeExpressionTypeNamePtr type );
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type_members( lexer_range &lex_parts,
	                    ast::ASTNodeExpressionTypeNamePtr type );
	[[nodiscard]] ast::ASTNodeExpressionTypeNamePtr
	parse_type( lexer_range &lex_parts, parser_state &state,
	            bool is_operand = false );
	[[nodiscard]] daw::uint128_t
	parse_prefixed_integer( daw::string_view num_str );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_unsigned_literal( daw::uint128_t u,
	                       NumericSuffix suffix = NumericSuffix::None );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_integer_literal( daw::string_view num_str );
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionPtr>
	parse_call_arguments( lexer_range &lex_parts, parser_state &state,
	                      std::string *first_arg_text = nullptr );
	[[nodiscard]] ast::ASTNodeExpressionPtr parse_primary( lexer_range &lex_parts,
	                                                       parser_state &state );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_alignment( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] daw::vector<ast::ASTNodeExpressionPtr>
	parse_annotations( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_postfix( lexer_range &lex_parts, parser_state &state,
	               ast::ASTNodeExpressionPtr expr );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_binary( lexer_range &lex_parts, parser_state &state, unsigned limit );
	[[nodiscard]] ast::ASTNodeExpressionPtr parse_unary( lexer_range &lex_parts,
	                                                     parser_state &state );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_binary_rest( lexer_range &lex_parts, parser_state &state,
	                   ast::ASTNodeExpressionPtr lhs, unsigned limit );
	[[nodiscard]] bool is_assignable( ast::ASTNodeExpression const *expr );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	negate_expression( ast::ASTNodeExpressionPtr expr, parser_state &state );
	[[nodiscard]] std::string_view block_word( LexTypes t );
	void note_local( parser_state &state, std::string name, LexValue const &token,
	                 lexer_range const &after, bool is_parameter );
	[[nodiscard]] ast::ASTNodeStatementVarPtr
	parse_statement_var( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodeStatementConstPtr
	parse_statement_const( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodeStatementAliasPtr
	parse_statement_alias( lexer_range &lex_parts, parser_state &state,
	                       bool can_be_generic = false );
	[[nodiscard]] ast::ASTNodePtr parse_statement_if( lexer_range &lex_parts,
	                                                  parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	make_break_if( ast::ASTNodeExpressionPtr condition );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_infix( daw::string_view name, ast::ASTNodeExpressionPtr lhs,
	            ast::ASTNodeExpressionPtr rhs, parser_state &state );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	make_call( daw::string_view name, daw::vector<ast::ASTNodeExpressionPtr> args,
	           parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_for( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_for_each( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_while_wend( lexer_range &lex_parts,
	                                 parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_loop_repeat_until( lexer_range &lex_parts,
	                                   parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_loop( lexer_range &lex_parts,
	                                                    parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_switch( lexer_range &lex_parts,
	                                                      parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_try( lexer_range &lex_parts,
	                                                   parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_throw( lexer_range &lex_parts,
	                                                     parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_return( lexer_range &lex_parts,
	                                                      parser_state &state );
	[[nodiscard]] ast::ASTNodePtr
	parse_statement_expression( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement_asm( lexer_range &lex_parts,
	                                                   parser_state &state );
	[[nodiscard]] ast::ASTNodePtr parse_statement( lexer_range &lex_parts,
	                                               parser_state &state );
	[[nodiscard]] std::vector<std::string>
	parse_type_names( lexer_range &lex_parts, parser_state &state,
	                  std::vector<std::string> &numbers,
	                  std::string *pack = nullptr );
	[[nodiscard]] daw::vector<ast::ASTNodeStatementFunctionParamPtr>
	parse_parameters( lexer_range &lex_parts, parser_state &state,
	                  bool allow_by_value = false );
	[[nodiscard]] bool is_macro_keyword( LexValue const &token );
	[[nodiscard]] std::string tokens_text( lexer_range const &before,
	                                       lexer_range const &after );
	void parse_contracts( lexer_range &lex_parts, parser_state &state,
	                      ast::ASTNodeStatementFunctionUser &func );
	void parse_function_body( lexer_range &lex_parts, parser_state &state,
	                          ast::ASTNodeStatementFunctionUser &func,
	                          bool is_macro );
	[[nodiscard]] ast::ASTNodeExpressionPtr
	parse_lambda( lexer_range &lex_parts, parser_state &state, bool is_unsafe );
	void parse_where( lexer_range &lex_parts, parser_state &state,
	                  ast::ASTNodeExpressionPtr &where );
	[[nodiscard]] ast::ASTNodeStatementFunctionUserPtr
	parse_statement_function( lexer_range &lex_parts, parser_state &state,
	                          ast::Access access, bool is_unsafe,
	                          bool is_macro = false, bool is_exported = false );
	[[nodiscard]] std::string parse_operator_name( lexer_range &lex_parts );
	[[nodiscard]] ast::ASTNodeStatementOperatorPtr
	parse_statement_operator( lexer_range &lex_parts, parser_state &state,
	                          bool is_builtin, bool is_unsafe, bool in_class );
	[[nodiscard]] ast::ASTNodeStatementEnumPtr
	parse_statement_enum( lexer_range &lex_parts, parser_state &state );
	void check_class_aliases( ast::ASTNodeStatementClass const &c );
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_class( lexer_range &lex_parts, parser_state &state,
	                       bool is_customizable = false );
	/// CUSTOMIZE Point( of Types ) ... ENDCUSTOMIZE.  CUSTOMIZE has been consumed
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_customize( lexer_range &lex_parts, parser_state &state,
	                           std::string const &name );
	[[nodiscard]] ast::ASTNodeStatementClassPtr
	parse_statement_variant( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] ast::ASTNodeStatementDeclarePtr
	parse_statement_declare( lexer_range &lex_parts, parser_state &state );
	[[nodiscard]] std::vector<std::string>
	names_of_class_aliases( lexer_range lex_parts, std::size_t n );
	void collect_namespaces( lexer_range lex_parts, parser_state &state );
	[[nodiscard]] std::size_t after_function( lexer_range lex_parts,
	                                          std::size_t n );
	void collect_names( lexer_range lex_parts, file_names &result );
	void add_class_locals( lexer_range lex_parts, parser_state &state );
	void add_prefix( ast::ASTNode &node, parser_state const &state );
	bool parse_namespace_alias( lexer_range &lex_parts, parser_state &state );
	void parse_top_level( lexer_range &lex_parts, parser_state &state,
	                      ast::ASTNodeBlock &result, bool is_prelude,
	                      bool in_namespace = false );
	void add_operators( parser_state &state,
	                    std::vector<operator_reg_item> const &operators );
	void parse_unit( sources &all, std::size_t unit,
	                 std::map<std::size_t, unit_names> &parsed,
	                 parser_state &state, ast::ASTNodeBlock &result );
	void register_builtin_operators( parser_state &state );

	// ****************************************************************
	// Precedence.  Lower numbers bind tighter; see the table in
	// doc/functions-and-operators.md
	// ****************************************************************
	[[nodiscard]] constexpr bool is_right_associative( daw::string_view name ) {
		return name == "**";
	}
	// ****************************************************************
	// Token helpers
	// ****************************************************************
	/// An identifier token matching a contextual keyword, such as length in a
	/// declare
	[[nodiscard]] constexpr bool is_word( LexValue const &v,
	                                      daw::string_view word ) {
		return v.type == LexTypes::Identifier and v.part == word;
	}
	/// Whether a WHEN starts here.  when is only a keyword on a line that ends
	/// with THEN, so it can also be a name
	[[nodiscard]] constexpr bool
	is_when_start( lexer_range const &lex_parts,
	                                            daw::string_view word = "when" ) {
		if( lex_parts.empty( ) or not is_word( lex_parts[0], word ) ) {
			return false;
		}
		auto depth = 0;
		for( std::size_t n = 1; n < lex_parts.size( ); ++n ) {
			auto const type = lex_parts[n].type;
			if( type == LexTypes::LeftBracket or
			    type == LexTypes::LeftSquareBracket or
			    type == LexTypes::LeftCurlyBracket ) {
				++depth;
			} else if( type == LexTypes::RightBracket or
			           type == LexTypes::RightSquareBracket or
			           type == LexTypes::RightCurlyBracket ) {
				--depth;
			} else if( depth <= 0 and ( type == LexTypes::EndOfLine or
			                            type == LexTypes::EndOfFile ) ) {
				return lex_parts[n - 1].type == LexTypes::Then;
			}
		}
		return false;
	}
	[[nodiscard]] constexpr bool accept( lexer_range &lex_parts, LexTypes t ) {
		if( lex_parts[0].type == t ) {
			lex_parts.remove_prefix( );
			return true;
		}
		return false;
	}
	/// ... when it is next, before the name of a pack
	[[nodiscard]] constexpr bool accept_ellipsis( lexer_range &lex_parts ) {
		if( lex_parts.size( ) < 4 or lex_parts[0].type != LexTypes::Dot or
		    lex_parts[1].type != LexTypes::Dot or
		    lex_parts[2].type != LexTypes::Dot ) {
			return false;
		}
		lex_parts.remove_prefix( 3 );
		return true;
	}
	constexpr void skip_newlines( lexer_range &lex_parts ) {
		while( accept( lex_parts, LexTypes::EndOfLine ) ) {}
	}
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
	[[nodiscard]] constexpr std::string expect_identifier( lexer_range &lex_parts,
	                                                       char const *message ) {
		if( lex_parts[0].type != LexTypes::Identifier ) {
			auto const &word = lex_parts[0].part;
			daw_fail_if( lexer::is_reserved_word( word ),
			             std::format( "{}, but '{}' is a reserved word",
			                          message,
			                          std::string_view( word ) ) );
			impl::do_error( message );
		}
		return lex_parts.pop_front( ).part;
	}
	/// Whether a token is a raw string literal, R"tag(text)tag"
	[[nodiscard]] constexpr bool is_raw_string( LexValue const &token ) {
		return token.type == LexTypes::String and token.part.starts_with( 'R' );
	}
	/// The contents of a string literal token, without its quotes and, for a
	/// raw one, its R, tags and brackets
	[[nodiscard]] constexpr std::string expect_string( lexer_range &lex_parts,
	                                                   char const *message ) {
		daw_fail_if( lex_parts[0].type != LexTypes::String, message );
		auto const raw = is_raw_string( lex_parts[0] );
		auto s = lex_parts.pop_front( ).part;
		if( raw ) {
			// The text is between R"tag( and )tag"
			auto const open = s.find( '(' );
			auto const tag_size = open - 2;
			return s.substr( open + 1, s.size( ) - open - tag_size - 3 );
		}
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
	/// Splits the front token in two after its first `length` characters.
	/// The slot before the front token has already been consumed and is
	/// reused
	constexpr void split_front_token( lexer_range &lex_parts,
	                                  std::size_t length ) {
		auto whole = lex_parts[0].part;
		auto const line = lex_parts[0].line;
		auto const column = lex_parts[0].column;
		lex_parts.add_prefix( );
		lex_parts[0] = LexValue( LexTypes::Identifier,
		                         daw::string_view( whole ).substr( 0, length ) );
		lex_parts[0].line = line;
		lex_parts[0].column = column;
		lex_parts[1].column = column + static_cast<std::uint32_t>( length );
		lex_parts[1].part = whole.substr( length );
	}
	/// Whether the | that starts or ends the parameters of |x| expression is
	/// next.  It may be joined to the symbols after it, as in || or |-x
	[[nodiscard]] constexpr bool is_bar( LexValue const &token ) {
		return token.type == LexTypes::Identifier and token.part.starts_with( '|' );
	}
	/// Uses the first length characters of a run of symbols, leaving the rest
	constexpr void consume_symbols( lexer_range &lex_parts, std::size_t length ) {
		if( lex_parts[0].part.size( ) == length ) {
			lex_parts.remove_prefix( );
		} else {
			lex_parts[0].part.erase( 0, length );
			lex_parts[0].column += static_cast<std::uint32_t>( length );
		}
	}
	/// The member function that alg_add, alg_sub, alg_mul or alg_div calls,
	/// or empty
	[[nodiscard]] constexpr std::string_view
	algebraic_function( std::string_view name ) {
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
		if( type == operator_type::Infix and
		    not algebraic_function( tok.part ).empty( ) ) {
			// As + and - are, and * and /
			bool const is_additive = tok.part == "alg_add" or tok.part == "alg_sub";
			return operator_reg_item(
			  daw::string_view( tok.part.data( ), tok.part.size( ) ),
			  operator_type::Infix,
			  is_additive ? 4U : 3U );
		}
		if( auto op = state.find_op( tok.part, type ); op ) {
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
	/// A name that starts with a namespace, or an ALIAS of one, is the whole
	/// dotted name, e.g. std.io.File.  first has been consumed
	// ****************************************************************
	// Expressions
	// ****************************************************************
	template<LexTypes... Stops>
	[[nodiscard]] constexpr ast::ASTNodeExpressionPtr
	parse_expression( lexer_range &lex_parts, parser_state &state );
	/// The reflection queries, which are in std.refl
	/// Not a query but a function in the prelude
	/// The std.refl query that the tokens start with, such as "typeof", without
	/// using the tokens, or empty
	/// std.refl.query( ... ), whose name has been used.  Queries about types
	/// take a type, and the others expressions
	/// Whether [], [,] or [const is next, which only follow a type
	/// Whether ( of Type is next, which only follows a generic class's name.
	/// OF is only a keyword there
	/// Whether what is next in ( of ... ) can only be a number.  A name on its
	/// own can be either, which the checking pass knows
	/// ( of Type{, Type...} ), for a generic class's types
	/// The array dimensions that can follow a type, and the type.  Each after
	/// the first makes an array of what is before it: Int32[][] is an array of
	/// Int32[]
	/// The types named through a type, which end with .Name
	/// Type, Type[] or Type[,].  std.refl.typeof( expression ) and
	/// std.refl.elementtype( Type ) are types too.  is_operand is whether a
	/// member of a value of the type can follow, as in x as Type.member
	/// Parse a &H hexadecimal or &B binary integer literal
	/// ( {expression{, expression...}} ).  The ( is at the front
	/// Indexing, calls, member access and AS conversions that follow an
	/// expression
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
		case LexTypes::InterpolatedString:
		case LexTypes::InterpolationEnd:
		case LexTypes::InterpolationHole:
		case LexTypes::Number:
		case LexTypes::Inf:
			break;
		case LexTypes::Unknown:
		case LexTypes::Alias:
		case LexTypes::As:
		case LexTypes::At:
		case LexTypes::Block:
		case LexTypes::Break:
		case LexTypes::Cache:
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
	/// Precedence climbing: consume infix operators that bind at least as
	/// tightly as limit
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
	/// Records where a node's source is
	template<typename Node>
	constexpr void locate( Node &node, std::uint32_t line,
	                       parser_state const &state ) {
		if( node ) {
			node->line = line;
			node->file = state.file;
		}
	}
	/// Where the next token is
	[[nodiscard]] constexpr impl::source_location
	here( lexer_range const &lex_parts, parser_state const &state ) {
		return impl::source_location{
		  lex_parts[0].line, lex_parts[0].column, state.file };
	}
	/// Records where an error about a node is, when nothing more exact has
	template<typename Node>
	constexpr void mark( Node &node, impl::source_location where ) {
		if( node and node->at.line == 0 ) {
			node->at = where;
		}
	}
	/// The words that end blocks, for errors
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
		                                state.statement_line ? state.statement_line
		                                                     : lex_parts[0].line );
		while( ( ( lex_parts[0].type != EndOfBlock ) and ... ) ) {
			if( lex_parts[0].type == LexTypes::EndOfFile ) {
				// The mistake is where the block starts
				auto const &[ends, start] = state.open_blocks.back( );
				auto error = impl::compile_error(
				  std::format( "This block is not ended: the file ends before its {}",
				               ends ),
				  impl::source_location{ start, 0, state.file } );
				error.located = true;
				throw error;
			}
			if( accept( lex_parts, LexTypes::EndOfLine ) ) {
				continue;
			}
			auto const line = lex_parts[0].line;
			state.statement_line = line;
			auto const start = here( lex_parts, state );
			auto statement = parse_statement( lex_parts, state );
			locate( statement, line, state );
			mark( statement, start );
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
	/// VAR ident = expression, or VAR ident AS Type.  VAR has been consumed
	/// CONST ident = expression.  CONST has been consumed
	/// ALIAS identifier = Type, or ALIAS identifier = TYPEOF( expression ).
	/// ALIAS has been consumed
	/// IF expression THEN ... {ELSEIF expression THEN ...} {ELSE ...} ENDIF.
	/// IF or ELSEIF has been consumed
	/// A block followed by IF condition THEN BREAK, for loops that test at the
	/// start or end
	/// An infix operator call, lhs op rhs, using the registered operator
	/// A call to a function by name, such as one defined in the prelude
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
	/// FOREACH element IN group ... NEXT.  FOREACH has been consumed
	/// WHILE condition ... WEND becomes LOOP IF NOT condition THEN BREAK ...
	/// ENDLOOP.  WHILE has been consumed
	/// REPEAT ... UNTIL condition becomes LOOP ... IF condition THEN BREAK
	/// ENDLOOP.  REPEAT has been consumed
	/// LOOP ... ENDLOOP.  LOOP has been consumed
	/// SWITCH expression ... ENDSWITCH.  SWITCH has been consumed
	/// TRY ... CATCH ... FINALLY ... ENDTRY.  TRY has been consumed
	/// THROW value, or THROW alone inside a CATCH.  THROW has been consumed
	/// RETURN {expression}.  RETURN has been consumed
	/// An assignment, target = expression, or an expression such as a call
	/// ASM "template" {OUTPUTS( variable = "constraint", ... )}
	/// {INPUTS( "constraint" = expression, ... )} {CLOBBERS( "name", ... )}
	/// It becomes a call of a generated INTRINSIC "asm", whose outputs are
	/// MUTABLE parameters and inputs read-only ones, so that checking treats
	/// them as any call's.  Its parameters have no types, so it is made for
	/// the operands' types
	/// ( of T{, U...} ) in a declaration: the names of its types.  Empty when
	/// it is not next
	/// ( of T, N AS Int64 CONST ).  numbers gets those that are numbers
	/// ( {ident {AS Type} {MUTABLE} {= default}{, ...}} )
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
	/// FUNCTION( params ) {AS Type} expression, or FUNCTION( params ) {AS
	/// Type} at the end of a line, then a body and ENDFUNCTION.  In the one
	/// line form, target = value assigns, as a statement does, and anything
	/// else is the result
	/// name( params ) {AS Type} ... ENDFUNCTION.  FUNCTION has been consumed
	/// {WHERE expression} at the end of a declaration.  WHERE is only a keyword
	/// there, so it can be a name elsewhere
	/// The name of an operator being declared: a symbol such as + or <=>, a
	/// word such as CONCAT, [] and []=, or () for a call
	/// name( params ) {PRECEDENCE N} {AS Type} ... ENDOPERATOR.  OPERATOR has
	/// been consumed.  Builtin operators are registered by the caller, with
	/// their definition
	/// ENUM name {AS Type}, then a line for each value, name {= number}, and
	/// ENDENUM.  ENUM has been consumed
	/// Nothing else in a class can have the name of one of its ALIASes
	/// CLASS name ... ENDCLASS.  CLASS has been consumed
	/// DECLARE FUNCTION ...  DECLARE has been consumed
	/// The names of the ALIASes of the class whose body n is in, and not of
	/// those in its functions
	/// Operators in the prelude are registered with their definitions
	/// Finds every namespace before parsing, so that a name can be used
	/// before its namespace, and so that a dotted name that starts with one
	/// is known to be a single name
	/// The place after a FUNCTION's body, which starts at n, after the word
	/// FUNCTION.  A lambda in it has an ENDFUNCTION of its own when its
	/// parameters and result type are all of its line
	/// What a file declares at its top level
	/// Finds the names a file declares before it is parsed, so that they can
	/// be used first and in the other files compiled with it.  Mistakes are
	/// left for the parser to find
	/// The names of a class's members, which hide those in its namespace.
	/// CLASS has been consumed
	/// A name declared in a namespace has its name as a prefix.  A class's
	/// constructors are named after it, so they are too
	/// ALIAS name = a namespace, which is not a statement: name then stands
	/// for the namespace in the rest of the source.  Gives whether it was one
	/// Places an error that has no better place at the token parsing stopped
	/// at
	constexpr void locate_at_token( impl::compile_error &e,
	                                lexer_range const &lex_parts,
	                                ast::SourceFile file ) {
		if( e.located ) {
			return;
		}
		if( not lex_parts.empty( ) ) {
			e.where =
			  impl::source_location{ lex_parts[0].line, lex_parts[0].column, file };
		}
		e.where.file = file;
		e.located = true;
	}
	/// An error while parsing is at the token parsing stopped at
	template<typename F>
	constexpr void at_token( lexer_range const &lex_parts, ast::SourceFile file,
	                         F &&parse_them ) {
		try {
			parse_them( );
			// Later passes set their own locations
			impl::error_location = { };
		} catch( impl::compile_error &e ) {
			locate_at_token( e, lex_parts, file );
			throw;
		}
	}
	/// What parsing a file needs of the prelude and the libraries it imports
	/// Parses the files of a unit.  parsed has the units before it, which
	/// include all that it imports
	/// The operators provided by the compiler.  The rest are defined in the
	/// prelude
} // namespace daw::basically::parser::detail
