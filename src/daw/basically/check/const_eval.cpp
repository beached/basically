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
	// Compile-time evaluation
	// ************************************************************
	/// The value of arithmetic on integer literals, or nothing when a step of
	/// it divides by zero or does not fit its type
	std::optional<__int128> checker::literal_value( ASTNodeExpression const &e ) {
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return literal_value( *b->expression );
		}
		auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		if( not op ) {
			auto const c = constant_value( e );
			auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
			return v ? std::optional( *v ) : std::nullopt;
		}
		auto const left =
		  op->left ? literal_value( *op->left ) : std::optional<__int128>( 0 );
		auto const right = literal_value( *op->right );
		if( not left or not right or not e.checked_type or
		    not is_integer( e.checked_type ) ) {
			return std::nullopt;
		}
		auto result = __int128{ 0 };
		bool too_big = false;
		if( op->identifier == "+" ) {
			too_big = __builtin_add_overflow( *left, *right, &result );
		} else if( op->identifier == "-" ) {
			too_big = __builtin_sub_overflow( *left, *right, &result );
		} else if( op->identifier == "*" ) {
			too_big = __builtin_mul_overflow( *left, *right, &result );
		} else if( *right == 0 or *right == -1 ) {
			// The lowest value divided by -1 does not fit
			if( *right == 0 or
			    __builtin_sub_overflow( __int128{ 0 }, *left, &result ) or
			    not integer_fits( result, e.checked_type ) ) {
				return std::nullopt;
			}
			result = op->identifier == "/" ? result : 0;
		} else {
			result = op->identifier == "/" ? *left / *right : *left % *right;
		}
		return too_big or not integer_fits( result, e.checked_type )
		         ? std::nullopt
		         : std::optional( result );
	}
	/// Whether an untyped literal has a value: arithmetic on integers can
	/// divide by zero or not fit, which running it while compiling reports
	bool checker::literal_has_value( ASTNodeExpression const &e ) {
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return literal_has_value( *b->expression );
		}
		auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		if( not op or ( not op->left and not ast::dyn_cast<ASTNodeExpressionOperatorCall>(
		                         op->right.get( ) ) ) ) {
			// A literal, or a negative one, was checked to fit
			return true;
		}
		if( e.checked_type and is_integer( e.checked_type ) ) {
			return literal_value( e ).has_value( );
		}
		return ( not op->left or literal_has_value( *op->left ) ) and
		       literal_has_value( *op->right );
	}
	/// Whether a CONST's value is a constant already, so it is not worked out
	/// while compiling: a literal, a CONST of one, or AS of one
	bool checker::plain_constant( ASTNodeExpression const &e ) const {
		if( is_untyped_literal( e ) ) {
			return literal_has_value( e );
		}
		if( ast::dyn_cast<ASTNodeExpressionValue>( &e ) or constant_value( e ) or constant_condition( e ) ) {
			return true;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return plain_constant( *b->expression );
		}
		auto const *operand = converted_number( e );
		if( operand and is_integer( e.checked_type ) and operand->checked_type and
		    is_numeric( operand->checked_type ) ) {
			// One that does not fit is a precondition violation, which running it
			// while compiling reports
			auto const value = literal_value( *operand );
			return value and integer_fits( *value, e.checked_type );
		}
		if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( &e ); cv ) {
			return plain_constant( *cv->expression );
		}
		if( operand ) {
			return plain_constant( *operand );
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e );
		    r and r->value ) {
			return plain_constant( *r->value );
		}
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			auto const *c = ast::dyn_cast<ASTNodeStatementConst>( i->declaration );
			return c and plain_constant( value_of( c ) );
		}
		return false;
	}
	/// Whether a value is an array literal whose elements are constants
	bool checker::constant_array_literal( ASTNodeExpression const &e ) {
		auto const *literal = &e;
		while( true ) {
			if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( literal );
			    b ) {
				literal = b->expression.get( );
			} else if( auto const *cv =
			             ast::dyn_cast<ASTNodeExpressionConvert>( literal );
			           cv ) {
				literal = cv->expression.get( );
			} else {
				break;
			}
		}
		auto const *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( literal );
		if( not a ) {
			return false;
		}
		auto const leaves = a->leaves( );
		return std::all_of(
		  leaves.begin( ), leaves.end( ), []( auto const *element ) {
			  return constant_element( *element );
		  } );
	}
	/// The classes that cannot be part of an evaluation now, as their members
	/// are being checked
	void checker::find_incomplete( ) {
		prog.incomplete.clear( );
		for( auto &[t, ci] : prog.classes ) {
			if( not is_complete( ci ) ) {
				prog.incomplete.insert( t );
			}
		}
	}
	/// Code is generated for every checked function, which needs the members of
	/// the classes it takes and gives.  A generic class that is only named, not
	/// made, does not have them yet
	void checker::ensure_signature_members( ) {
		auto ensure = [&]( TypePtr t ) {
			if( not t ) {
				return;
			}
			auto const it = prog.classes.find( prog.types.innermost( t ) );
			if( it == prog.classes.end( ) ) {
				return;
			}
			if( auto const st = member_states.find( &it->second );
			    st == member_states.end( ) or st->second == CheckState::NotStarted ) {
				ensure_members( it->second );
			}
		};
		// By index, as this can check more functions
		for( std::size_t n = ensured_signature_functions;
		     n < prog.functions.size( );
		     ++n ) {
			auto const *f = prog.functions[n];
			ensure( f->checked_result_type );
			for( auto const &p : f->params ) {
				ensure( p->checked_type );
			}
		}
		ensured_signature_functions = prog.functions.size( );
	}
	/// A class's object functions copy and destroy its members, so their classes
	/// have to be made too.  A generic class that is only named, such as the
	/// element of an array member, is not yet
	void checker::ensure_member_classes( class_info const &ci ) {
		for( auto const *m : ci.members ) {
			if( not m->checked_type ) {
				continue;
			}
			if( auto *member = class_of( prog.types.innermost( m->checked_type ) );
			    member ) {
				auto const st = member_states.find( member );
				if( st == member_states.end( ) or
				    st->second == CheckState::NotStarted ) {
					ensure_members( *member );
				}
			}
		}
	}
	/// What code generation needs of the program so far, so that what has
	/// been checked can run: every class complete, and the analyses of the
	/// functions checked.  They run again, on the whole program, at the end
	std::vector<evaluation>
	checker::run_evaluation( std::vector<ASTNode const *> const &expressions ) {
		while( true ) {
			prepare_evaluation( expressions );
			// A function with an error has no code to run
			if( not failed_functions.empty( ) ) {
				for( auto const *f : reachable_functions( expressions ) ) {
					if( failed_functions.contains( f ) ) {
						throw skipped_check{ };
					}
				}
			}
			prog.analysed = &analysed;
			prog.unanalysed = nullptr;
			auto results = options->evaluate( prog, expressions );
			prog.analysed = nullptr;
			prog.incomplete.clear( );
			if( not prog.unanalysed ) {
				return results;
			}
			// Each time round has one more, so this ends
			daw_fail_if( not implicitly_called.insert( prog.unanalysed ).second,
			             "Unexpected unanalysed function" );
		}
	}
	std::set<ASTNodeStatementFunctionUser const *> checker::reachable_functions(
	  std::vector<ASTNode const *> const &expressions ) {
		auto result = std::set<ASTNodeStatementFunctionUser const *>( );
		auto pending = std::vector<ASTNodeStatementFunctionUser const *>( );
		auto unused = type_set( );
		auto walk = throw_walk( );
		walk.slot = &unused;
		walk.callees = &pending;
		auto look = [&]( ASTNode const *n ) {
			throws_of( n, unused, walk );
		};
		for( auto const *e : expressions ) {
			look( e );
		}
		// What runs without a call that is written
		for( auto const *f : implicitly_called ) {
			add_calls( f, unused, walk );
		}
		while( not pending.empty( ) ) {
			auto const *f = pending.back( );
			pending.pop_back( );
			if( not result.insert( f ).second or failed_functions.contains( f ) ) {
				continue;
			}
			if( auto const it = fn_reachable_callees.find( f );
			    it != fn_reachable_callees.end( ) ) {
				for( auto const *callee : it->second ) {
					pending.push_back( callee );
				}
			} else {
				auto direct = std::vector<ASTNodeStatementFunctionUser const *>( );
				auto fn_walk = throw_walk( );
				fn_walk.slot = &unused;
				fn_walk.callees = &direct;
				auto fn_look = [&]( ASTNode const *n ) {
					throws_of( n, unused, fn_walk );
				};
				fn_look( f->body.get( ) );
				for( auto const &contract : f->contracts ) {
					fn_look( contract.condition.get( ) );
				}
				for( auto const &p : f->params ) {
					fn_look( p->default_value.get( ) );
					add_calls( static_cast<ASTNodeStatementFunctionUser const *>(
					             p->callback_adapter ),
					           unused,
					           fn_walk );
				}
				add_calls(
				  ast::dyn_cast<ASTNodeStatementFunctionUser>( f->foreign_free ),
				  unused,
				  fn_walk );
				if( f->owner and f->owner->invariant_fn ) {
					add_calls( f->owner->invariant_fn.get( ), unused, fn_walk );
				}
				std::sort( direct.begin( ), direct.end( ) );
				direct.erase( std::unique( direct.begin( ), direct.end( ) ),
				              direct.end( ) );
				for( auto const *callee : direct ) {
					pending.push_back( callee );
				}
				if( auto const st = states.find( f );
				    st != states.end( ) and st->second == CheckState::Done ) {
					fn_reachable_callees.emplace( f, std::move( direct ) );
				}
			}
			if( f->intrinsic == "task_take" ) {
				for( auto const &[t, adapter] : task_adapters ) {
					add_calls( adapter, unused, walk );
				}
			}
		}
		return result;
	}
	void checker::prepare_evaluation(
	  std::vector<ASTNode const *> const &expressions ) {
		auto *saved = std::exchange( ctx, nullptr );
		// Nothing to do when no function or class has been checked since
		if( preparation_state( ) == prepared_for ) {
			// Only an evaluation's own list of these is gone
			find_incomplete( );
		} else {
			if( analysed_had_incomplete ) {
				analysed.clear( );
			}
			auto complete = [&]( TypePtr t ) {
				return not prog.incomplete.contains( t );
			};
			// Checking functions can make more copies of generic classes, which
			// need the same, and each newly checked one has a signature whose
			// classes need their members
			auto const counts = [&] {
				return std::pair{ prog.classes.size( ), prog.functions.size( ) };
			};
			// Within the check of a function, the methods of classes are not all
			// checked: one could need that function, which is not finished.  Those
			// that a written call names have been checked for it, so only the
			// ones that can run without one are left
			bool const within_function =
			  std::ranges::any_of( states, []( auto const &entry ) {
				  return entry.second == CheckState::InProgress;
			  } );
			for( auto known = std::pair<std::size_t, std::size_t>{ };
			     known != counts( ); ) {
				known = counts( );
				ensure_signature_members( );
				find_incomplete( );
				for( auto &[t, ci] : prog.classes ) {
					if( complete( t ) and not prepared_classes.contains( t ) ) {
						ensure_members( ci );
						ensure_member_classes( ci );
					}
				}
				if( not prog.string_store ) {
					find_string_functions( );
				}
				for( auto &[t, ci] : prog.classes ) {
					if( not complete( t ) or prepared_classes.contains( t ) ) {
						continue;
					}
					if( not ci.decl->generic ) {
						for( auto *f : class_functions( ci ) ) {
							if( not f->is_generic( ) and
							    ( not within_function or f->is_constructor or
							      f->is_destructor ) ) {
								ensure_checked( *f );
							}
						}
					}
				}
			}
			// Checking functions can also have worked out something else, which
			// ends with none
			find_incomplete( );
			for( auto &[t, ci] : prog.classes ) {
				if( complete( t ) and not prepared_classes.contains( t ) ) {
					(void)compute_needs_destroy( ci );
				}
			}
			for( auto &[t, ci] : prog.classes ) {
				if( complete( t ) and not prepared_classes.contains( t ) ) {
					(void)compute_copyable( ci );
					prepared_classes.insert( t );
				}
			}
			check_all_invariants( );
		}
		auto wanted = reachable_functions( expressions );
		if( not std::ranges::includes( analysed, wanted ) ) {
			wanted.insert( analysed.begin( ), analysed.end( ) );
			auto scope = decltype( prog.functions )( );
			// In the order they were checked
			for( auto const *f : prog.functions ) {
				if( wanted.contains( f ) ) {
					scope.push_back( f );
				}
			}
			analysis_scope = &scope;
			analyse_throws( );
			analyse_changes( );
			restrict_lambda_copies( );
			validate_contracts( );
			analyse_moves( );
			mark_all_changed_elements( );
			analysis_scope = nullptr;
			analysed = std::move( wanted );
			analysed_had_incomplete = not prog.incomplete.empty( );
		}
		ctx = saved;
		prepared_for = preparation_state( );
	}
	/// What prepare_evaluation depends on: how many functions are checked, how
	/// many classes there are, and how many have their members
	std::array<std::size_t, 3> checker::preparation_state( ) const {
		auto complete = std::size_t{ 0 };
		for( auto const &[ci, st] : member_states ) {
			complete += st == CheckState::Done ? 1U : 0U;
		}
		return { prog.functions.size( ), prog.classes.size( ), complete };
	}
	/// What makes a CONST's value its constant, once worked out: a String's
	/// literal, or an array's read-only data
	void checker::finish_constant( ASTNodeStatementConst *p, TypePtr t,
	                               bool evaluated ) {
		// A String constant is a literal, which is made where it is used.  One
		// built from others becomes the literal of its text
		if( t == prog.string_type and
		    not ast::dyn_cast<ASTNodeExpressionValueString>( p->value.get( ) ) ) {
			fail_if(
			  not constant_text( *p->value ),
			  std::format(
			    "const {} needs text the compiler can work out: literals, other "
			    "String CONSTs, and + of them",
			    p->name ) );
			auto text = daw::make_unique<ASTNodeExpressionValueString>(
			  *constant_text( *p->value ) );
			text->escaped = false;
			text->line = p->line;
			text->file = p->file;
			(void)check_expr( *text, nullptr );
			p->value = std::move( text );
		}
		if( is_embedded_file( *p->value ) ) {
			// Embedded files keep their declared type (e.g. Byte[], Int64[], Char8[])
			// and borrow read-only data directly
		} else if( evaluated and ( is_array( t ) or is_fixed_array( t ) ) and
		           not plain_element( prog.types.element_of( t ) ) ) {
			// Strings or objects, which are not read-only data: the array is
			// made where it is used
			fail_if( is_fixed_array( t ),
			         std::format( "const {} cannot be a fixed array of {} yet",
			                      p->name,
			                      type_name( prog.types.element_of( t ) ) ) );
		} else if( is_array( t ) or is_fixed_array( t ) ) {
			t = check_constant_array( *p, t );
		}
		fail_if( ( is_aggregate( t ) or is_class( t ) ) and
		           not is_fixed_array( t ) and not evaluated and
		           not is_embedded_file( *p->value ) and
		    not ast::dyn_cast<ASTNodeExpressionValueString>( p->value.get( ) ),
		         "Class constants are not supported yet" );
	}
	/// A CONST's value, worked out first if it is waiting to be
	ASTNodeExpression const &checker::value_of( ASTNodeStatementConst const *c ) {
		if( active ) {
			active->force( *c );
		}
		return *c->value;
	}
	void checker::force( ASTNodeStatementConst const &c ) {
		if( defer_evaluation ) {
			return;
		}
		auto it = std::find_if( pending_constants.begin( ),
		                        pending_constants.end( ),
		                        [&]( pending_constant const &p ) {
			                        return p.c == &c;
		                        } );
		if( it == pending_constants.end( ) ) {
			return;
		}
		auto const p = *it;
		pending_constants.erase( it );
		evaluate_pending( { p } );
	}
	/// Works out CONSTs, all at once, and makes their values literals
	void
	checker::evaluate_pending( std::vector<pending_constant> const &constants ) {
		if( constants.empty( ) ) {
			return;
		}
		auto results = std::vector<evaluation>( constants.size( ) );
		auto keys = std::vector<std::optional<std::string>>( constants.size( ) );
		auto expressions = std::vector<ASTNode const *>( );
		auto wanted = std::vector<std::size_t>( );
		for( std::size_t n = 0; n < constants.size( ); ++n ) {
			auto const &p = constants[n];
			keys[n] = evaluation_key( *p.c->value );
			if( keys[n] ) {
				if( auto const it = evaluated_values.find( { *keys[n], p.t } );
				    it != evaluated_values.end( ) ) {
					results[n] = it->second;
					continue;
				}
			}
			expressions.push_back( p.c->value.get( ) );
			wanted.push_back( n );
		}
		if( not expressions.empty( ) ) {
			auto made = run_evaluation( expressions );
			// One that fails ends the list, and it is the error
			daw_fail_if( made.empty( ) or
			               ( made.size( ) != wanted.size( ) and made.back( ).ok ),
			             "Unexpected missing evaluation" );
			for( std::size_t i = 0; i < made.size( ); ++i ) {
				auto const n = wanted[i];
				if( made[i].ok and keys[n] ) {
					evaluated_values[{ *keys[n], constants[n].t }] = made[i];
				}
				results[n] = std::move( made[i] );
			}
			// Those after one that failed were not reached
			for( std::size_t i = made.size( ); i < wanted.size( ); ++i ) {
				results[wanted[i]] = made.back( );
			}
		}
		for( std::size_t n = 0; n < constants.size( ); ++n ) {
			auto const &p = constants[n];
			// In the CONST's function, at the CONST
			auto *const saved_ctx = ctx;
			auto saved_context = function_context{ };
			if( p.function and ( not ctx or ctx->function != p.function ) ) {
				saved_context.function =
				  const_cast<ASTNodeStatementFunctionUser *>( p.function );
				ctx = &saved_context;
			}
			auto const here = impl::location_scope( p.where.line, p.where.file );
			auto const what = std::format( "const {}", p.c->name );
			auto value =
			  decode_evaluation( results[n], *p.c->value, p.t, what, false );
			p.c->value = std::move( *value );
			(void)check_expr( *p.c->value, p.t );
			finish_constant( p.c, p.c->value->checked_type, true );
			ctx = saved_ctx;
		}
	}
	/// The variable a checked expression uses, if any: what has no value
	/// while compiling.  Constants and functions do
	std::string checker::variable_used( ASTNodeExpression const &e ) {
		auto names = ast::name_collector( );
		{
			auto *saved = std::exchange( ast::collecting_names, &names );
			(void)e.clone( );
			ast::collecting_names = saved;
		}
		for( auto const &name : names.used ) {
			if( name == "std.refl.value" ) {
				return name;
			}
			if( names.declared.contains( name ) ) {
				continue;
			}
			if( auto const *decl = find_local( name ); decl ) {
				if( not ast::dyn_cast<ASTNodeStatementConst>( decl ) ) {
					return name;
				}
				continue;
			}
			// self, and in a member function a member's name alone or a call of
			// another member function, which are of self
			auto *sc = ctx ? self_class( ) : nullptr;
			if( sc and ( is_me( name ) or ( ( find_member( *sc, name ) != nullptr or
			                                  has_method( *sc, name ) ) and
			                                sees_member( *sc, name ) ) ) ) {
				return name;
			}
		}
		return { };
	}
	/// Works out the value of a checked expression of type t while
	/// compiling, as a literal.  what names it in errors.  When it uses a
	/// variable, or does what cannot be done while compiling, it is an error,
	/// or with may_not, empty.  A failure, such as a precondition violation,
	/// is always an error
	std::optional<ASTNodeExpressionPtr>
	checker::evaluate_value( ASTNodeExpression const &e, TypePtr t,
	                         std::string const &what, bool may_not ) {
		if( not evaluable( e, t, what, may_not ) ) {
			return std::nullopt;
		}
		auto const key = evaluation_key( e );
		if( key ) {
			if( auto const it = evaluated_values.find( { *key, t } );
			    it != evaluated_values.end( ) ) {
				return decode_evaluation( it->second, e, t, what, may_not );
			}
		}
		auto const results = run_evaluation( { &e } );
		daw_fail_if( results.empty( ), "Unexpected missing evaluation" );
		if( key and results.front( ).ok ) {
			evaluated_values[{ *key, t }] = results.front( );
		}
		return decode_evaluation( results.front( ), e, t, what, may_not );
	}
	std::optional<std::string>
	checker::evaluation_key( ASTNodeExpression const &e ) {
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return evaluation_key( *b->expression );
		}
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ); id ) {
			auto const *c = ast::dyn_cast<ASTNodeStatementConst>( id->declaration );
			// Only a CONST already worked out to a literal
			if( not c or
			    not ast::dyn_cast<ASTNodeExpressionValue>( c->value.get( ) ) ) {
				return std::nullopt;
			}
			return evaluation_key( *c->value );
		}
		// A floating point number's text does not always say which it is
		if( ast::dyn_cast<ASTNodeExpressionValueFloat>( &e ) ) {
			return std::nullopt;
		}
		if( auto const *s = ast::dyn_cast<ASTNodeExpressionValueString>( &e ); s ) {
			return std::format( "{}{}", s->escaped ? 'e' : 'u', s->to_json( ) );
		}
		if( ast::dyn_cast<ASTNodeExpressionValue>( &e ) ) {
			return e.to_json( );
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		    op ) {
			if( op->target ) {
				return std::nullopt;
			}
			auto const left = op->left ? evaluation_key( *op->left )
			                           : std::optional<std::string>( "" );
			auto const right = evaluation_key( *op->right );
			if( not left or not right ) {
				return std::nullopt;
			}
			return std::format( "({} {} {})", *left, op->identifier, *right );
		}
		if( auto const *call = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    call ) {
			// A generic function's target is the one made for its types
			if( not call->target or call->constructs or call->constructed or
			    call->object_call ) {
				return std::nullopt;
			}
			auto result = std::format(
			  "{}@{}", call->identifier, static_cast<void const *>( call->target ) );
			for( auto const &p : call->params ) {
				auto const key = evaluation_key( *p );
				if( not key ) {
					return std::nullopt;
				}
				result += std::format( "[{}]{}", key->size( ), *key );
			}
			return result;
		}
		return std::nullopt;
	}
	/// Whether an expression can be worked out while compiling as far as
	/// can be told without running it.  When not, it is an error, or with
	/// may_not, false
	bool checker::evaluable( ASTNodeExpression const &e, TypePtr t,
	                         std::string const &what, bool may_not ) {
		if( auto const name = variable_used( e ); not name.empty( ) ) {
			fail_if(
			  not may_not,
			  std::format(
			    "{} is worked out while compiling, so it cannot use {}, which is a "
			    "variable.  It can use constants and call functions",
			    what,
			    name ) );
			return false;
		}
		if( auto const why = not_constant_type( t ); not why.empty( ) ) {
			fail_if(
			  not may_not,
			  std::format(
			    "{} cannot be worked out while compiling, as its value is a {}: {}",
			    what,
			    type_name( t ),
			    why ) );
			return false;
		}
		fail_if(
		  not options or not options->evaluate,
		  std::format( "{} cannot be worked out while compiling here", what ) );
		return true;
	}
	/// The literal of what an evaluation gives, or why not as for
	/// evaluate_value
	std::optional<ASTNodeExpressionPtr>
	checker::decode_evaluation( evaluation const &result,
	                            ASTNodeExpression const &e, TypePtr t,
	                            std::string const &what, bool may_not ) {
		if( not result.ok and result.error.starts_with( '\x01' ) ) {
			// std.compile_error's message is the error
			compile_error( result.error.substr( 1 ) );
		}
		if( not result.ok and result.cannot and may_not ) {
			return std::nullopt;
		}
		fail_if( not result.ok,
		         std::format( "{} cannot be worked out while compiling: {}",
		                      what,
		                      result.error ) );
		auto at = std::size_t{ 0 };
		auto value = decode_constant( result.data, at, t, e );
		fail_if( at != result.data.size( ), "Unexpected end of an evaluation" );
		return value;
	}
	/// std.compile_error's message, as an error.  In a function made for a
	/// CONST parameter's value, it is at the call that made it, and in turn
	/// at the program's own call when that is in the prelude
	void checker::compile_error( std::string const &message ) {
		auto const *f = ctx ? ctx->function : nullptr;
		auto where = impl::error_location;
		while( f ) {
			auto it = specialized_at.find( f );
			if( it == specialized_at.end( ) ) {
				break;
			}
			where = it->second.first;
			f = it->second.second;
			if( not where.in_prelude( ) ) {
				break;
			}
		}
		impl::error_location = where;
		// In the function of the call it is reported at
		auto context = function_context{ };
		context.function = const_cast<ASTNodeStatementFunctionUser *>( f );
		ctx = f ? &context : nullptr;
		fail( message );
	}
	/// A literal of a constant argument, which can be a CONST's value in
	/// another function, or empty when the argument is not a constant
	std::optional<ASTNodeExpressionPtr>
	checker::constant_argument( ASTNodeExpression const &e, TypePtr t ) {
		auto locate = [&]( auto node ) {
			node->line = e.line;
			node->file = e.file;
			return ASTNodeExpressionPtr( std::move( node ) );
		};
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return constant_argument( *b->expression, t );
		}
		if( t == prog.string_type ) {
			if( auto const text = constant_text( e ); text ) {
				auto literal = daw::make_unique<ASTNodeExpressionValueString>( *text );
				literal->escaped = false;
				return locate( std::move( literal ) );
			}
		}
		auto const kind = get_type_info( t ).kind;
		if( kind == TypeKind::Boolean ) {
			if( auto const c = constant_condition( e ); c ) {
				return locate( daw::make_unique<ASTNodeExpressionValueBoolean>( *c ) );
			}
		}
		auto const number =
		  kind == TypeKind::SignedInteger or kind == TypeKind::UnsignedInteger
		    ? constant_value( e )
		    : std::nullopt;
		if( auto const *v = number ? std::get_if<__int128>( &*number ) : nullptr;
		    v and integer_fits( *v, t ) ) {
			return typed_number( integer_literal( *v, e ), t );
		}
		if( kind == TypeKind::Enum and e.checked_type == t ) {
			if( auto const c = constant_value( e ); c ) {
				return enum_literal( t, std::get<__int128>( *c ), e );
			}
		}
		if( auto const *f = ast::dyn_cast<ASTNodeExpressionValueFloat>( &e );
		    f and is_float( t ) ) {
			return locate( daw::make_unique<ASTNodeExpressionConvert>(
			  locate( daw::make_unique<ASTNodeExpressionValueFloat>( f->value ) ),
			  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U ) ) );
		}
		// A CONST worked out while compiling, or of a literal: its value
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			if( auto const *c =
			      ast::dyn_cast<ASTNodeStatementConst>( i->declaration );
			    c ) {
				auto const *value = &value_of( c );
				if( ast::dyn_cast<ASTNodeExpressionConstantObject>( value ) or
				    ast::dyn_cast<ASTNodeExpressionArrayLiteral>( value ) or
				    ast::dyn_cast<ASTNodeExpressionValueFloat>( value ) ) {
					if( c->value->checked_type == t ) {
						return clone_node( c->value );
					}
					return std::nullopt;
				}
				return constant_argument( *c->value, t );
			}
		}
		// Anything else that uses no variables is worked out, when it can be
		if( ast::dyn_cast<ASTNodeIdentifier>( &e ) or
		    not variable_used( e ).empty( ) or
		    not not_constant_type( t ).empty( ) ) {
			return std::nullopt;
		}
		auto value = evaluate_value( e, t, "The argument", true );
		if( value and ( is_integer( t ) or is_float( t ) ) ) {
			return typed_number( std::move( *value ), t );
		}
		return value;
	}
	/// Type( literal ), which gives a number's literal its type.  Unlike AS,
	/// whose operand is an Int64, it can be any value of the type
	ASTNodeExpressionPtr checker::typed_number( ASTNodeExpressionPtr literal,
	                                            TypePtr t ) {
		auto const line = literal->line;
		auto const file = literal->file;
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back( std::move( literal ) );
		auto result = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  t->identifier, std::move( args ) );
		result->line = line;
		result->file = file;
		return result;
	}
	/// What a checked x AS Type or Type( x ) of a built in number type
	/// converts, or null when e is neither
	ASTNodeExpression const *
	checker::converted_number( ASTNodeExpression const &e ) {
		if( not e.checked_type or not is_numeric( e.checked_type ) ) {
			return nullptr;
		}
		if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( &e ); cv ) {
			return cv->expression.get( );
		}
		auto const *call = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		if( call and not call->target and not call->object_call and
		    call->params.size( ) == 1 and
		    call->identifier == e.checked_type->identifier ) {
			return call->params[0].get( );
		}
		return nullptr;
	}
	/// A call of a function with CONST parameters, whose arguments for them
	/// are constants, calls a version made for those values, where the
	/// parameters are CONSTs.  The function itself is for other calls
	ASTNodeStatementFunctionUser *
	checker::specialize( ASTNodeStatementFunctionUser &f,
	                     std::vector<ASTNodeExpression *> const &args ) {
		auto values = std::vector<std::pair<std::size_t, ASTNodeExpressionPtr>>( );
		auto key = std::format( "{}", static_cast<void *>( &f ) );
		for( std::size_t n = 0; n < f.params.size( ) and n < args.size( ); ++n ) {
			auto const &p = *f.params[n];
			if( not p.is_const ) {
				continue;
			}
			auto value = constant_argument( *args[n], resolve_type( *p.type ) );
			if( not value ) {
				continue;
			}
			key += std::format( "|{}={}", n, ( *value )->to_json( ) );
			values.emplace_back( n, std::move( *value ) );
		}
		if( values.empty( ) ) {
			return &f;
		}
		if( auto it = specializations.find( key ); it != specializations.end( ) ) {
			return it->second;
		}
		auto const unchecked = unchecked_functions.find( &f );
		auto cloned = unchecked == unchecked_functions.end( )
		                ? f.clone( )
		                : unchecked->second->clone( );
		auto *typed = ast::dyn_cast<ASTNodeStatementFunctionUser>( cloned.get( ) );
		daw_fail_if( not typed, "Unexpected function clone" );
		(void)cloned.release( );
		auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
		copy->line = f.line;
		copy->file = f.file;
		// Each parameter with a value becomes a CONST of it.  The parameter
		// stays, unused, so that calls are unchanged
		auto consts = daw::vector<ASTNodePtr>( );
		for( auto &[n, value] : values ) {
			auto &p = *copy->params[n];
			// _ has no CONST, as nothing can name it
			if( p.name != "_" ) {
				auto c =
				  daw::make_unique<ASTNodeStatementConst>( p.name, std::move( value ) );
				c->line = copy->line;
				c->file = copy->file;
				consts.push_back( std::move( c ) );
			}
			if( p.name != "_" ) {
				p.name = "$const." + p.name;
			}
			p.is_used = true;
		}
		for( auto &statement : copy->body->body ) {
			consts.push_back( std::move( statement ) );
		}
		copy->body->body = std::move( consts );
		auto *result = copy.get( );
		specialized_at[result] = { impl::error_location,
		                           ctx ? ctx->function : nullptr };
		// A member function is only found through its class
		if( not f.owner ) {
			add_callable( callable{ f.name, is_operator( f ), result } );
		}
		prog.instances.push_back( std::move( copy ) );
		specializations[key] = result;
		prepare_signature( *result );
		ensure_checked( *result );
		return result;
	}
	/// Why a value of a type cannot be a CONST worked out while compiling, or
	/// empty when it can: numbers, Booleans, Char8s, Bytes, CodePoints,
	/// Strings, arrays of them, and classes of them that need no code to
	/// copy or destroy
	std::string checker::not_constant_type( TypePtr t ) {
		auto seen = std::set<TypePtr>( );
		return not_constant_type( t, seen );
	}
	std::string checker::not_constant_type( TypePtr t, std::set<TypePtr> &seen ) {
		switch( get_type_info( t ).kind ) {
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Boolean:
		case TypeKind::Char8:
		case TypeKind::Byte:
		case TypeKind::CodePoint:
		case TypeKind::Enum:
		case TypeKind::Float:
			return { };
		case TypeKind::Array:
		case TypeKind::FixedArray:
			if( t->rank > 1 or t->extents.size( ) > 1 ) {
				return "multidimensional arrays are not supported yet";
			}
			return not_constant_type( prog.types.element_of( t ), seen );
		case TypeKind::Class: {
			// A class can have an array or a Box of itself
			if( t == prog.string_type or not seen.insert( t ).second ) {
				return { };
			}
			auto &ci = prog.classes.at( t );
			if( ci.is_lambda ) {
				if( not ci.members.empty( ) ) {
					return "a lambda with captures cannot be a constant";
				}
				return { };
			}
			if( function_values.contains( t ) ) {
				return "a std.Function cannot be a constant";
			}
			if( ci.is_dispatch_table ) {
				return "a dispatch table cannot be a constant";
			}
			if( ci.decl->layout == ClassLayout::Union ) {
				return std::format(
				  "class {} is layout union, which cannot be a constant",
				  type_name( t ) );
			}
			// After an error, the function that would have checked the class's
			// members may not have got that far
			if( ci.decl->generic or has_errors( ) ) {
				ensure_signed( ci );
				ensure_members_for_construction( ci );
			}
			if( ci.destructor or ci.copy_constructor ) {
				return std::format( "class {} has a destructor or copy constructor",
				                    type_name( t ) );
			}
			for( auto const *m : ci.members ) {
				if( auto why = not_constant_type( m->checked_type, seen );
				    not why.empty( ) ) {
					return why;
				}
			}
			return { };
		}
		case TypeKind::Handle:
			return "a Handle cannot be a constant";
		case TypeKind::Any:
			return "Any cannot be a constant";
		case TypeKind::Vector:
			return "vectors cannot be constants yet";
		}
		return "it cannot be a constant";
	}
	ASTNodeExpressionPtr checker::unsigned_literal( daw::uint128_t v,
	                                                ASTNode const &where ) {
		auto literal =
		  v <= std::numeric_limits<std::uint64_t>::max( )
		    ? ASTNodeExpressionPtr( daw::make_unique<ASTNodeExpressionValueUInt64>(
		        static_cast<std::uint64_t>( v ) ) )
		    : ASTNodeExpressionPtr(
		        daw::make_unique<ASTNodeExpressionValueUInt128>( v ) );
		literal->line = where.line;
		literal->file = where.file;
		return literal;
	}
	/// An integer literal of a value.  A negative one is - applied to its
	/// magnitude, as the program writes it
	ASTNodeExpressionPtr checker::integer_literal( __int128 v,
	                                               ASTNode const &where ) {
		auto literal = unsigned_literal( v < 0 ? daw::uint128_t{ 0 } -
		                                           static_cast<daw::uint128_t>( v )
		                                       : static_cast<daw::uint128_t>( v ),
		                                 where );
		if( v >= 0 ) {
			return literal;
		}
		auto negative =
		  ASTNodeExpressionPtr( daw::make_unique<ASTNodeExpressionOperatorCall>(
		    "-", 0U, std::move( literal ) ) );
		negative->line = where.line;
		negative->file = where.file;
		return negative;
	}
	/// A literal of a value an evaluation gives: a token, then its bytes.
	/// i and u are 64 bit integers, I and U 128 bit ones as their low then
	/// high halves, f a double, t a length and that many units, and [ a count
	/// and that many values
	ASTNodeExpressionPtr checker::decode_constant( std::string const &data,
	                                               std::size_t &at, TypePtr t,
	                                               ASTNode const &where ) {
		auto read = [&]( auto &into ) {
			fail_if( at + sizeof( into ) > data.size( ),
			         "Unexpected end of an evaluation" );
			std::memcpy( &into, data.data( ) + at, sizeof( into ) );
			at += sizeof( into );
		};
		auto token = [&]( char expected ) {
			fail_if( at >= data.size( ) or data[at] != expected,
			         "Unexpected value from an evaluation" );
			++at;
		};
		auto locate = [&]( auto node ) {
			node->line = where.line;
			node->file = where.file;
			return node;
		};
		auto const info = get_type_info( t );
		auto wide = [&] {
			auto low = std::uint64_t{ };
			auto high = std::uint64_t{ };
			read( low );
			read( high );
			return ( daw::uint128_t{ high } << 64U ) | low;
		};
		switch( info.kind ) {
		case TypeKind::Enum: {
			token( lane_is_signed( t ) ? 'i' : 'u' );
			auto v = std::uint64_t{ };
			read( v );
			return enum_literal( t,
			                     lane_is_signed( t )
			                       ? __int128{ static_cast<std::int64_t>( v ) }
			                       : __int128{ v },
			                     where );
		}
		case TypeKind::SignedInteger: {
			if( info.bits > 64U ) {
				token( 'I' );
				return integer_literal( static_cast<__int128>( wide( ) ), where );
			}
			token( 'i' );
			auto v = std::int64_t{ };
			read( v );
			return integer_literal( v, where );
		}
		case TypeKind::UnsignedInteger:
		case TypeKind::Boolean:
		case TypeKind::Char8:
		case TypeKind::Byte:
		case TypeKind::CodePoint: {
			if( info.kind == TypeKind::UnsignedInteger and info.bits > 64U ) {
				token( 'U' );
				return unsigned_literal( wide( ), where );
			}
			token( 'u' );
			auto v = std::uint64_t{ };
			read( v );
			if( info.kind == TypeKind::UnsignedInteger ) {
				return locate( daw::make_unique<ASTNodeExpressionValueUInt64>( v ) );
			}
			if( info.kind == TypeKind::Boolean ) {
				return locate(
				  daw::make_unique<ASTNodeExpressionValueBoolean>( v != 0 ) );
			}
			// v AS UInt8 AS Byte, and v AS Char8 or CodePoint
			auto literal =
			  locate( daw::make_unique<ASTNodeExpressionValueUInt64>( v ) );
			auto via =
			  info.kind == TypeKind::Byte
			    ? ASTNodeExpressionPtr(
			        locate( daw::make_unique<ASTNodeExpressionConvert>(
			          std::move( literal ),
			          daw::make_unique<ASTNodeExpressionTypeName>( "UInt8", 0U ) ) ) )
			    : ASTNodeExpressionPtr( std::move( literal ) );
			return locate( daw::make_unique<ASTNodeExpressionConvert>(
			  std::move( via ),
			  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U ) ) );
		}
		case TypeKind::Float: {
			token( 'f' );
			auto v = double{ };
			read( v );
			return locate( daw::make_unique<ASTNodeExpressionValueFloat>( v ) );
		}
		case TypeKind::Array:
		case TypeKind::FixedArray: {
			fail_if( t->rank > 1 or t->extents.size( ) > 1,
			         "A const worked out while compiling cannot be a "
			         "multidimensional array yet" );
			token( '[' );
			auto count = std::uint64_t{ };
			read( count );
			auto const element = prog.types.element_of( t );
			auto elements = daw::vector<ASTNodeExpressionPtr>( );
			for( std::uint64_t n = 0; n < count; ++n ) {
				elements.push_back( decode_constant( data, at, element, where ) );
			}
			return locate( daw::make_unique<ASTNodeExpressionArrayLiteral>(
			  std::move( elements ) ) );
		}
		case TypeKind::Class:
			if( t != prog.string_type ) {
				token( 'o' );
				auto values = daw::vector<ASTNodeExpressionPtr>( );
				auto const &ci = prog.classes.at( t );
				if( ci.decl->layout == ClassLayout::Variant ) {
					auto const tag =
					  decode_constant( data, at, prog.types.get( "UInt64" ), where );
					auto const index = constant_value( *tag );
					daw_fail_if( not index, "Unexpected tag of a variant" );
					auto const n =
					  static_cast<std::size_t>( std::get<__int128>( *index ) );
					daw_fail_if( n >= ci.alternatives.size( ),
					             "Unexpected tag of a variant" );
					auto const *alt = ci.alternatives[n];
					auto payload = daw::vector<ASTNodeExpressionPtr>( );
					if( not alt->is_unit_alternative ) {
						payload.push_back(
						  decode_constant( data, at, alt->checked_type, where ) );
					}
					auto made = daw::make_unique<ASTNodeExpressionFunctionCall>(
					  alt->identifier->identifier_name, std::move( payload ) );
					made->constructs = true;
					made->constructed =
					  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U );
					made->variant_index = n;
					made->checked_type = t;
					return locate( std::move( made ) );
				}
				for( auto const *m : ci.members ) {
					if( ci.is_boxed ) {
						// Whether there is a value comes first
						auto const full =
						  decode_constant( data, at, prog.types.get( "Boolean" ), where );
						auto const *present =
						  ast::dyn_cast<ASTNodeExpressionValueBoolean>( full.get( ) );
						daw_fail_if( not present, "Unexpected value of __Boxed" );
						if( not present->value ) {
							break;
						}
					} else if( m == ci.maybe ) {
						auto const *present =
						  ast::dyn_cast<ASTNodeExpressionValueBoolean>( values[0].get( ) );
						daw_fail_if( not present, "Unexpected value of __Maybe" );
						if( not present->value ) {
							// There is no value, so it is left out
							break;
						}
					}
					values.push_back(
					  decode_constant( data, at, m->checked_type, where ) );
				}
				return locate( daw::make_unique<ASTNodeExpressionConstantObject>(
				  t->identifier, std::move( values ) ) );
			}
			{
				token( 't' );
				auto size = std::uint64_t{ };
				read( size );
				fail_if( at + size > data.size( ), "Unexpected end of an evaluation" );
				auto text = locate(
				  daw::make_unique<ASTNodeExpressionValueString>( daw::string_view(
				    data.data( ) + at, static_cast<std::size_t>( size ) ) ) );
				text->escaped = false;
				at += static_cast<std::size_t>( size );
				return text;
			}
		case TypeKind::Handle:
		case TypeKind::Any:
		case TypeKind::Vector:
			break;
		}
		fail( std::format( "A const worked out while compiling cannot be a {} yet",
		                   type_name( t ) ) );
	}
	/// CONST name = {...}: a fixed array, Type[const n], whose elements are
	/// constants.  {...} AS Type[] gives the element type
	TypePtr checker::check_constant_array( ASTNodeStatementConst &c, TypePtr t ) {
		// The literal, without brackets or an AS that gives its type
		auto *literal = c.value.get( );
		while( true ) {
			if( auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( literal ); b ) {
				literal = b->expression.get( );
			} else if( auto *cv = ast::dyn_cast<ASTNodeExpressionConvert>( literal );
			           cv and ast::dyn_cast<ASTNodeExpressionArrayLiteral>(
			                    cv->expression.get( ) ) ) {
				literal = cv->expression.get( );
			} else {
				break;
			}
		}
		auto *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( literal );
		fail_if(
		  not a,
		  std::format( "const {} needs an array literal, such as {{ 1, 2, 3 }}",
			             c.name ) );
		auto const element = prog.types.element_of( t );
		bool const plain = plain_element( element );
		auto const leaves = a->leaves( );
		fail_if(
		  not plain or not std::all_of( leaves.begin( ),
		                                leaves.end( ),
		                                []( auto const *e ) {
			                                return constant_element( *e );
		                                } ),
		  std::format(
		    "const {} needs elements the compiler can work out: numbers, Booleans, "
		    "Char8s or Bytes, as literals or CONSTs",
		    c.name ) );
		// Its size can never change, so the size is part of its type
		auto sizes =
		  std::vector<std::int64_t>( a->shape.begin( ), a->shape.end( ) );
		if( sizes.empty( ) ) {
			sizes.push_back( static_cast<std::int64_t>( a->elements.size( ) ) );
		}
		fail_if( sizes.size( ) > 1 and leaves.empty( ),
		         std::format( "const {} needs at least one element", c.name ) );
		auto const fixed = is_fixed_array( t )
		                     ? t
		                     : prog.types.get_fixed( element->identifier, sizes );
		a->checked_type = fixed;
		a->read_only = true;
		for( auto *e = c.value.get( ); e != a; ) {
			e->checked_type = fixed;
			if( auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( e ); b ) {
				e = b->expression.get( );
			} else {
				e = ast::dyn_cast<ASTNodeExpressionConvert>( e )->expression.get( );
			}
		}
		return fixed;
	}

	std::vector<checker::evaluated_annotation> const &
	checker::evaluate_annotations( void const *key,
	                               daw::vector<ASTNodeExpressionPtr> const &raw,
	                               ASTNodeStatementClass const *owner_class_decl,
	                               std::string const &what ) {
		if( auto it = evaluated_annotations.find( key );
		    it != evaluated_annotations.end( ) ) {
			return it->second;
		}
		fail_if( not evaluating_annotations.insert( key ).second,
		         std::format( "@annotations on {} refer to themselves", what ) );
		struct guard {
			std::set<void const *> &set;
			void const *k;
			~guard( ) {
				set.erase( k );
			}
		} const cleanup{ evaluating_annotations, key };

		auto result = std::vector<evaluated_annotation>( );
		result.reserve( raw.size( ) );
		auto *const saved_ctx = std::exchange( ctx, nullptr );
		auto const *const saved_bindings = std::exchange(
		  outer_bindings,
		  owner_class_decl and not owner_class_decl->type_bindings.empty( )
		    ? &owner_class_decl->type_bindings
		    : nullptr );
		auto const *const saved_class =
		  std::exchange( outer_class, owner_class_decl );
		bool const saved_defer = std::exchange( defer_evaluation, false );
		struct restore_state {
			checker &self;
			function_context *ctx;
			std::vector<std::pair<std::string,
			                      ASTNodeExpressionTypeName const *>> const *bindings;
			ASTNodeStatementClass const *cls;
			bool defer;
			~restore_state( ) {
				self.ctx = ctx;
				self.outer_bindings = bindings;
				self.outer_class = cls;
				self.defer_evaluation = defer;
			}
		} const restore{
		  *this, saved_ctx, saved_bindings, saved_class, saved_defer };

		for( auto const &a : raw ) {
			auto const here = impl::location_scope( a->line, a->file );
			auto expr = clone_node( a );
			auto const t = check_expr( *expr, nullptr );
			fail_if(
			  not t,
			  std::format( "An @annotation on {} must be an expression with a value",
			               what ) );
			auto const desc = std::format( "An @annotation on {}", what );
			ASTNodeExpressionPtr evaluated{ };
			if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( expr.get( ) );
			    id ) {
				if( auto const *c =
				      ast::dyn_cast<ASTNodeStatementConst>( id->declaration );
				    c ) {
					(void)value_of( c );
					evaluated = clone_node( c->value );
				}
			}
			if( not evaluated ) {
				if( plain_constant( *expr ) or
				    ( t == prog.string_type and constant_text( *expr ) ) ) {
					evaluated = std::move( expr );
				} else {
					evaluated = std::move( *evaluate_value( *expr, t, desc, false ) );
				}
			}
			evaluated->line = a->line;
			evaluated->file = a->file;
			(void)check_expr( *evaluated, t );
			result.push_back( { std::move( evaluated ), t } );
		}
		auto [it, _] = evaluated_annotations.emplace( key, std::move( result ) );
		return it->second;
	}

	std::vector<checker::evaluated_annotation>
	checker::annotations_of( ASTNodeExpressionReflection &r ) {
		auto copy_vec = []( std::vector<evaluated_annotation> const &src ) {
			auto out = std::vector<evaluated_annotation>( );
			out.reserve( src.size( ) );
			for( auto const &item : src ) {
				out.push_back( { clone_node( item.value ), item.type } );
			}
			return out;
		};
		if( r.target.bound ) {
			if( r.target.var_decl ) {
				return copy_vec( evaluate_annotations(
				  r.target.var_decl,
				  r.target.var_decl->annotations,
				  r.target.owner_class,
				  "member " + r.target.var_decl->identifier->identifier_name ) );
			}
			if( not r.target.func_decls.empty( ) ) {
				auto out = std::vector<evaluated_annotation>( );
				for( auto const *f : r.target.func_decls ) {
					auto const &list =
					  evaluate_annotations( f,
					                        f->annotations,
					                        r.target.owner_class,
					                        "member function " + f->name );
					for( auto const &item : list ) {
						out.push_back( { clone_node( item.value ), item.type } );
					}
				}
				return out;
			}
			if( r.target.enum_decl ) {
				auto const &v = r.target.enum_decl->values[r.target.enum_index];
				return copy_vec( evaluate_annotations(
				  &v,
				  v.annotations,
				  nullptr,
				  "enumerator " + r.target.enum_decl->name + "." + v.name ) );
			}
			return { };
		}
		auto const t = reflected_type( *r.params[0], r.query );
		if( auto *ci = class_of( t ); ci and not is_array( t ) ) {
			return copy_vec( evaluate_annotations( ci->decl,
			                                       ci->decl->annotations,
			                                       ci->decl,
			                                       "class " + ci->decl->name ) );
		}
		if( is_enum( t ) ) {
			return copy_vec( evaluate_annotations( t->enum_decl,
			                                       t->enum_decl->annotations,
			                                       nullptr,
			                                       "enum " + t->enum_decl->name ) );
		}
		fail( std::format(
		  "std.refl.{} needs a class, enum, or reflected member/enumerator, not {}",
		  r.query,
		  type_name( t ) ) );
	}

	void checker::check_all_annotations( ) {
		for( auto const &[t, ci] : prog.classes ) {
			if( ci.decl->generic and ci.decl->type_bindings.empty( ) ) {
				continue;
			}
			if( not ci.decl->annotations.empty( ) ) {
				(void)evaluate_annotations(
				  ci.decl, ci.decl->annotations, ci.decl, "class " + ci.decl->name );
			}
			for( auto const &line : ci.decl->member_lines ) {
				if( line->refers_to and not line->annotations.empty( ) ) {
					(void)evaluate_annotations( line.get( ),
					                            line->annotations,
					                            ci.decl,
					                            "member line " +
					                              line->identifier->identifier_name );
				}
			}
			// A VARIANT's alternatives include those without a payload
			auto const variables =
			  ci.decl->layout == ClassLayout::Variant
			    ? std::vector<ASTNodeStatementVar const *>( ci.alternatives.begin( ),
			                                                ci.alternatives.end( ) )
			    : std::vector<ASTNodeStatementVar const *>( ci.members.begin( ),
			                                                ci.members.end( ) );
			for( auto const *m : variables ) {
				if( not m->annotations.empty( ) ) {
					(void)evaluate_annotations( m,
					                            m->annotations,
					                            ci.decl,
					                            "member " + ci.decl->name + "." +
					                              m->identifier->identifier_name );
				}
			}
			for( auto const *f : ci.methods ) {
				if( not f->annotations.empty( ) ) {
					(void)evaluate_annotations( f,
					                            f->annotations,
					                            ci.decl,
					                            "member function " + ci.decl->name + "." +
					                              f->name );
				}
			}
		}
		for( auto const *e : declared_enums ) {
			if( not e->annotations.empty( ) ) {
				(void)evaluate_annotations(
				  e, e->annotations, nullptr, "enum " + e->name );
			}
			for( auto const &v : e->values ) {
				if( not v.annotations.empty( ) ) {
					(void)evaluate_annotations( &v,
					                            v.annotations,
					                            nullptr,
					                            "enumerator " + e->name + "." + v.name );
				}
			}
		}
	}
} // namespace daw::basically::check::detail
