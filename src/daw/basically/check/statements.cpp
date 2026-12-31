// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

namespace daw::basically::check::detail {
	// ************************************************************
	// Statements
	// ************************************************************
	void checker::check_return( ASTNodeStatementReturn &r ) {
		fail_if( not ctx, "RETURN outside of a function" );
		auto &f = *ctx->function;
		fail_if( r.expression and ( f.is_constructor or f.is_destructor ),
		         "A constructor or destructor cannot RETURN a value" );
		if( not r.expression ) {
			fail_if( static_cast<bool>( f.result_type ),
			         std::format( "RETURN needs a {} value",
			                      type_name( f.checked_result_type ) ) );
			fail_if( f.checked_result_type != nullptr,
			         "Some RETURN statements give a value and others do not" );
			ctx->saw_return_without_value = true;
			return;
		}
		if( not ctx->infer_result ) {
			auto r_t = check_expr( *r.expression, f.checked_result_type );
			if( r.is_tail_return ) {
				if( not r_t and not f.checked_result_type ) {
					r.gives_nothing = true;
					ctx->saw_return_without_value = true;
					return;
				}
				fail_if( r_t != f.checked_result_type,
				         std::format( "TAIL_RETURN requires exact return type match: "
				                      "caller returns {} but callee returns {}",
				                      type_name( f.checked_result_type ),
				                      type_name( r_t ) ) );
				return;
			}
			if( apply_implicit_conversion(
			      r.expression, f.checked_result_type, false ) ) {
				r_t = r.expression->checked_type;
			}
			require_convertible( r_t, f.checked_result_type, "RETURN" );
			return;
		}
		if( r.is_tail_return ) {
			auto t = check_expr( *r.expression, f.checked_result_type );
			if( not t ) {
				fail_if( f.checked_result_type != nullptr,
				         "Some RETURN statements give a value and others do not" );
				r.gives_nothing = true;
				ctx->saw_return_without_value = true;
				return;
			}
			fail_if( ctx->saw_return_without_value,
			         "Some RETURN statements give a value and others do not" );
			if( not f.owner and f.name == "Main" ) {
				auto const int32 = prog.types.get( "Int32" );
				fail_if( t != int32,
				         std::format( "TAIL_RETURN requires exact return type match: "
				                      "Main returns Int32 but callee returns {}",
				                      type_name( t ) ) );
				f.checked_result_type = int32;
				return;
			}
			if( not f.checked_result_type ) {
				f.checked_result_type = t;
				return;
			}
			fail_if(
			  t != f.checked_result_type,
			  std::format( "Without a result type, every RETURN must give the same "
			               "type: {} and {}",
			               type_name( f.checked_result_type ),
			               type_name( t ) ) );
			return;
		}
		fail_if( ctx->saw_return_without_value,
		         "Some RETURN statements give a value and others do not" );
		if( not f.owner and f.name == "Main" ) {
			auto const int32 = prog.types.get( "Int32" );
			auto t = check_expr( *r.expression, int32 );
			if( not t ) {
				fail_if( not dynamic_cast<ASTNodeExpressionFunctionCall const *>(
				           r.expression.get( ) ) and
				           not dynamic_cast<ASTNodeExpressionMethodCall const *>(
				             r.expression.get( ) ) and
				           not dynamic_cast<ASTNodeExpressionCall const *>(
				             r.expression.get( ) ),
				         "RETURN needs a value" );
				r.gives_nothing = true;
				ctx->saw_return_without_value = true;
				return;
			}
			require_convertible( t, int32, "RETURN in Main" );
			f.checked_result_type = int32;
			return;
		}
		if( not f.checked_result_type ) {
			auto t = check_expr( *r.expression, nullptr );
			if( not t ) {
				// RETURN Call( ) of a call that gives no value: the function
				// gives none either
				fail_if( not dynamic_cast<ASTNodeExpressionFunctionCall const *>(
				           r.expression.get( ) ) and
				           not dynamic_cast<ASTNodeExpressionMethodCall const *>(
				             r.expression.get( ) ) and
				           not dynamic_cast<ASTNodeExpressionCall const *>(
				             r.expression.get( ) ),
				         "RETURN needs a value" );
				r.gives_nothing = true;
				ctx->saw_return_without_value = true;
				return;
			}
			f.checked_result_type = t;
			return;
		}
		auto t = check_expr( *r.expression, f.checked_result_type );
		fail_if(
		  t != f.checked_result_type,
		  std::format( "Without a result type, every RETURN must give the same "
		               "type: {} and {}",
		               type_name( f.checked_result_type ),
		               type_name( t ) ) );
	}
	/// Whether an expression is an integer the compiler can work out: literals,
	/// CONSTs, and +, -, *, &, |, ^ and conversions of them
	bool checker::is_constant_integer( ASTNodeExpression const &e ) {
		if( e.checked_type == nullptr or not is_integer( e.checked_type ) ) {
			return false;
		}
		if( dynamic_cast<ASTNodeExpressionValueInteger const *>( &e ) ) {
			return true;
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return is_constant_integer( *b->expression );
		}
		if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
			auto const *c =
			  dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
			return c and is_constant_integer( value_of( c ) );
		}
		if( auto const *call =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
		    call and not call->target ) {
			return call->params.empty( ) or is_constant_integer( *call->params[0] );
		}
		if( auto const *op =
		      dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
		    op and not op->target ) {
			if( not op->left ) {
				return is_one_of( op->identifier, { "-", "+", "!" } ) and
				       is_constant_integer( *op->right );
			}
			return is_one_of( op->identifier, { "+", "-", "*", "&", "|", "^" } ) and
			       is_constant_integer( *op->left ) and
			       is_constant_integer( *op->right );
		}
		return false;
	}
	/// Whether e is a reflection query that gave a value
	bool checker::is_reflection( ASTNodeExpression const &e ) {
		auto const *x = &e;
		while( auto const *b =
		         dynamic_cast<ASTNodeExpressionBracketed const *>( x ) ) {
			x = b->expression.get( );
		}
		auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( x );
		return r and r->value;
	}
	/// The value of a checked Boolean expression when it is known from types
	/// alone: IS, and NOT, AND, OR and XOR whose value IS decides
	std::optional<bool> checker::known_from_types( ASTNodeExpression const &e ) {
		if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( &e );
		    is ) {
			if( is->any_variable or is->variant_index ) {
				return std::nullopt;
			}
			return is->result;
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return known_from_types( *b->expression );
		}
		if( auto const *call =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
		    call and call->known_from_types ) {
			return call->constant_result;
		}
		if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			// std.refl.has_member
			auto const *v =
			  dynamic_cast<ASTNodeExpressionValueBoolean const *>( r->value.get( ) );
			return v ? std::optional<bool>( v->value ) : std::nullopt;
		}
		if( auto const *op =
		      dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
		    op ) {
			if( op->static_value ) {
				return op->static_value;
			}
			// A comparison with a reflection query, such as
			// std.refl.typename( x ) = "Point"
			if( op->left and op->right and
			    is_one_of( op->identifier, { "=", "<>", "<", "<=", ">", ">=" } ) and
			    ( is_reflection( *op->left ) or is_reflection( *op->right ) ) ) {
				if( auto const v = constant_value( e ); v ) {
					return std::get<bool>( *v );
				}
			}
		}
		return std::nullopt;
	}
	/// The value of a checked expression when it is a constant: literals,
	/// The literal of an array CONST that e names, or null
	ASTNodeExpressionArrayLiteral const *
	checker::constant_array( ASTNodeExpression const &e ) {
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e );
		auto const *c =
		  id ? dynamic_cast<ASTNodeStatementConst const *>( id->declaration )
		     : nullptr;
		if( c ) {
			(void)value_of( c );
		}
		if( not c or not c->value->checked_type or
		    not is_fixed_array( c->value->checked_type ) ) {
			return nullptr;
		}
		auto const *v = c->value.get( );
		while( true ) {
			if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( v );
			    b ) {
				v = b->expression.get( );
			} else if( auto const *cv =
			             dynamic_cast<ASTNodeExpressionConvert const *>( v );
			           cv ) {
				v = cv->expression.get( );
			} else {
				break;
			}
		}
		return dynamic_cast<ASTNodeExpressionArrayLiteral const *>( v );
	}
	/// CONSTs, and comparisons of them.  Boolean operators are in
	/// constant_condition
	std::optional<checker::constant>
	checker::constant_value( ASTNodeExpression const &e ) {
		if( auto const *v =
		      dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e );
		    v ) {
			return constant( v->value );
		}
		if( auto const *call =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
		    call and call->constant_result ) {
			return constant( *call->constant_result );
		}
		if( auto const *v =
		      dynamic_cast<ASTNodeExpressionValueInteger const *>( &e );
		    v and ( v->size( ) < 128 or v->is_signed( ) or
		            v->raw_value( ) >> 127U == 0 ) ) {
			// A constant holds up to the highest Int128
			auto const raw = v->raw_value( );
			// raw_value is sign extended for signed types
			return constant(
			  v->is_signed( ) ? static_cast<__int128>( raw )
			                  : static_cast<__int128>( raw & ~daw::uint128_t( 0 ) ) );
		}
		if( auto const *v =
		      dynamic_cast<ASTNodeExpressionValueString const *>( &e );
		    v ) {
			// Text is compared by Unicode's canonical equivalence, which for
			// ASCII is comparing the bytes.  Other text is compared when the
			// program runs
			if( not v->is_ascii ) {
				return std::nullopt;
			}
			return constant( v->units );
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return constant_value( *b->expression );
		}
		if( auto const *v = dynamic_cast<ASTNodeExpressionValueEnum const *>( &e );
		    v and v->decl and active ) {
			active->number_enum( *v->decl );
			return constant( v->decl->values[v->index].number );
		}
		if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( &e );
		    cv and cv->checked_type and is_enum( cv->checked_type ) ) {
			// One that is not a value of the ENUM was an error
			return constant_value( *cv->expression );
		}
		if( auto const *operand = converted_number( e ); operand ) {
			// An integer AS another integer type, when it fits.  One that does not
			// is a precondition violation, or an error for a literal
			auto const t = e.checked_type;
			if( not is_integer( t ) ) {
				return std::nullopt;
			}
			auto const c = constant_value( *operand );
			auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
			if( not v or not integer_fits( *v, t ) ) {
				return std::nullopt;
			}
			return c;
		}
		if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			return constant_value( *r->value );
		}
		if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
			if( auto const *c =
			      dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
			    c ) {
				return constant_value( value_of( c ) );
			}
			return std::nullopt;
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
		    ix ) {
			// An element of an array CONST at constant indices
			if( auto const *a = constant_array( *ix->target ); a ) {
				auto const t = a->checked_type;
				auto flat = __int128{ 0 };
				for( std::size_t n = 0;
				     n < ix->indices.size( ) and n < t->extents.size( );
				     ++n ) {
					auto const k = constant_value( *ix->indices[n] );
					if( not k or not std::holds_alternative<__int128>( *k ) ) {
						return std::nullopt;
					}
					auto const index = std::get<__int128>( *k );
					if( index < 0 or index >= t->extents[n] ) {
						return std::nullopt;
					}
					flat = flat * t->extents[n] + index;
				}
				return constant_value(
				  *a->leaves( )[static_cast<std::size_t>( flat )] );
			}
			return std::nullopt;
		}
		if( auto const *mc =
		      dynamic_cast<ASTNodeExpressionMethodCall const *>( &e );
		    mc and mc->array_method == ArrayMethod::Size and mc->params.empty( ) and
		    mc->object->checked_type and
		    is_fixed_array( mc->object->checked_type ) ) {
			// A fixed array's size is part of its type
			return constant(
			  static_cast<__int128>( fixed_count( mc->object->checked_type ) ) );
		}
		auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
		if( op and not op->left and not op->target and op->identifier == "-" and
		    op->checked_type and is_integer( op->checked_type ) ) {
			// A negative literal is - applied to its magnitude.  The lowest
			// value of a type has no positive one, and negating it wraps, so
			// that is left to the program
			auto const c = constant_value( *op->right );
			auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
			if( not v or not integer_fits( -*v, op->checked_type ) ) {
				return std::nullopt;
			}
			return constant( -*v );
		}
		if( not op or not op->left or not op->right or
		    not is_one_of( op->identifier, { "=", "<>", "<", "<=", ">", ">=" } ) ) {
			// NOT, AND, OR, XOR and IS
			if( auto const c = constant_condition( e ); c ) {
				return constant( *c );
			}
			return std::nullopt;
		}
		auto const &name = op->identifier;
		// Also Int64 arithmetic, such as of the numbers of a class's types
		auto known = []( ASTNodeExpression const &x ) -> std::optional<constant> {
			auto result = constant_value( x );
			if( not result and x.checked_type and
			    x.checked_type->display_name( ) == "Int64" ) {
				if( auto const number = constant_extent( x ); number ) {
					return constant( *number );
				}
			}
			return result;
		};
		auto const l = known( *op->left );
		auto const r = known( *op->right );
		if( not l or not r or l->index( ) != r->index( ) ) {
			return std::nullopt;
		}
		auto const order = *l <=> *r;
		if( name == "=" ) {
			return constant( std::is_eq( order ) );
		}
		if( name == "<>" ) {
			return constant( std::is_neq( order ) );
		}
		if( name == "<" ) {
			return constant( std::is_lt( order ) );
		}
		if( name == "<=" ) {
			return constant( std::is_lteq( order ) );
		}
		if( name == ">" ) {
			return constant( std::is_gt( order ) );
		}
		return constant( std::is_gteq( order ) );
	}
	/// The units of a checked String expression the compiler can work out:
	/// literals, String CONSTs, reflection answers, and + of them
	std::optional<std::string>
	checker::constant_text( ASTNodeExpression const &e ) const {
		if( auto const *v =
		      dynamic_cast<ASTNodeExpressionValueString const *>( &e );
		    v ) {
			return v->units;
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return constant_text( *b->expression );
		}
		if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			return constant_text( *r->value );
		}
		if( auto const *call =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
		    call and call->embedded_file and
		    call->checked_type == prog.string_type ) {
			return prog.embedded_files[*call->embedded_file].bytes;
		}
		if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
			auto const *c =
			  dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
			return c ? constant_text( value_of( c ) ) : std::nullopt;
		}
		auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
		if( op and op->identifier == "+" and op->left and op->right and
		    op->left->checked_type == prog.string_type and
		    op->right->checked_type == prog.string_type ) {
			auto l = constant_text( *op->left );
			auto r = constant_text( *op->right );
			if( l and r ) {
				return *l + *r;
			}
		}
		return std::nullopt;
	}
	/// The value of a checked Boolean expression when it is a constant: TRUE
	/// and FALSE, values known from types, comparisons of constants, and
	/// NOT, AND, OR and XOR of them
	std::optional<bool>
	checker::constant_condition( ASTNodeExpression const &e ) {
		if( auto const *v =
		      dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e );
		    v ) {
			return v->value;
		}
		if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
			auto const *c =
			  dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
			return c ? constant_condition( value_of( c ) ) : std::nullopt;
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return constant_condition( *b->expression );
		}
		if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e );
		    r and r->value ) {
			return constant_condition( *r->value );
		}
		if( auto const *call =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
		    call ) {
			// std.target.has
			return call->constant_result;
		}
		if( auto const k = known_from_types( e ); k ) {
			return k;
		}
		auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
		if( not op ) {
			return std::nullopt;
		}
		if( op->left and op->right and
		    is_one_of( op->identifier, { "=", "<>", "<", "<=", ">", ">=" } ) ) {
			// A comparison of constants, such as std.target.os = "linux"
			auto const v = constant_value( e );
			return v ? std::optional<bool>( std::get<bool>( *v ) ) : std::nullopt;
		}
		if( op->target ) {
			return std::nullopt;
		}
		if( not op->left ) {
			if( op->identifier != "NOT" ) {
				return std::nullopt;
			}
			auto const r = constant_condition( *op->right );
			return r ? std::optional<bool>( not *r ) : std::nullopt;
		}
		auto const l = constant_condition( *op->left );
		auto const r = constant_condition( *op->right );
		auto const &name = op->identifier;
		if( name == "AND" or name == "AND_NSS" ) {
			if( l == false or r == false ) {
				return false;
			}
			return l and r ? std::optional<bool>( true ) : std::nullopt;
		}
		if( name == "OR" or name == "OR_NSS" ) {
			if( l == true or r == true ) {
				return true;
			}
			return l and r ? std::optional<bool>( false ) : std::nullopt;
		}
		if( name == "XOR" and l and r ) {
			return *l != *r;
		}
		return std::nullopt;
	}
	/// Whether a BREAK in n can leave the loop n is in.  BREAKs in nested
	/// loops leave those loops, and a branch whose condition is a constant
	/// is only counted when it can run
	bool checker::can_break( ASTNode const &n ) {
		if( dynamic_cast<ASTNodeStatementBreak const *>( &n ) ) {
			return true;
		}
		if( auto const *b = dynamic_cast<ASTNodeBlock const *>( &n ); b ) {
			for( auto const &item : b->body ) {
				if( can_break( *item ) ) {
					return true;
				}
			}
			return false;
		}
		if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( &n );
		    i ) {
			auto const c = constant_condition( *i->condition );
			return ( c != false and can_break( *i->true_block ) ) or
			       ( c != true and i->false_block and can_break( *i->false_block ) );
		}
		if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( &n );
		    sw ) {
			for( auto const &c : sw->cases ) {
				if( can_break( *c->body ) ) {
					return true;
				}
			}
			return sw->default_body and can_break( *sw->default_body );
		}
		return false;
	}
	/// Whether a LOOP can be left by a BREAK.  RETURN leaves the function,
	/// so it does not make the code after the loop reachable
	bool checker::loop_can_end( ASTNodeStatementLoopLoopEndLoop const &l ) {
		return can_break( *l.loop_body ) or can_break( *l.step_body );
	}
	void checker::warn( std::string message ) {
		if( ctx ) {
			message =
			  std::format( "{}: {}", context_label( *ctx->function ), message );
		}
		for( auto const &w : prog.warnings ) {
			if( w.message == message ) {
				return;
			}
		}
		prog.warnings.push_back(
		  warning{ std::move( message ), impl::error_location } );
	}
	/// A statement that is a call, whose result nothing takes.  Each is warned
	/// of once, however many copies of a generic function have it
	void checker::warn_ignored_result( ASTNodeExpression const &e ) {
		if( e.is_discarded or in_prelude_file( e ) ) {
			return;
		}
		auto const *call = &e;
		while( auto const *b =
		         dynamic_cast<ASTNodeExpressionBracketed const *>( call ) ) {
			call = b->expression.get( );
		}
		auto name = std::string( );
		if( auto const *f =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( call );
		    f ) {
			name = f->identifier;
		} else if( auto const *m =
		             dynamic_cast<ASTNodeExpressionMethodCall const *>( call );
		           m ) {
			name = m->method;
		} else if( not dynamic_cast<ASTNodeExpressionCall const *>( call ) ) {
			return;
		}
		auto message = std::format(
		  "The result of {} is ignored.  Write _ = in front of the call if that is "
		  "meant",
		  name.empty( ) ? std::string( "this call" ) : name );
		auto const where = impl::error_location;
		for( auto const &w : prog.warnings ) {
			if( w.where.file == where.file and w.where.line == where.line and
			    w.message == message ) {
				return;
			}
		}
		prog.warnings.push_back( warning{ std::move( message ), where } );
	}
	/// A CASE value in a SWITCH on types
	TypePtr checker::case_type( ASTNodeSwitchCaseValue &v ) {
		fail_if( static_cast<bool>( v.last ), "A CASE of types cannot be a range" );
		if( auto *name =
		      dynamic_cast<ASTNodeExpressionTypeName *>( v.first.get( ) );
		    name ) {
			return resolve_type( *name );
		}
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( v.first.get( ) );
		auto const t = id ? find_type( id->identifier_name, 0 ) : nullptr;
		fail_if( not t, "A CASE in a SWITCH on types needs a type" );
		fail_if( is_any( t ), "A CASE cannot be Any; use DEFAULT" );
		return t;
	}
	/// SWITCH TYPEOF( expression ): the CASE for its type is chosen now, and
	/// is all that remains.  The others are not checked, as in a generic
	/// function they need not make sense for its types
	void checker::check_switch_typeof( ASTNodeStatementSwitch &sw ) {
		auto const t = check_expr( *sw.expression, nullptr );
		fail_if( not t, "TYPEOF needs an expression with a value" );
		sw.chosen = sw.cases.size( );
		auto seen = std::set<TypePtr>( );
		for( std::size_t n = 0; n < sw.cases.size( ); ++n ) {
			for( auto &v : sw.cases[n]->values ) {
				auto const ct = case_type( *v );
				fail_if(
				  not seen.insert( ct ).second,
				  std::format( "{} is in more than one CASE", type_name( ct ) ) );
				if( ct == t ) {
					sw.chosen = n;
				}
			}
		}
		auto chosen = sw.chosen < sw.cases.size( )
		                ? std::move( sw.cases[sw.chosen]->body )
		                : std::move( sw.default_body );
		sw.cases.clear( );
		sw.default_body = std::move( chosen );
		if( sw.default_body ) {
			check_stmt( *sw.default_body );
		}
	}
	/// SWITCH on an Any: the CASEs are types, and a CASE with one type sees the
	/// variable as that type
	void checker::check_switch_any( ASTNodeStatementSwitch &sw ) {
		sw.any_variable = any_variable( *sw.expression );
		auto const *id =
		  dynamic_cast<ASTNodeIdentifier const *>( sw.expression.get( ) );
		fail_if( not sw.any_variable or not id,
		         "Unexpected Any that is not a CATCH variable" );
		auto seen = std::set<TypePtr>( );
		for( auto &c : sw.cases ) {
			for( auto &v : c->values ) {
				v->type = case_type( *v );
				fail_if(
				  not seen.insert( v->type ).second,
				  std::format( "{} is in more than one CASE", type_name( v->type ) ) );
				// The type is all that is needed
				v->first = nullptr;
			}
			ctx->scopes.emplace_back( );
			if( c->values.size( ) == 1 ) {
				c->narrowed = c->values[0]->type;
				require_unsafe_for( c->narrowed );
				declare( id->identifier_name, c.get( ) );
			}
			check_stmt( *c->body );
			ctx->scopes.pop_back( );
		}
		if( sw.default_body ) {
			check_stmt( *sw.default_body );
		}
	}
	/// The OPERATOR that compares a SWITCH's value, whose type has no
	/// comparisons of its own
	ASTNodeStatementFunctionUser const *
	checker::switch_operator( std::string const &name, ASTNodeExpression *left,
	                          ASTNodeExpression *right, TypePtr t ) {
		auto *f = resolve_call( name, true, { left, right }, nullptr );
		fail_if( f->checked_result_type != prog.types.get( "Boolean" ),
		         std::format( "SWITCH on a {} needs OPERATOR {} to give a Boolean",
		                      type_name( t ),
		                      name ) );
		return f;
	}
	/// SWITCH on an ENUM: without a DEFAULT, the CASEs must have all of its
	/// values, so that adding one shows each SWITCH that needs it
	void checker::check_switch_enum( ASTNodeStatementSwitch &sw, TypePtr t ) {
		auto const &decl = *t->enum_decl;
		number_enum( decl );
		auto seen = std::vector<bool>( decl.values.size( ), false );
		bool all_constant = true;
		auto number_of = [&]( ASTNodeExpression &e ) -> std::optional<__int128> {
			require_convertible( check_expr( e, t ), t, "A CASE value" );
			auto const c = constant_value( e );
			all_constant = all_constant and c.has_value( );
			return c ? std::optional<__int128>( std::get<__int128>( *c ) )
			         : std::nullopt;
		};
		for( auto &c : sw.cases ) {
			for( auto &v : c->values ) {
				auto const first = number_of( *v->first );
				auto const last = v->last ? number_of( *v->last ) : first;
				for( std::size_t n = 0; first and last and n < seen.size( ); ++n ) {
					auto const number = decl.values[n].number;
					if( number < *first or number > *last ) {
						continue;
					}
					fail_if( seen[n],
					         std::format( "{}.{} is in more than one CASE",
					                      decl.name,
					                      decl.values[n].name ) );
					seen[n] = true;
				}
			}
			check_stmt( *c->body );
		}
		if( sw.default_body ) {
			check_stmt( *sw.default_body );
		} else {
			auto missing = std::string( );
			for( std::size_t n = 0; n < seen.size( ); ++n ) {
				if( not seen[n] ) {
					missing += std::format( "{}{}.{}",
					                        missing.empty( ) ? "" : ", ",
					                        decl.name,
					                        decl.values[n].name );
				}
			}
			fail_if( not missing.empty( ),
			         std::format(
			           "SWITCH on ENUM {} has no CASE for {}.  Add {}, or a DEFAULT",
			           decl.name,
			           missing,
			           std::count( seen.begin( ), seen.end( ), false ) == 1
			             ? "it"
			             : "them" ) );
			sw.exhaustive = true;
		}
		sw.constant_cases = all_constant;
		choose_constant_case( sw );
	}
	std::optional<std::size_t>
	checker::find_alternative( class_info &ci, std::string_view name ) {
		ensure_members( ci );
		for( std::size_t i = 0; i < ci.alternatives.size( ); ++i ) {
			if( ci.alternatives[i]->identifier->identifier_name == name ) {
				return i;
			}
		}
		return std::nullopt;
	}
	void checker::check_switch_variant( ASTNodeStatementSwitch &sw,
	                                    class_info &ci ) {
		ensure_members( ci );
		sw.on_variant = true;
		auto seen = std::vector<bool>( ci.alternatives.size( ), false );
		// CASE V.Alt, or CASE V.Alt( x ), which the parser read as a call
		auto resolve_alt = [&]( ASTNodeExpression &expr,
		                        std::string &binding ) -> std::size_t {
			std::string alt_name;
			TypePtr owner_type = nullptr;
			daw::vector<ASTNodeExpressionPtr> const *arguments = nullptr;
			auto of_object = [&]( ASTNodeExpression &object ) {
				if( auto *tn = dynamic_cast<ASTNodeExpressionTypeName *>( &object );
				    tn ) {
					owner_type = resolve_type( *tn );
				} else if( auto const *id =
				             dynamic_cast<ASTNodeIdentifier const *>( &object );
				           id ) {
					owner_type = find_type( id->identifier_name, 0 );
				}
			};
			auto of_name = [&]( std::string const &name ) {
				if( auto const dot = name.rfind( '.' ); dot != std::string::npos ) {
					owner_type = find_type( name.substr( 0, dot ), 0 );
					alt_name = name.substr( dot + 1 );
				}
			};
			if( auto *tn = dynamic_cast<ASTNodeExpressionTypeName *>( &expr ); tn ) {
				if( tn->outer ) {
					owner_type = resolve_type( *tn->outer );
					alt_name = tn->identifier;
				} else {
					of_name( tn->identifier );
				}
			} else if( auto *ma =
			             dynamic_cast<ASTNodeExpressionMemberAccess *>( &expr );
			           ma ) {
				of_object( *ma->object );
				alt_name = ma->member;
			} else if( auto *mc =
			             dynamic_cast<ASTNodeExpressionMethodCall *>( &expr );
			           mc ) {
				of_object( *mc->object );
				alt_name = mc->method;
				arguments = &mc->params;
			} else if( auto *fc =
			             dynamic_cast<ASTNodeExpressionFunctionCall *>( &expr );
			           fc ) {
				of_name( fc->identifier );
				arguments = &fc->params;
			} else if( auto const *id =
			             dynamic_cast<ASTNodeIdentifier const *>( &expr );
			           id ) {
				of_name( id->identifier_name );
			}
			fail_if( owner_type != ci.type or alt_name.empty( ),
			         std::format( "A CASE of SWITCH on VARIANT {} must name an "
			                      "alternative like {}.Name",
			                      ci.decl->name,
			                      ci.decl->name ) );
			auto const idx = find_alternative( ci, alt_name );
			fail_if( not idx,
			         std::format( "VARIANT {} has no alternative {}",
			                      ci.decl->name,
			                      alt_name ) );
			fail_if( seen[*idx],
			         std::format(
			           "{}.{} is in more than one CASE", ci.decl->name, alt_name ) );
			seen[*idx] = true;
			if( arguments ) {
				auto const *id = arguments->size( ) == 1U
				                   ? dynamic_cast<ASTNodeIdentifier const *>(
				                       ( *arguments )[0].get( ) )
				                   : nullptr;
				fail_if(
				  not id or not binding.empty( ),
				  std::format(
				    "CASE {}.{}( ... ) takes only the name to bind its payload to",
				    ci.decl->name,
				    alt_name ) );
				binding = id->identifier_name;
			}
			return *idx;
		};
		for( auto &c : sw.cases ) {
			auto binding = c->binding_name;
			std::size_t idx = 0;
			for( auto &v : c->values ) {
				fail_if( static_cast<bool>( v->last ),
				         "A CASE on a VARIANT cannot use a TO range" );
				idx = resolve_alt( *v->first, binding );
				v->variant_index = idx;
				// Only the index is needed from here on
				auto const line = v->first->line;
				auto const file = v->first->file;
				v->first = daw::make_unique<ASTNodeExpressionValueUInt64>( idx );
				v->first->line = line;
				v->first->file = file;
				v->first->checked_type = prog.types.get( "UInt64" );
			}
			if( binding.empty( ) ) {
				check_stmt( *c->body );
				continue;
			}
			fail_if( c->values.size( ) != 1U,
			         "A CASE with a payload binding can only match one alternative" );
			auto const *alt = ci.alternatives[idx];
			fail_if( alt->is_unit_alternative,
			         std::format( "{}.{} has no payload to bind to {}",
			                      ci.decl->name,
			                      alt->identifier->identifier_name,
			                      binding ) );
			if( c->binding_mutable ) {
				fail_if( constant_root( *sw.expression ),
				         "A CONST cannot be assigned to" );
				fail_if( not lvalue_root( *sw.expression ),
				         "A MUTABLE binding in SWITCH requires switching on a mutable "
				         "variable" );
				fail_if( through_class_element( *sw.expression ),
				         "A MUTABLE binding cannot be of an element of a class, which "
				         "is a copy" );
			}
			sw.keeps_copy = sw.keeps_copy or through_class_element( *sw.expression );
			c->binding_name = binding;
			c->variant_index = idx;
			c->binding_type = alt->checked_type;
			c->binding_source = sw.expression.get( );
			ctx->scopes.emplace_back( );
			declare( c->binding_name, c.get( ) );
			check_stmt( *c->body );
			ctx->scopes.pop_back( );
		}
		if( sw.default_body ) {
			check_stmt( *sw.default_body );
		} else {
			auto missing = std::string( );
			for( std::size_t n = 0; n < seen.size( ); ++n ) {
				if( not seen[n] ) {
					missing +=
					  std::format( "{}{}.{}",
					               missing.empty( ) ? "" : ", ",
					               ci.decl->name,
					               ci.alternatives[n]->identifier->identifier_name );
				}
			}
			fail_if(
			  not missing.empty( ),
			  std::format(
			    "SWITCH on VARIANT {} has no CASE for {}.  Add {}, or a DEFAULT",
			    ci.decl->name,
			    missing,
			    std::count( seen.begin( ), seen.end( ), false ) == 1 ? "it"
			                                                         : "them" ) );
			sw.exhaustive = true;
		}
	}
	void checker::check_switch( ASTNodeStatementSwitch &sw ) {
		if( sw.on_type ) {
			check_switch_typeof( sw );
			return;
		}
		any_allowed = sw.expression.get( );
		auto t = check_expr( *sw.expression, nullptr );
		fail_if( not t, "SWITCH needs a value" );
		if( is_any( t ) ) {
			check_switch_any( sw );
			return;
		}
		if( is_enum( t ) ) {
			check_switch_enum( sw, t );
			return;
		}
		if( auto *vci = class_of( t );
		    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
			check_switch_variant( sw, *vci );
			return;
		}
		if( not is_numeric( t ) and not is_boolean( t ) ) {
			// Compared with its OPERATOR =, and a range with OPERATOR <=
			for( auto &c : sw.cases ) {
				for( auto &v : c->values ) {
					fail_if( not check_expr( *v->first, t ),
					         "A CASE value needs a value" );
					v->equals =
					  switch_operator( "=", sw.expression.get( ), v->first.get( ), t );
					if( v->last ) {
						fail_if( not check_expr( *v->last, t ),
						         "A CASE value needs a value" );
						v->at_least =
						  switch_operator( "<=", v->first.get( ), sw.expression.get( ), t );
						v->at_most =
						  switch_operator( "<=", sw.expression.get( ), v->last.get( ), t );
					}
				}
				check_stmt( *c->body );
			}
			if( sw.default_body ) {
				check_stmt( *sw.default_body );
			}
			choose_constant_case( sw );
			return;
		}
		bool all_constant = is_integer( t );
		for( auto &c : sw.cases ) {
			for( auto &v : c->values ) {
				require_convertible( check_expr( *v->first, t ), t, "A CASE value" );
				all_constant = all_constant and is_constant_integer( *v->first );
				if( v->last ) {
					fail_if( not is_numeric( t ), "A CASE range needs numbers" );
					require_convertible( check_expr( *v->last, t ), t, "A CASE value" );
					all_constant = all_constant and is_constant_integer( *v->last );
				}
			}
			check_stmt( *c->body );
		}
		if( sw.default_body ) {
			check_stmt( *sw.default_body );
		}
		sw.constant_cases = all_constant;
		choose_constant_case( sw );
	}
	/// A SWITCH on a constant whose CASEs are all constants: the CASE is
	/// chosen when compiling, after all of them are checked, and only it is
	/// generated, as for SWITCH TYPEOF
	void checker::choose_constant_case( ASTNodeStatementSwitch &sw ) {
		auto const value = constant_value( *sw.expression );
		if( not value ) {
			return;
		}
		auto chosen = sw.cases.size( );
		for( std::size_t n = 0; n < sw.cases.size( ); ++n ) {
			for( auto const &v : sw.cases[n]->values ) {
				auto const first = constant_value( *v->first );
				auto const last = v->last ? constant_value( *v->last ) : first;
				if( not first or not last or first->index( ) != value->index( ) or
				    last->index( ) != value->index( ) ) {
					return;
				}
				if( chosen == sw.cases.size( ) and *first <= *value and
				    *value <= *last ) {
					chosen = n;
				}
			}
		}
		auto body = chosen < sw.cases.size( ) ? std::move( sw.cases[chosen]->body )
		                                      : std::move( sw.default_body );
		sw.cases.clear( );
		sw.default_body = std::move( body );
		sw.on_type = true;
	}
	/// FOREACH over a class: its size( ) AS Int64 and OPERATOR []( index AS
	/// Int64 ).  Changing the element needs the matching OPERATOR []=
	void checker::check_foreach_class( ASTNodeStatementLoopForEach &fe,
	                                   class_info &ci ) {
		auto const &name = ci.decl->name;
		auto const int64 = prog.types.get( "Int64" );
		if( has_method( ci, "__foreach_at" ) ) {
			// std.HashMap and std.HashSet, whose OPERATOR [] takes a key
			auto const method = [&]( std::string_view wanted ) {
				for( auto *f : ci.methods ) {
					if( f->name == wanted ) {
						ensure_checked( *f );
						return f;
					}
				}
				fail( std::format( "CLASS {} has no {}", name, wanted ) );
			};
			fe.size_function = method( "__foreach_size" );
			fe.has_function = method( "__foreach_has" );
			fe.getter = method( "__foreach_at" );
			fe.element_type = fe.getter->checked_result_type;
			return;
		}
		auto const needs = std::format(
		  "FOREACH over CLASS {} needs FUNCTION size( ) AS "
		  "Int64 and OPERATOR []( index AS Int64 )",
		  name );
		fail_if( not has_method( ci, "size" ), needs );
		fe.size_function = resolve_method( ci, "size", { } );
		fail_if( fe.size_function->checked_result_type != int64, needs );
		ASTNodeStatementFunctionUser *getter = nullptr;
		for( auto *f : ci.getters ) {
			if( f->params.size( ) != 1 ) {
				continue;
			}
			auto const &param = *f->params[0];
			if( param.type and param.checked_type == int64 ) {
				getter = f;
				break;
			}
			if( not getter and ( not param.type or implicitly_convertible(
			                                         int64, param.checked_type ) ) ) {
				getter = f;
			}
		}
		fail_if( not getter, needs );
		check_access(
		  getter->access, ci, std::format( "OPERATOR [] of {}", name ) );
		if( getter->is_generic( ) ) {
			getter = instantiate( *getter, { int64 } );
		} else {
			ensure_checked( *getter );
		}
		fail_if( not getter->checked_result_type,
		         std::format( "OPERATOR [] of CLASS {} needs a result", name ) );
		fe.getter = getter;
		fe.element_type = getter->checked_result_type;
		fe.setter = find_setter( ci, *getter );
	}
	void checker::check_var( ASTNodeStatementVar &v ) {
		auto const &name = v.identifier->identifier_name;
		TypePtr t = v.type ? resolve_type( *v.type ) : nullptr;
		if( v.alignment ) {
			v.requested_alignment =
			  check_alignment( *v.alignment, "Local alignment" );
		}
		if( v.rhs ) {
			auto r = check_expr( *v.rhs, t );
			if( t ) {
				if( apply_implicit_conversion( v.rhs, t, false ) ) {
					r = v.rhs->checked_type;
				}
				require_convertible( r, t, std::format( "VAR {}", name ) );
			} else {
				fail_if( not r, std::format( "VAR {} needs a value", name ) );
				t = r;
			}
		}
		fail_if( not t, std::format( "VAR {} needs a type or a value", name ) );
		if( auto *ci = class_of( prog.types.in_place( t ) ); ci ) {
			ensure_members( *ci );
			fail_if(
			  not v.rhs and not ci->has_default_constructor,
			  std::format( "VAR {} needs a value, as CLASS {} has no constructor "
			               "that takes no arguments",
			               name,
			               ci->decl->name ) );
			ensure_lifetime( *ci, not v.rhs );
		}
		v.checked_type = t;
		require_unsafe_for( t );
		declare( name, &v );
	}
	/// Whether n has a RETURN, or a BREAK or CONTINUE that is not inside a
	/// loop in n, which would leave a FINALLY.  With value_only, only a RETURN
	/// of a value counts, when in_loop is set
	bool checker::leaves( ASTNode const *n, bool in_loop, bool value_only ) {
		if( not n ) {
			return false;
		}
		if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
			return not value_only or r->expression;
		}
		if( dynamic_cast<ASTNodeStatementBreak const *>( n ) or
		    dynamic_cast<ASTNodeStatementContinue const *>( n ) ) {
			return not in_loop;
		}
		if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
			for( auto const &item : b->body ) {
				if( leaves( item.get( ), in_loop, value_only ) ) {
					return true;
				}
			}
			return false;
		}
		if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
		    i ) {
			return leaves( i->true_block.get( ), in_loop, value_only ) or
			       leaves( i->false_block.get( ), in_loop, value_only );
		}
		if( auto const *l =
		      dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n );
		    l ) {
			return leaves( l->loop_body.get( ), true, value_only ) or
			       leaves( l->step_body.get( ), true, value_only );
		}
		if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n );
		    fe ) {
			return leaves( fe->loop_body.get( ), true, value_only );
		}
		if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n );
		    sw ) {
			for( auto const &c : sw->cases ) {
				if( leaves( c->body.get( ), in_loop, value_only ) ) {
					return true;
				}
			}
			return leaves( sw->default_body.get( ), in_loop, value_only );
		}
		if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
			for( auto const &c : t->catches ) {
				if( leaves( c->body.get( ), in_loop, value_only ) ) {
					return true;
				}
			}
			return leaves( t->body.get( ), in_loop, value_only ) or
			       leaves( t->finally_body.get( ), in_loop, value_only );
		}
		return false;
	}
	void checker::check_try( ASTNodeStatementTry &t ) {
		if( ctx ) {
			++ctx->try_depth;
		}
		check_stmt( *t.body );
		if( ctx ) {
			--ctx->try_depth;
		}
		auto seen = std::set<TypePtr>( );
		bool catches_all = false;
		for( auto &c : t.catches ) {
			fail_if( catches_all, "A CATCH that catches anything must be the last" );
			auto ct = TypePtr( nullptr );
			if( c->type ) {
				allow_any = true;
				ct = resolve_type( *c->type );
				allow_any = false;
			}
			if( ct and not is_any( ct ) ) {
				fail_if(
				  not seen.insert( ct ).second,
				  std::format( "There are two CATCH blocks for {}", type_name( ct ) ) );
				c->checked_type = ct;
				c->variable_type = ct;
			} else {
				// Without a type, or AS Any, it catches anything, and its variable
				// is an Any
				catches_all = true;
				c->variable_type = prog.types.get( "std.Any" );
			}
			ctx->scopes.emplace_back( );
			if( not c->variable.empty( ) ) {
				require_unsafe_for( c->checked_type );
				declare( c->variable, c.get( ) );
			}
			ctx->catches.push_back( c.get( ) );
			check_stmt( *c->body );
			ctx->catches.pop_back( );
			ctx->scopes.pop_back( );
		}
		if( t.finally_body ) {
			// A RETURN checks Post before leaving its scopes. FINALLY can
			// still change what the caller sees, including through aliases.
			for( auto &c : ctx->function->contracts ) {
				if( c.post ) {
					c.caller_visible = false;
				}
			}
			fail_if(
			  leaves( t.finally_body.get( ), false ),
			  "A FINALLY cannot RETURN, or BREAK or CONTINUE out of it, as it also "
			  "runs while an error leaves" );
			// THROW without a value in a FINALLY has no error to throw
			auto saved = std::exchange( ctx->catches, { } );
			check_stmt( *t.finally_body );
			ctx->catches = std::move( saved );
		}
	}
	void checker::check_throw( ASTNodeStatementThrow &t ) {
		if( not t.value ) {
			fail_if( ctx->catches.empty( ),
			         "THROW without a value is only allowed inside a CATCH" );
			t.rethrows = ctx->catches.back( );
			return;
		}
		any_allowed = t.value.get( );
		auto const thrown = check_expr( *t.value, nullptr );
		fail_if( not thrown, "THROW needs a value" );
		fail_if( holds_captures( thrown ),
		         "A lambda that captures variables cannot be thrown, as it refers "
		         "to them" );
		if( is_any( thrown ) ) {
			// The original error, with its type, as THROW without a value in
			// its CATCH
			t.rethrows =
			  dynamic_cast<ASTNodeCatch const *>( any_variable( *t.value ) );
			fail_if( not t.rethrows, "Unexpected Any that is not a CATCH variable" );
			return;
		}
		auto &types = prog.thrown_types;
		if( std::find( types.begin( ), types.end( ), thrown ) == types.end( ) ) {
			types.push_back( thrown );
		}
	}
	// Only the declaration immediately before this statement may defer
	// initialization.  No expression evaluating a bound may read an element
	// or run user code while the prefix and suffix are still uninitialized.
	void checker::check_write_promise( ASTNodeExpressionFunctionCall const &call,
	                                   ASTNode const *previous ) {
		auto const *var = dynamic_cast<ASTNodeStatementVar const *>( previous );
		auto const *id =
		  dynamic_cast<ASTNodeIdentifier const *>( call.params[0].get( ) );
		auto *create =
		  var ? dynamic_cast<ASTNodeExpressionIndex *>( var->rhs.get( ) ) : nullptr;
		fail_if( not create or not create->created_element or not id or
		           id->declaration != var,
		         "std.optimization.will_write_promise must immediately follow VAR "
		         "of the same array made with T[count]" );
		fail_if(
		  var->is_readonly,
		  "std.optimization.will_write_promise cannot be used on a READONLY VAR" );
		for( auto n : { 1U, 2U } ) {
			auto const *arg = call.params[n].get( );
			auto const *method =
			  dynamic_cast<ASTNodeExpressionMethodCall const *>( arg );
			auto const *object =
			  method
			    ? dynamic_cast<ASTNodeIdentifier const *>( method->object.get( ) )
			    : nullptr;
			fail_if( not is_untyped_literal( *arg ) and
			           not dynamic_cast<ASTNodeIdentifier const *>( arg ) and
			           not( object and object->declaration == var and
			                method->array_method == ArrayMethod::Size and
			                method->params.empty( ) ),
			         "A will_write_promise bound must be an integer literal, a name "
			         "or the array's size()" );
		}
		create->deferred_initialization = true;
	}
	void checker::order_assignment( ASTNodePtr &statement ) {
		auto *a = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment *>(
		  statement.get( ) );
		if( not a or a->is_loop_step or a->is_ordered ) {
			return;
		}
		auto const unbracketed = []( ASTNodeExpression *e ) {
			while( auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( e ) ) {
				e = b->expression.get( );
			}
			return e;
		};
		/// A literal or a name, which calls nothing
		auto const is_simple = [&]( ASTNodeExpression *e ) {
			e = unbracketed( e );
			return is_untyped_literal( *e ) or
			       dynamic_cast<ASTNodeIdentifier const *>( e );
		};
		// The type of what is indexed, or null for Type[count]
		auto const target_type = [&]( ASTNodeExpressionIndex &ix ) -> TypePtr {
			if( auto const *id =
			      dynamic_cast<ASTNodeIdentifier const *>( ix.target.get( ) );
			    id and not names_a_value( id->identifier_name ) and
			    find_type( id->identifier_name, 0 ) ) {
				return nullptr;
			}
			return check_expr( *ix.target, nullptr );
		};
		// Checking the target's parts here is for writing to it, not reading it
		note_assigned( a->left.get( ) );
		auto *place = unbracketed( a->left.get( ) );
		if( auto *ix = dynamic_cast<ASTNodeExpressionIndex *>( place ); ix ) {
			auto const t = target_type( *ix );
			if( not t or class_of( t ) ) {
				// OPERATOR []= takes the indices and then the value
				return;
			}
		}
		auto const right_is_simple = is_simple( a->right.get( ) );
		auto found = std::vector<ASTNodeExpressionPtr *>( );
		auto const find = [&]( auto const &self, ASTNodeExpression *e ) -> void {
			e = unbracketed( e );
			if( auto *m = dynamic_cast<ASTNodeExpressionMemberAccess *>( e ); m ) {
				self( self, m->object.get( ) );
				return;
			}
			if( auto *m = dynamic_cast<ASTNodeExpressionMethodCall *>( e ); m ) {
				self( self, m->object.get( ) );
				if( m->method == "view" or m->method == "mutable_view" ) {
					for( auto &p : m->params ) {
						found.push_back( &p );
					}
				}
				return;
			}
			auto *ix = dynamic_cast<ASTNodeExpressionIndex *>( e );
			if( not ix ) {
				return;
			}
			self( self, ix->target.get( ) );
			auto const t = target_type( *ix );
			if( not t or is_vector( t ) ) {
				// A lane's number is a constant
				return;
			}
			for( auto &i : ix->indices ) {
				found.push_back( &i );
			}
		};
		find( find, place );
		auto block = daw::make_unique<ASTNodeBlock>( );
		for( auto *slot : found ) {
			auto *index = unbracketed( slot->get( ) );
			if( is_untyped_literal( *index ) or
			    ( right_is_simple and is_simple( index ) ) ) {
				continue;
			}
			// A CONST cannot change, and stays a constant
			if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( index );
			    id ) {
				(void)check_expr( *index, nullptr );
				if( dynamic_cast<ASTNodeStatementConst const *>( id->declaration ) ) {
					continue;
				}
			}
			// A name a program cannot write
			auto const name = std::format( "index.{}", ordered_indices++ );
			auto const line = ( *slot )->line;
			auto const file = ( *slot )->file;
			auto use = daw::make_unique<ASTNodeIdentifier>( name );
			use->line = line;
			use->file = file;
			auto var = daw::make_unique<ASTNodeStatementVar>(
			  daw::make_unique<ASTNodeIdentifier>( name ), std::move( *slot ) );
			var->line = statement->line;
			var->file = statement->file;
			*slot = std::move( use );
			block->append( std::move( var ) );
		}
		if( block->body.empty( ) ) {
			return;
		}
		a->is_ordered = true;
		block->line = statement->line;
		block->file = statement->file;
		block->append( std::move( statement ) );
		statement = std::move( block );
	}
	void checker::check_stmt( ASTNode &n, ASTNode const *preceding ) {
		checked_expressions.clear( );
		auto const here = impl::location_scope( n.line, n.file );
		if( auto *p = dynamic_cast<ASTNodeBlock *>( &n ); p ) {
			ctx->scopes.emplace_back( );
			ASTNode const *previous = nullptr;
			// Which WHEN each statement that one put here came from
			auto from_when = std::map<ASTNode const *, std::size_t>( );
			auto when_count = std::size_t{ 0 };
			// Where the statements start that follow a WHEN's RETURN, BREAK or
			// CONTINUE.  They are checked, as after an IF, and then left out
			auto dead_from = std::optional<std::size_t>( );
			for( std::size_t at = 0; at < p->body.size( ); ++at ) {
				while(
				  at < p->body.size( ) and
				  dynamic_cast<ASTNodeStatementWhen const *>( p->body[at].get( ) ) ) {
					auto const found = from_when.find( p->body[at].get( ) );
					auto const id =
					  found == from_when.end( ) ? ++when_count : found->second;
					for( auto const *added : expand_when( *p, at ) ) {
						from_when[added] = id;
					}
				}
				if( at >= p->body.size( ) ) {
					break;
				}
				auto &item = p->body[at];
				auto const at_item = impl::location_scope( item->line, item->file );
				if( auto *fe =
				      dynamic_cast<ASTNodeStatementLoopForEach *>( item.get( ) );
				    fe ) {
					if( auto *r =
					      dynamic_cast<ASTNodeExpressionReflection *>( fe->group.get( ) );
					    r and
					    ( r->query == "members" or r->query == "all_members" or
					      r->query == "member_functions" or
					      r->query == "all_member_functions" or
					      r->query == "enumerators" or r->query == "alternatives" or
					      r->query == "annotations" or r->query == "constructors" or
					      r->query == "all_constructors" or r->query == "overloads" or
					      r->query == "parameters" or r->query == "member_lines" or
					      r->query == "block_items" ) ) {
						// Copies of the body, one per member, replace the loop
						auto copies = unroll_reflection( *fe, *r );
						copies->line = item->line;
						copies->file = item->file;
						item = std::move( copies );
					}
				}
				if( previous and
				    ( dynamic_cast<ASTNodeStatementReturn const *>( previous ) or
				      dynamic_cast<ASTNodeStatementBreak const *>( previous ) or
				      dynamic_cast<ASTNodeStatementContinue const *>( previous ) ) ) {
					auto const jump = from_when.find( previous );
					auto const here_from = from_when.find( item.get( ) );
					if( jump != from_when.end( ) and
					    ( here_from == from_when.end( ) or
					      here_from->second != jump->second ) ) {
						if( not dead_from ) {
							dead_from = at;
						}
					} else {
						fail( std::format( "This {} comes after a {} and can never run",
						                   node_kind( *item ),
						                   node_kind( *previous ) ) );
					}
				}
				if( auto const *l =
				      dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( previous );
				    l and not loop_can_end( *l ) ) {
					warn(
					  std::format( "This {} comes after a loop that never ends and "
					               "can never run",
					               node_kind( *item ) ) );
				}
				order_assignment( item );
				check_stmt( *item, previous );
				previous = item.get( );
			}
			if( dead_from ) {
				while( p->body.size( ) > *dead_from ) {
					p->body.pop_back( );
				}
			}
			ctx->scopes.pop_back( );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementVar *>( &n ); p ) {
			check_var( *p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementIfElseEndIf *>( &n ); p ) {
			auto const boolean = prog.types.get( "Boolean" );
			binding_allowed = p->condition.get( );
			while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>(
			         binding_allowed ) ) {
				binding_allowed = b->expression.get( );
			}
			auto c = check_expr( *p->condition, boolean );
			fail_if( c != boolean,
			         std::format( "An IF condition must be a Boolean, "
			                      "not {}{}",
			                      type_name( c ),
			                      is_mask( c ) ? ".  std.simd.any and std.simd.all "
			                                     "test a mask's lanes"
			                                   : "" ) );
			auto const *test = p->condition.get( );
			while( auto const *b =
			         dynamic_cast<ASTNodeExpressionBracketed const *>( test ) ) {
				test = b->expression.get( );
			}
			if( auto const *is =
			      dynamic_cast<ASTNodeExpressionIsType const *>( test );
			    is and is->variant_index and not is->binding_name.empty( ) ) {
				if( is->binding_mutable ) {
					fail_if( constant_root( *is->expression ),
					         "A CONST cannot be assigned to" );
					fail_if(
					  not lvalue_root( *is->expression ),
					  "A MUTABLE binding in IS requires testing a mutable variable" );
					fail_if( through_class_element( *is->expression ),
					         "A MUTABLE binding cannot be of an element of a class, "
					         "which is a copy" );
				}
				p->keeps_copy = through_class_element( *is->expression );
				p->variant_binding_name = is->binding_name;
				p->variant_binding_mutable = is->binding_mutable;
				p->variant_binding_expr = is->expression.get( );
				p->variant_binding_index = *is->variant_index;
				p->narrowed = is->binding_type;
				ctx->scopes.emplace_back( );
				declare( p->variant_binding_name, p );
				check_stmt( *p->true_block );
				ctx->scopes.pop_back( );
				if( p->false_block ) {
					check_stmt( *p->false_block );
				}
				return;
			}
			if( auto const *is =
			      dynamic_cast<ASTNodeExpressionIsType const *>( test );
			    is and is->any_variable ) {
				// IF e IS T, where e is an Any: e has type T in the true branch
				auto const *id =
				  dynamic_cast<ASTNodeIdentifier const *>( is->expression.get( ) );
				fail_if( not id, "Unexpected Any that is not a CATCH variable" );
				p->any_variable = is->any_variable;
				p->narrowed = is->tested;
				require_unsafe_for( p->narrowed );
				ctx->scopes.emplace_back( );
				declare( id->identifier_name, p );
				check_stmt( *p->true_block );
				ctx->scopes.pop_back( );
				if( p->false_block ) {
					check_stmt( *p->false_block );
				}
				return;
			}
			if( auto const k = known_from_types( *p->condition ); k ) {
				// The branch not taken is discarded without being checked, so
				// generic code can use operations only some types have
				p->static_condition = k;
				if( *p->static_condition ) {
					check_stmt( *p->true_block );
				} else if( p->false_block ) {
					check_stmt( *p->false_block );
				}
				return;
			}
			check_stmt( *p->true_block );
			if( p->false_block ) {
				check_stmt( *p->false_block );
			}
			// A constant condition, such as std.target.arch = "x86_64": both
			// branches are checked, but only the one taken is generated, so
			// the other can hold another target's assembly
			p->static_condition = constant_condition( *p->condition );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementLoopLoopEndLoop *>( &n ); p ) {
			check_stmt( *p->loop_body );
			check_stmt( *p->step_body );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementLoopForEach *>( &n ); p ) {
			auto t = check_expr( *p->group, nullptr );
			if( auto *ci = t ? class_of( t ) : nullptr; ci ) {
				check_foreach_class( *p, *ci );
			} else if( t and is_fixed_array( t ) ) {
				// Every element, with the last index changing fastest
				p->element_type = prog.types.element_of( t );
			} else {
				fail_if( not t or not is_array( t ),
				         std::format(
				           "FOREACH needs an array, or a CLASS with FUNCTION size( ) "
				           "AS Int64 and OPERATOR []( index AS Int64 ), not a {}",
				           type_name( t ) ) );
				// Every element, with the last index changing fastest
				p->element_type = prog.types.element_of( t );
			}
			// A group reached through an element of a class is a copy, so the
			// loop keeps it
			auto const *root = lvalue_root( *p->group );
			p->group_is_variable =
			  root and not dynamic_cast<ASTNodeStatementConst const *>( root ) and
			  not through_class_element( *p->group );
			// The element only exists for the loop body
			ctx->scopes.emplace_back( );
			declare( p->element, p );
			check_stmt( *p->loop_body );
			ctx->scopes.pop_back( );
			return;
		}
		if( dynamic_cast<ASTNodeStatementBreak *>( &n ) or
		    dynamic_cast<ASTNodeStatementContinue *>( &n ) ) {
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementReturn *>( &n ); p ) {
			check_return( *p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementSwitch *>( &n ); p ) {
			check_switch( *p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementTry *>( &n ); p ) {
			check_try( *p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementThrow *>( &n ); p ) {
			check_throw( *p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementAlias *>( &n ); p ) {
			if( not p->type_params.empty( ) ) {
				// Registered before anything, and checked where it is used
				return;
			}
			auto const &name = p->identifier->identifier;
			auto &s = ctx ? ctx->scopes.back( ) : globals;
			fail_if( s.find_name( name ) != nullptr or s.has_alias( name ),
			         std::format( "{} is already declared in this scope", name ) );
			// In a block, it can have the name of something outside it
			fail_if( not ctx and ( generic_aliases.contains( name ) or
			                       generic_classes.contains( name ) or
			                       find_type( name, 0 ) != nullptr ),
			         std::format( "ALIAS {}: {} is already a type", name, name ) );
			auto const *named =
			  dynamic_cast<ASTNodeExpressionTypeName const *>( p->aliased_to.get( ) );
			if( named and named->rank == 0 and not named->element and
			    not named->outer and not named->computed and
			    named->type_args.empty( ) and
			    not find_type( named->identifier, 0 ) ) {
				// Not a type, so a function.  At the top level, the functions are
				// not known yet, so it is checked once they are
				s.function_aliases.emplace_back( p->identifier->identifier,
				                                 function_alias( named->identifier ) );
				if( ctx ) {
					check_function_alias( p->identifier->identifier,
					                      s.function_aliases.back( ).second );
				}
				return;
			}
			auto t = resolve_type( *p->aliased_to );
			s.aliases.emplace_back( p->identifier->identifier, t );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeStatementConst *>( &n ); p ) {
			// A class's CONST can use the class's others by name
			auto saved_owner = std::exchange(
			  const_owner, p->owner.empty( ) ? const_owner : p->owner );
			if( p->alignment ) {
				p->requested_alignment =
				  check_alignment( *p->alignment, "Constant alignment" );
			}
			auto const declared = p->type ? resolve_type( *p->type ) : nullptr;
			auto t = check_expr( *p->value, declared );
			const_owner = std::move( saved_owner );
			fail_if( not t, std::format( "CONST {} needs a value", p->name ) );
			if( declared and t != declared ) {
				require_convertible( t, declared, std::format( "CONST {}", p->name ) );
				(void)apply_implicit_conversion( p->value, declared, false );
				t = declared;
			}
			if( p->requested_alignment != 0 ) {
				auto const natural =
				  type_alignment( is_array( t ) ? prog.types.element_of( t ) : t );
				fail_if( p->requested_alignment < natural,
				         std::format(
				           "Constant alignment {} is less than the type alignment {}",
				           p->requested_alignment,
				           natural ) );
			}
			if( t == prog.types.get( "Int64" ) and not plain_constant( *p->value ) ) {
				if( auto const known = constant_extent( *p->value ); known ) {
					// Simple enough to not need code
					auto literal = daw::make_unique<ast::ASTNodeExpressionValueInt64>(
					  static_cast<std::int64_t>( *known ) );
					literal->checked_type = t;
					literal->line = p->value->line;
					literal->file = p->value->file;
					p->value = std::move( literal );
				}
			}
			// A value that is not already a constant is worked out now
			bool const constant = t == prog.string_type
			                        ? constant_text( *p->value ).has_value( )
			                      : is_embedded_file( *p->value ) ? true
			                      : is_array( t ) or is_fixed_array( t )
			                        ? constant_array_literal( *p->value )
			                        : plain_constant( *p->value );
			if( not constant and options and options->evaluate ) {
				// Worked out when its value is needed, or with the others at the
				// end.  What stops it is an error now
				(void)evaluable(
				  *p->value, t, std::format( "CONST {}", p->name ), false );
				add_pending_constant( pending_constant{
				  p, t, ctx ? ctx->function : nullptr, impl::error_location } );
				if( is_array( t ) ) {
					// Its type is a fixed array of its size, which its uses need
					force( *p );
				}
			} else {
				finish_constant( p, t, false );
			}
			declare( p->name, p );
			return;
		}
		if( auto *p = dynamic_cast<ASTNodeExpression *>( &n ); p ) {
			auto const *saved = std::exchange( statement_expression, p );
			auto const value_type = check_expr( *p, nullptr );
			statement_expression = saved;
			if( value_type ) {
				warn_ignored_result( *p );
			}
			if( auto const *call =
			      dynamic_cast<ASTNodeExpressionFunctionCall const *>( p );
			    call and call->target and
			    call->target->intrinsic == "will_write_promise" ) {
				check_write_promise( *call, preceding );
			}
			return;
		}
		fail(
		  std::format( "A {} statement is not supported yet", node_kind( n ) ) );
	}
	// ************************************************************
	// Program
	// ************************************************************
	void checker::check_main( ) {
		auto mains = std::vector<ASTNodeStatementFunctionUser *>( );
		for( auto const &c : callables ) {
			if( not c.is_operator and c.name == "Main" ) {
				mains.push_back( c.function );
			}
		}
		fail_if( mains.size( ) > 1, "A program has exactly one Main" );
		if( mains.empty( ) ) {
			return;
		}
		auto &m = *mains.front( );
		fail_if( static_cast<bool>( m.where ), "Main cannot have a WHERE" );
		fail_if( m.is_macro,
		         "Main cannot be a MACRO, as it is where the program starts" );
		auto const string_arr = prog.types.get( "std.String", 1 );
		auto const cstring_arr = find_type( "std.CString", 1 );
		auto const int32 = prog.types.get( "Int32" );
		bool const takes_cstrings =
		  m.params.size( ) == 1 and m.params[0]->type and cstring_arr and
		  m.params[0]->checked_type == cstring_arr and not m.params[0]->is_mutable;
		bool const params_ok = m.params.empty( ) or takes_cstrings or
		                       ( m.params.size( ) == 1 and m.params[0]->type and
		                         m.params[0]->checked_type == string_arr and
		                         not m.params[0]->is_mutable );
		bool const result_ok =
		  not m.result_type or
		  ( m.checked_result_type and
		    implicitly_convertible( m.checked_result_type, int32 ) );
		fail_if( not params_ok or not result_ok,
		         "Main must be FUNCTION Main( ) or FUNCTION Main( args AS String[] "
		         "/ std.CString[] ), "
		         "returning nothing or a type implicitly convertible to Int32" );
		if( takes_cstrings ) {
			prog.borrowed_arrays.insert( prog.types.get( "Byte", 1 ) );
		}
		prog.main = &m;
	}
	/// Only some of what a LIB declaration can say is supported so far
	void
	checker::check_lib_declaration( ASTNodeStatementDeclare const &d ) const {
		auto unsupported = [&]( bool condition, std::string_view what ) {
			fail_if( condition,
			         std::format(
			           "DECLARE FUNCTION {}: {} not supported yet", d.name, what ) );
		};
		auto is_named = []( auto const &type, std::string_view name ) {
			return type and type->identifier == name;
		};
		bool const c_string_result = is_named( d.result_type, "std.CString" );
		fail_if(
		  c_string_result and not d.result_length.empty( ),
		         std::format(
		           "DECLARE FUNCTION {}: a std.CString result ends at its 0, so it "
		           "has no LENGTH",
		               d.name ) );
		fail_if(
		  d.result_type and d.result_type->rank > 0 and d.result_length.empty( ),
		  std::format( "DECLARE FUNCTION {}: an array result needs LENGTH and the "
		               "parameter that has its number of elements",
		               d.name ) );
		fail_if( ( not d.result_type or d.result_type->rank == 0 ) and
		           not c_string_result and
		           ( not d.result_length.empty( ) or not d.free_function.empty( ) ),
		         std::format(
		           "DECLARE FUNCTION {}: LENGTH and FREE only apply to an array "
		           "or std.CString result",
		           d.name ) );
		auto check_type = [&]( auto const &type ) {
			unsupported( is_named( type, "WString" ), "WString is" );
		};
		check_type( d.result_type );
		for( auto const &p : d.params ) {
			check_type( p->type );
			bool const c_string = is_named( p->type, "std.CString" );
			unsupported( c_string and p->type->rank > 0,
			             "arrays of std.CString are" );
			fail_if( c_string and p->is_mutable and p->capacity_param.empty( ),
			         std::format(
			    "DECLARE FUNCTION {}: the MUTABLE std.CString {} needs CAPACITY "
			    "and the parameter with the number of units C can write",
			           d.name,
			           p->name ) );
			fail_if(
			  not p->capacity_param.empty( ) and not( c_string and p->is_mutable ),
			  std::format( "DECLARE FUNCTION {}: CAPACITY only applies to a MUTABLE "
				             "std.CString, not {}",
				             d.name,
			               p->name ) );
			fail_if( not p->length_param.empty( ) and c_string and p->is_mutable,
			         std::format(
			    "DECLARE FUNCTION {}: the MUTABLE std.CString {} has a CAPACITY, "
			    "not a LENGTH",
			           d.name,
			           p->name ) );
			fail_if( not p->length_param.empty( ) and not c_string and
			           ( not p->type or p->type->rank == 0 ),
			         std::format(
			    "DECLARE FUNCTION {}: LENGTH applies to an array or std.CString, "
			    "not {}",
			           d.name,
			           p->name ) );
		}
	}
	/// A DECLAREd function as a function with no body, so that calls,
	/// generic instances and code generation treat it like any other
	ASTNodeStatementFunctionUser *
	checker::make_declared( ASTNodeStatementDeclare const &d ) {
		bool const is_lib = d.source == DeclareSource::Lib;
		if( is_lib ) {
			check_lib_declaration( d );
		}
		auto f = daw::make_unique<ASTNodeStatementFunctionUser>( d.name );
		f->line = d.line;
		f->file = d.file;
		auto extra = declared_extra{ d.result_length, d.free_function, { }, {} };
		// A parameter that is another's LENGTH is filled in, so callers do
		// not pass it
		auto lengths = std::map<std::string, std::string>( );
		for( auto const &p : d.params ) {
			if( not p->length_param.empty( ) ) {
				fail_if( lengths.contains( p->length_param ),
				         std::format(
				           "DECLARE FUNCTION {}: {} is the LENGTH of two parameters",
				           d.name,
				           p->length_param ) );
				lengths[p->length_param] = p->name;
			}
			if( not p->capacity_param.empty( ) ) {
				extra.capacities.emplace_back( p->name, p->capacity_param );
			}
		}
		for( std::size_t position = 0; position < d.params.size( ); ++position ) {
			auto const &p = d.params[position];
			if( auto it = lengths.find( p->name ); it != lengths.end( ) ) {
				fail_if(
				  p->is_mutable,
				  std::format( "DECLARE FUNCTION {}: the LENGTH parameter {} cannot be "
				               "MUTABLE",
				               d.name,
				               p->name ) );
				extra.lengths.push_back(
				  { position, p->name, it->second, clone_node( p->type ) } );
				lengths.erase( it );
				continue;
			}
			auto param = daw::make_unique<ASTNodeStatementFunctionParam>( p->name );
			param->type = clone_node( p->type );
			param->is_mutable = p->is_mutable;
			param->by_value = p->by_value;
			param->is_type = p->is_type;
			param->is_const = p->is_type;
			param->default_value = clone_node( p->default_value );
			if( p->callback ) {
				fail_if(
				  not is_lib or p->is_mutable or p->by_value or p->default_value,
				  std::format(
				    "DECLARE FUNCTION {}: CFUNCTION is a read-only parameter of a LIB "
				    "function with no default value, not {}",
				    d.name,
				    p->name ) );
				param->callback = p->callback->clone( );
				f->params.push_back( std::move( param ) );
				continue;
			}
			fail_if( p->by_value and ( not is_lib or p->is_mutable or not p->type or
			                           p->type->rank > 0 ),
			         std::format(
			           "DECLARE FUNCTION {}: BYVALUE applies to a read-only class "
			           "parameter of a LIB function, not {}",
			           d.name,
			           p->name ) );
			if( is_lib and param->type->identifier == "std.CString" ) {
				param->type =
				  daw::make_unique<ASTNodeExpressionTypeName>( "std.String", 0U );
				param->is_c_string = true;
			}
			f->params.push_back( std::move( param ) );
		}
		fail_if( not lengths.empty( ),
		         std::format(
		           "DECLARE FUNCTION {}: there is no parameter {} to be the LENGTH "
		           "of {}",
		           d.name,
		           lengths.empty( ) ? "" : lengths.begin( )->first,
		           lengths.empty( ) ? "" : lengths.begin( )->second ) );
		f->result_type = clone_node( d.result_type );
		if( is_lib and f->result_type and
		    f->result_type->identifier == "std.CString" ) {
			f->result_type =
			  daw::make_unique<ASTNodeExpressionTypeName>( "std.String", 0U );
			f->foreign_c_string_result = true;
		}
		if( is_lib ) {
			f->foreign_name = d.c_name.empty( ) ? d.name : d.c_name;
			f->foreign_library = d.source_name;
			declared_extras[f.get( )] = std::move( extra );
		} else {
			f->intrinsic = d.source_name;
			f->asm_template = d.asm_template;
			f->asm_constraints = d.asm_constraints;
		}
		f->body = daw::make_unique<ASTNodeBlock>( );
		auto *result = f.get( );
		prog.intrinsics.push_back( std::move( f ) );
		return result;
	}
} // namespace daw::basically::check::detail
