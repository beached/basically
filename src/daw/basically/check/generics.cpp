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
	// Type CONST parameters
	// ************************************************************
	/// The type an argument names, or null when it is a value
	TypePtr checker::type_argument( ASTNodeExpression &arg ) {
		// Class( of Type ).name can be a CONST of the class rather than a type
		if( auto *name = ast::dyn_cast<ASTNodeExpressionTypeName>( &arg );
		    name and class_const( *name ) ) {
			return nullptr;
		}
		if( auto *tn = ast::dyn_cast<ASTNodeExpressionTypeName>( &arg ); tn ) {
			return resolve_type( *tn );
		}
		if( auto *r = ast::dyn_cast<ASTNodeExpressionReflection>( &arg );
		    r and is_one_of( r->query,
		                     { "typeof",
		                       "elementtype",
		                       "underlying_type",
		                       "result_type",
		                       "customized_type" } ) ) {
			return computed_type( *r, 0 );
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &arg );
		    m ) {
			auto const written = written_type( *m );
			return written ? resolve_type( *written ) : nullptr;
		}
		auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &arg );
		if( not id or is_me( id->identifier_name ) or
		    names_a_value( id->identifier_name ) ) {
			return nullptr;
		}
		return find_type( id->identifier_name, 0 );
	}
	/// Takes the arguments that are types out of a call's arguments
	void checker::take_type_args( daw::vector<ASTNodeExpressionPtr> &params,
	                              daw::vector<ast::TypeArgument> &type_args ) {
		if( not type_args.empty( ) ) {
			// Taken when the call was checked before, or was copied from one
			// that was.  A copy can be for other types
			for( auto &a : type_args ) {
				a.checked = resolve_type( *a.type );
			}
			return;
		}
		auto values = daw::vector<ASTNodeExpressionPtr>( );
		for( std::size_t n = 0; n < params.size( ); ++n ) {
			auto const t = type_argument( *params[n] );
			if( not t ) {
				values.push_back( std::move( params[n] ) );
				continue;
			}
			auto name = ASTNodeExpressionTypeNamePtr( );
			if( auto *tn =
			      ast::dyn_cast<ASTNodeExpressionTypeName>( params[n].get( ) );
			    tn ) {
				(void)params[n].release( );
				name = ASTNodeExpressionTypeNamePtr( tn );
			} else if( auto const *id =
			             ast::dyn_cast<ASTNodeIdentifier>( params[n].get( ) );
			           id ) {
				name =
				  daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
			} else if( ast::dyn_cast<ASTNodeExpressionMemberAccess>(
			             params[n].get( ) ) ) {
				name = written_type( *params[n] );
			} else {
				name = daw::make_unique<ASTNodeExpressionTypeName>(
				  "std.refl.typeof( ... )" );
				name->computed = std::move( params[n] );
			}
			type_args.push_back( ast::TypeArgument{ n, std::move( name ), t } );
		}
		params = std::move( values );
	}
	/// The type given for parameter n, or null when it is given a value
	TypePtr checker::type_at( daw::vector<ast::TypeArgument> const &type_args,
	                          std::size_t n ) {
		for( auto const &a : type_args ) {
			if( a.position == n ) {
				return a.checked;
			}
		}
		return nullptr;
	}
	/// What a call with the values and the types can call f as: f itself,
	/// its copy made for the types, or null when it does not accept them.
	/// why is set when it is because f's types cannot be worked out
	ASTNodeStatementFunctionUser *
	checker::candidate( ASTNodeStatementFunctionUser &f,
	                    std::vector<ASTNodeExpression *> const &args,
	                    daw::vector<ast::TypeArgument> const &type_args,
	                    std::string &why ) {
		auto const count = args.size( );
		if( not f.takes_types( ) ) {
			return type_args.empty( ) and accepts_count( f, count ) and
			           not misses_name( f, why )
			         ? &f
			         : nullptr;
		}
		auto const total = count + type_args.size( );
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			if( f.params[n]->is_type != ( n < total and type_at( type_args, n ) ) ) {
				return nullptr;
			}
		}
		if( total > f.params.size( ) and
		    ( f.params.empty( ) or not f.params.back( )->is_pack ) ) {
			return nullptr;
		}
		for( auto const &a : type_args ) {
			if( a.position >= f.params.size( ) ) {
				return nullptr;
			}
		}
		for( auto n = total; n < f.params.size( ); ++n ) {
			if( not f.params[n]->default_value and not f.params[n]->is_pack ) {
				return nullptr;
			}
		}
		auto deduced =
		  deduction{ *this, f, std::vector<TypePtr>( f.type_params.size( ) ) };
		if( not f.type_params.empty( ) and not deduced.from( args ) ) {
			if( why.empty( ) ) {
				why = std::move( deduced.why );
			}
			return nullptr;
		}
		auto *bound = bind_types( f, type_args, deduced.types );
		return accepts_count( *bound, count ) and not misses_name( *bound, why )
		         ? bound
		         : nullptr;
	}
	/// A copy of a function made for its Type CONST arguments, without
	/// those parameters, and for the types worked out for its ( of ... ).
	/// Their names stand for the types in it
	ASTNodeStatementFunctionUser *
	checker::bind_types( ASTNodeStatementFunctionUser &f,
	                     daw::vector<ast::TypeArgument> const &type_args,
	                     std::vector<TypePtr> const &deduced ) {
		auto key = std::format( "{}", static_cast<void *>( &f ) );
		for( auto const &a : type_args ) {
			key += std::format( "|{}", static_cast<void const *>( a.checked ) );
		}
		for( auto const t : deduced ) {
			key += std::format( "|{}", static_cast<void const *>( t ) );
		}
		if( auto it = bound_types.find( key ); it != bound_types.end( ) ) {
			return it->second;
		}
		auto cloned = f.clone( );
		auto *typed = ast::dyn_cast<ASTNodeStatementFunctionUser>( cloned.get( ) );
		daw_fail_if( not typed, "Unexpected function clone" );
		(void)cloned.release( );
		auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
		copy->line = f.line;
		copy->file = f.file;
		auto bind = [&]( std::string const &name, TypePtr t ) {
			copy->type_bindings.emplace_back( name, t );
			// As for an untyped parameter, only code that can use a Handle can
			// make one for it
			copy->is_unsafe =
			  copy->is_unsafe or
			  ( not t->number and is_handle( prog.types.innermost( t ) ) );
		};
		for( std::size_t n = 0; n < deduced.size( ); ++n ) {
			bind( f.type_params[n], deduced[n] );
		}
		copy->type_params.clear( );
		auto params = daw::vector<ast::ASTNodeStatementFunctionParamPtr>( );
		for( std::size_t n = 0; n < copy->params.size( ); ++n ) {
			auto &p = copy->params[n];
			if( p->is_type ) {
				bind( p->name, type_at( type_args, n ) );
				continue;
			}
			for( auto const &name : f.type_params ) {
				if( p->type and mentions( *p->type, name ) ) {
					bool const whole =
					  p->type->identifier == name and p->type->rank == 0 and
					  p->type->extents.empty( ) and p->type->extent_exprs.empty( );
					p->deduced = whole ? ast::Deduced::Whole : ast::Deduced::Part;
				}
			}
			params.push_back( std::move( p ) );
		}
		copy->params = std::move( params );
		auto *result = copy.get( );
		prog.instances.push_back( std::move( copy ) );
		// Before its signature, as its WHERE can ask about itself
		bound_types[key] = result;
		prepare_signature( *result );
		return result;
	}
	/// An error for a call that gives a value where the function takes a
	/// type, or the other way, when that is why nothing accepts it
	void checker::explain_type_arguments(
	  std::string const &name,
	  std::vector<ASTNodeStatementFunctionUser *> const &functions,
	  std::size_t count, daw::vector<ast::TypeArgument> const &type_args ) const {
		for( auto const *f : functions ) {
			for( std::size_t n = 0; n < count and n < f->params.size( ); ++n ) {
				auto const &p = *f->params[n];
				auto const t = type_at( type_args, n );
				fail_if( p.is_type and not t,
				         std::format( "Argument {} of {} must be a type, such as "
				                      "Int32, as the parameter {} is "
				                      "a Type",
				                      n + 1,
				                      name,
				                      p.name ) );
				fail_if( t and not p.is_type,
				         std::format( "Argument {} of {} is the type {}, but the "
				                      "parameter {} takes a value",
				                      n + 1,
				                      name,
				                      type_name( t ),
				                      p.name ) );
			}
		}
	}
	/// What a function made for types, with no other parameters, gives when
	/// types alone decide it: a predicate such as one that returns
	/// std.refl.is_valid( ... ).  Empty when it has to run
	std::optional<bool>
	checker::predicate_result( ASTNodeStatementFunctionUser const &f ) {
		if( f.type_bindings.empty( ) or not f.params.empty( ) or not f.body or
		    f.checked_result_type != prog.types.get( "Boolean" ) or
		    states[&f] != CheckState::Done ) {
			return std::nullopt;
		}
		ASTNodeExpression const *returned = nullptr;
		(void)decide( *f.body, returned );
		return returned ? constant_condition( *returned ) : std::nullopt;
	}
	/// Follows statements that types decide to the RETURN they reach, and
	/// what it returns.  Returns whether to go on to the statement after n
	bool checker::decide( ASTNode const &n, ASTNodeExpression const *&result ) {
		if( auto const *b = ast::dyn_cast<ASTNodeBlock>( &n ); b ) {
			return std::all_of(
			  b->body.begin( ), b->body.end( ), [&]( auto const &item ) {
				  return decide( *item, result );
			  } );
		}
		if( auto const *r = ast::dyn_cast<ASTNodeStatementReturn>( &n ); r ) {
			result = r->expression.get( );
			return false;
		}
		if( auto const *i = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( &n ); i ) {
			auto const c = constant_condition( *i->condition );
			if( not c ) {
				return false;
			}
			if( *c ) {
				return decide( *i->true_block, result );
			}
			return not i->false_block or decide( *i->false_block, result );
		}
		return ast::dyn_cast<ASTNodeStatementAlias>( &n ) or
		       ast::dyn_cast<ASTNodeStatementConst>( &n );
	}
	// ************************************************************
	// WHERE
	// ************************************************************
	/// An expression as the program writes it, for messages, or empty for
	/// one that is not usual in a WHERE
	std::string checker::source_text( ASTNodeExpression const &e ) {
		auto list = []( auto const &params,
		                daw::vector<ast::TypeArgument> const &types ) {
			auto result = std::string( "(" );
			auto const count = params.size( ) + types.size( );
			std::size_t value = 0;
			for( std::size_t n = 0; n < count; ++n ) {
				auto text = std::string( );
				for( auto const &t : types ) {
					if( t.position == n ) {
						text = t.type->computed ? source_text( *t.type->computed )
						                        : t.type->display_name( );
					}
				}
				if( text.empty( ) and value < params.size( ) ) {
					text = source_text( *params[value++] );
				}
				if( text.empty( ) ) {
					return std::string( );
				}
				result += ( n == 0 ? " " : ", " ) + text;
			}
			return result + " )";
		};
		auto const no_types = daw::vector<ast::TypeArgument>( );
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			auto const inner = source_text( *b->expression );
			return inner.empty( ) ? inner : "( " + inner + " )";
		}
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			return i->identifier_name;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeExpressionTypeName>( &e ); t ) {
			return t->computed ? source_text( *t->computed ) : t->display_name( );
		}
		if( auto const *v = ast::dyn_cast<ASTNodeExpressionValueBoolean>( &e );
		    v ) {
			return v->value ? "true" : "false";
		}
		if( auto const *v = ast::dyn_cast<ASTNodeExpressionValueString>( &e ); v ) {
			if( v->escaped or
			    v->value.find_first_of( "\\\"" ) == std::string::npos ) {
				return '"' + v->value + '"';
			}
			// A raw literal, with a tag that the text does not end early
			auto tag = std::string( );
			while( v->value.find( ")" + tag + "\"" ) != std::string::npos ) {
				tag += 'x';
			}
			return std::format( "R\"{}({}){}\"", tag, v->value, tag );
		}
		if( auto const *v = ast::dyn_cast<ASTNodeExpressionValueInteger>( &e );
		    v and v->raw_value( ) <= std::numeric_limits<std::uint64_t>::max( ) ) {
			return std::to_string( static_cast<std::uint64_t>( v->raw_value( ) ) );
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    c ) {
			auto const args = list( c->params, c->type_args );
			return args.empty( ) ? args : c->identifier + args;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e ); r ) {
			auto const args = list( r->params, no_types );
			return args.empty( ) ? args : "std.refl." + r->query + args;
		}
		if( auto const *is = ast::dyn_cast<ASTNodeExpressionIsType>( &e ); is ) {
			// A type on the left is held as std.refl.value( T )
			auto const *r =
			  ast::dyn_cast<ASTNodeExpressionReflection>( is->expression.get( ) );
			auto const left = source_text(
			  r and r->query == "value" ? *r->params[0] : *is->expression );
			return left.empty( ) ? left : left + " is " + source_text( *is->type );
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		    op ) {
			auto name = op->identifier;
			for( auto &c : name ) {
				c = c >= 'A' and c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c;
			}
			auto const left = op->left ? source_text( *op->left ) : std::string( );
			auto const right = source_text( *op->right );
			if( right.empty( ) or ( op->left and left.empty( ) ) ) {
				return { };
			}
			return op->left ? left + " " + name + " " + right : name + " " + right;
		}
		return { };
	}
	/// The part of a FALSE condition that makes it so: the operand of an AND
	ASTNodeExpression const &checker::false_part( ASTNodeExpression const &e ) {
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return false_part( *b->expression );
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		    op and op->left and
		    is_one_of( op->identifier, { "and", "and_nss" } ) ) {
			if( constant_condition( *op->left ) == false ) {
				return false_part( *op->left );
			}
			if( constant_condition( *op->right ) == false ) {
				return false_part( *op->right );
			}
		}
		return e;
	}
	/// The error behind a FALSE condition, when it comes from a
	/// std.refl.is_valid, in it or in the predicates it calls
	std::string checker::error_behind( ASTNodeExpression const &e ) {
		auto const &part = false_part( e );
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &part );
		    r ) {
			return r->why;
		}
		auto const *call = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &part );
		if( call and call->known_from_types and call->target and
		    call->target->body ) {
			ASTNodeExpression const *returned = nullptr;
			(void)decide( *call->target->body, returned );
			return returned ? error_behind( *returned ) : std::string( );
		}
		return { };
	}
	/// Why a call with these argument types cannot choose f because of its
	/// WHERE, or empty when it can.  arg_types gives the untyped
	/// parameters their types
	std::string checker::unmet_where( ASTNodeStatementFunctionUser const &f,
	                                  std::vector<TypePtr> const &arg_types,
	                                  std::string const &class_name ) {
		if( not f.where ) {
			return { };
		}
		auto key = class_name.empty( )
		             ? std::format( "{}", static_cast<void const *>( &f ) )
		             : class_name;
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			if( not f.params[n]->type and n < arg_types.size( ) ) {
				key += std::format( "|{}", static_cast<void const *>( arg_types[n] ) );
			}
		}
		if( auto it = unmet_constraints.find( key );
		    it != unmet_constraints.end( ) ) {
			return it->second;
		}
		auto const here = impl::location_scope( f.line, f.file );
		if( not constraints_in_progress.insert( key ).second ) {
			constraint_cycle = true;
			fail(
			  std::format( "The where of {} depends on itself: working it out needs "
				             "to know whether {} "
			               "can be called with the same types",
			               function_label( f ),
			               function_label( f ) ) );
		}
		struct finished {
			std::set<std::string> &keys;
			std::string const &key;
			finished( std::set<std::string> &all, std::string const &one )
			  : keys( all )
			  , key( one ) {}
			finished( finished const & ) = delete;
			finished &operator=( finished const & ) = delete;
			~finished( ) {
				keys.erase( key );
			}
		} const finish( constraints_in_progress, key );
		// A function with the parameters, which the condition is checked in
		auto inside = daw::make_unique<ASTNodeStatementFunctionUser>( f.name );
		inside->line = f.line;
		inside->file = f.file;
		inside->owner = f.owner;
		inside->is_unsafe = f.is_unsafe;
		inside->type_bindings = f.type_bindings;
		auto context = function_context{ inside.get( ), false };
		auto *saved = std::exchange( ctx, &context );
		ctx->scopes.emplace_back( );
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			auto const &p = *f.params[n];
			auto param = daw::make_unique<ASTNodeStatementFunctionParam>( p.name );
			param->is_mutable = p.is_mutable;
			param->is_readonly = p.is_readonly;
			param->checked_type = p.type                  ? p.checked_type
			                      : n < arg_types.size( ) ? arg_types[n]
			                                              : nullptr;
			param->line = f.line;
			param->file = f.file;
			auto const t = param->checked_type;
			// As its instance for a Handle is
			inside->is_unsafe =
			  inside->is_unsafe or ( t and is_handle( prog.types.innermost( t ) ) );
			declare( p.name, param.get( ) );
			inside->params.push_back( std::move( param ) );
		}
		auto condition = clone_node( f.where );
		auto const &e = *condition;
		auto const boolean = prog.types.get( "Boolean" );
		auto const t = check_expr( *condition, boolean );
		fail_if( t != boolean,
		         std::format( "where needs a Boolean, not {}", type_name( t ) ) );
		auto met = constant_condition( e );
		if( not met ) {
			// Not decided by types alone, so it is run
			auto const value = evaluate_value( e, boolean, "The where", false );
			met = constant_condition( **value );
			daw_fail_if( not met, "Unexpected value of a where" );
		}
		auto why = std::string( );
		if( not *met ) {
			auto const text = source_text( false_part( e ) );
			auto types = bindings_label( f );
			for( auto const &p : inside->params ) {
				if( types.empty( ) or
				    not f.params[static_cast<std::size_t>( &p - &inside->params[0] )]
				          ->type ) {
					types += std::format( "{}{} as {}",
					                      types.empty( ) ? "" : ", ",
					                      p->name,
					                      type_name( p->checked_type ) );
				}
			}
			why = std::format( "needs {}, which is false{}{}",
			                   text.empty( ) ? "its where to be true" : text,
			                   types.empty( ) ? "" : " for ",
			                   types );
			if( auto const error = error_behind( e ); not error.empty( ) ) {
				why += ".  " + error;
			}
		}
		ctx = saved;
		constraint_nodes.push_back( std::move( inside ) );
		constraint_nodes.push_back( std::move( condition ) );
		unmet_constraints[key] = why;
		return why;
	}
	/// Whether the program can never call a function whose parameters all
	/// have types, as its WHERE is FALSE.  It is then not checked
	bool checker::is_excluded( ASTNodeStatementFunctionUser const &f ) {
		return missing_names.contains( &f ) or
		       ( f.where and states[&f] == CheckState::NotStarted and
		         not unmet_where( f, { } ).empty( ) );
	}
	/// A copy of a function with a pack, for a call's arguments in the pack:
	/// a parameter for each, of the pack's type, or untyped so that the
	/// copy is made for each call's types.  Copying expands the uses of
	/// the pack, see pack_expansion.h.  When no FOREACH uses the pack, a
	/// literal argument stays a literal where the pack is passed on, so the
	/// copy is made for its value
	ASTNodeStatementFunctionUser *
	checker::expand_pack( ASTNodeStatementFunctionUser &f,
	                      std::vector<ASTNodeExpression *> const &pack_args ) {
		auto const count = pack_args.size( );
		auto const &pack = *f.params.back( );
		auto copy_body = [&]( ast::pack_expansion &expansion ) {
			auto *saved = std::exchange( ast::current_expansion, &expansion );
			auto result = f.clone( );
			ast::current_expansion = saved;
			return result;
		};
		// Whether a FOREACH uses the pack, found by copying it once
		auto const uses_key =
		  std::format( "{}:{}", static_cast<void *>( &f ), count );
		if( not pack_foreach.contains( uses_key ) ) {
			auto probe = ast::pack_expansion{ pack.name, count };
			(void)copy_body( probe );
			pack_foreach[uses_key] = probe.has_foreach;
		}
		auto literals = std::vector<ASTNodeExpression const *>( count );
		auto key = uses_key;
		if( not pack_foreach[uses_key] and not pack.type ) {
			for( std::size_t n = 0; n < count; ++n ) {
				if( is_untyped_literal( *pack_args[n] ) ) {
					literals[n] = pack_args[n];
					key += std::format( "|{}={}", n, pack_args[n]->to_json( ) );
				}
			}
		}
		if( auto it = expansions.find( key ); it != expansions.end( ) ) {
			return it->second;
		}
		auto expansion = ast::pack_expansion{ pack.name, count };
		expansion.literals = std::move( literals );
		auto cloned = copy_body( expansion );
		auto *typed = ast::dyn_cast<ASTNodeStatementFunctionUser>( cloned.get( ) );
		fail_if( not typed, "Unexpected function clone" );
		(void)cloned.release( );
		auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
		copy->line = f.line;
		copy->file = f.file;
		copy->params.pop_back( );
		for( std::size_t n = 0; n < count; ++n ) {
			auto param = daw::make_unique<ASTNodeStatementFunctionParam>(
			  ast::pack_element( pack.name, n ) );
			param->type = clone_node( pack.type );
			param->deduced = pack.deduced;
			copy->params.push_back( std::move( param ) );
		}
		auto *result = copy.get( );
		prog.instances.push_back( std::move( copy ) );
		expansions[key] = result;
		prepare_signature( *result );
		return result;
	}
	/// The type of an untyped parameter's default value, as VAR name = value
	/// would have.  The checked copy is kept, as types can refer to it
	TypePtr checker::default_type( ASTNodeStatementFunctionUser const &f,
	                               std::size_t n ) {
		auto const &param = *f.params[n];
		auto const [it, is_new] = default_types.try_emplace( &param );
		if( not is_new ) {
			fail_if( not it->second.type,
			         std::format(
			           "The type of the default value of {} in {} depends on itself",
			           param.name,
			           f.name ) );
			return it->second.type;
		}
		auto const here = impl::location_scope( f.line, f.file );
		it->second.value = clone_node( param.default_value );
		auto *saved = std::exchange( ctx, nullptr );
		auto const *saved_bindings =
		  std::exchange( outer_bindings, &f.type_bindings );
		auto const *saved_class = std::exchange( outer_class, f.owner );
		auto saved_owner = std::exchange(
		  const_owner, f.owner ? constants_of( *f.owner ) : const_owner );
		auto const t = check_expr( *it->second.value, nullptr );
		const_owner = std::move( saved_owner );
		outer_class = saved_class;
		outer_bindings = saved_bindings;
		ctx = saved;
		fail_if( not t,
		         std::format( "The default value of {} in {} has no value",
		                      param.name,
		                      f.name ) );
		// Each check of a lambda makes another type
		fail_if( not prog.lambdas_in( t ).empty( ),
		         std::format(
		           "The default value of {} in {} is or holds a lambda, so the "
		           "parameter needs a "
		           "type, such as std.Function( of function( Int64 ) as Int64 )",
		           param.name,
		           f.name ) );
		it->second.type = t;
		return t;
	}
	/// The argument types of a call of f, followed by those of the untyped
	/// parameters that it leaves to their default values.  A typed parameter
	/// before one of those has no entry, nullptr
	std::vector<TypePtr>
	checker::with_default_types( ASTNodeStatementFunctionUser const &f,
	                             std::vector<TypePtr> arg_types ) {
		for( std::size_t n = arg_types.size( ); n < f.params.size( ); ++n ) {
			auto const &param = *f.params[n];
			if( param.type or not param.default_value ) {
				continue;
			}
			fail_if( param.is_mutable,
			         std::format(
			           "The mutable parameter {} of {} cannot have a default value",
			           param.name,
			           f.name ) );
			auto const t = default_type( f, n );
			arg_types.resize( n );
			arg_types.push_back( t );
		}
		return arg_types;
	}
	ASTNodeStatementFunctionUser *
	checker::instantiate( ASTNodeStatementFunctionUser &generic,
	                      std::vector<TypePtr> const &arg_types ) {
		auto key =
		  std::format( "{}:{}(", static_cast<void *>( &generic ), generic.name );
		for( auto t : arg_types ) {
			key += ( t ? t->display_name( ) : std::string( ) ) + ",";
		}
		if( auto it = instance_cache.find( key ); it != instance_cache.end( ) ) {
			return it->second;
		}
		auto cloned = generic.clone( );
		auto *typed = ast::dyn_cast<ASTNodeStatementFunctionUser>( cloned.get( ) );
		fail_if( not typed, "Unexpected function clone" );
		(void)cloned.release( );
		auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
		copy->line = generic.line;
		copy->file = generic.file;
		for( std::size_t n = 0; n < copy->params.size( ); ++n ) {
			auto &param = copy->params[n];
			if( not param->type ) {
				// An argument of another type than the default value's replaces it
				// for every call of this instance, so it is not checked against it
				if( param->default_value and not param->is_mutable and
				    arg_types[n] != default_type( generic, n ) ) {
					param->default_value.reset( );
				}
				param->type = daw::make_unique<ASTNodeExpressionTypeName>(
				  arg_types[n]->identifier, arg_types[n]->rank );
				param->type->extents = arg_types[n]->extents;
				param->type->known = arg_types[n];
				// An instance for a Handle can only be called where Handles can be
				// used, so it can use them too
				if( is_handle( prog.types.innermost( arg_types[n] ) ) ) {
					copy->is_unsafe = true;
				}
			}
		}
		auto *result = copy.get( );
		if( not generic.foreign_name.empty( ) ) {
			foreign_origin[result] = foreign_origin.contains( &generic )
			                           ? foreign_origin.at( &generic )
			                           : &generic;
			foreign_call[result] = impl::error_location;
		}
		add_callable( callable{ generic.name, is_operator( generic ), result } );
		prog.instances.push_back( std::move( copy ) );
		instance_cache[key] = result;
		prepare_signature( *result );
		ensure_checked( *result );
		return result;
	}
	/// Resolves a call of a FUNCTION or OPERATOR, checks its arguments and
	/// returns the function called, which is a typed instance when the
	/// definition is generic
	/// The function an ALIAS stands for, or name when it is not one
	std::string checker::function_alias( std::string const &name ) const {
		if( name.starts_with( "global." ) ) {
			// Only an ALIAS at the top level, and not one in a block
			auto const top = name.substr( 7 );
			for( auto const &[alias, target] : globals.function_aliases ) {
				if( alias == top ) {
					return target;
				}
			}
			return top;
		}
		auto find = [&]( scope const &s ) -> std::string const * {
			for( auto const &[alias, target] : s.function_aliases ) {
				if( alias == name ) {
					return &target;
				}
			}
			return nullptr;
		};
		if( ctx ) {
			for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( ); ++it ) {
				if( auto const *target = find( *it ); target ) {
					return *target;
				}
			}
		}
		if( auto const *target = in_prelude( ) ? nullptr : find( globals );
		    target ) {
			return *target;
		}
		return name;
	}
	void checker::check_function_alias( std::string const &alias,
	                                    std::string const &target ) const {
		for( auto const &c : callables ) {
			if( c.name == target and not c.is_operator ) {
				return;
			}
		}
		fail( std::format(
		  "alias {}: there is no type or function {}", alias, target ) );
	}
	ASTNodeStatementFunctionUser *
	checker::resolve_call( std::string const &called, bool want_operator,
	                       std::vector<ASTNodeExpression *> const &args,
	                       TypePtr literal_hint,
	                       daw::vector<ast::TypeArgument> const &type_args ) {
		auto const name = want_operator ? called : function_alias( called );
		auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
		auto named = std::vector<ASTNodeStatementFunctionUser *>( );
		auto not_deduced = std::string( );
		// Making a copy for types can add to callables, so they are found first
		if( auto const it = callables_by_name.find( name );
		    it != callables_by_name.end( ) ) {
			for( auto const &c : it->second ) {
				if( c.is_operator != want_operator or is_instance( *c.function ) ) {
					continue;
				}
				// The prelude's std.Function calls the program's callables
				if( not want_operator and is_hidden( *c.function ) and
				    not function_adapters.contains( c.function ) ) {
					continue;
				}
				if( c.function->takes_types( ) or not type_args.empty( ) or
				    accepts_count( *c.function, args.size( ) ) ) {
					named.push_back( c.function );
				}
			}
		}
		for( auto *f : named ) {
			if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
				candidates.push_back( c );
			}
		}
		auto const kind = want_operator ? "operator" : "function";
		auto const count = args.size( ) + type_args.size( );
		if( candidates.empty( ) ) {
			explain_type_arguments( name, named, count, type_args );
			fail_if( not not_deduced.empty( ), not_deduced );
		}
		if( candidates.empty( ) ) {
			auto message = std::format( "There is no {} {} taking {} argument{}",
			                            kind,
			                            name,
			                            count,
			                            count == 1 ? "" : "s" );
			// One of the program's own with other arguments is what was meant
			fail( named.empty( ) and not want_operator and
			          not is_function_name( name )
			        ? unknown_name( name, std::move( message ) )
							: message );
		}
		return resolve_among( name, kind, candidates, args, literal_hint );
	}
	/// Whether an argument is a number's literal that can have type to: a
	/// whole number is any integer, and one with a point any float
	bool checker::literal_can_be( ASTNodeExpression const &e, TypePtr literal,
	                              TypePtr to ) {
		if( not is_untyped_literal( e ) or not literal or not to ) {
			return false;
		}
		auto const lane = lane_type( to );
		return is_integer( literal ) ? is_integer( lane )
		                             : is_float( literal ) and is_float( lane );
	}
	/// Chooses among candidates that accept the number of arguments: the
	/// best match of the argument types.  A generic candidate is
	/// instantiated for the argument types
	ASTNodeStatementFunctionUser *checker::resolve_among(
	  std::string const &name, std::string_view kind,
	  std::vector<ASTNodeStatementFunctionUser *> candidates,
	  std::vector<ASTNodeExpression *> const &args, TypePtr literal_hint ) {
		// A function with a pack is made for the number of arguments, with
		// a parameter for each.  It is then chosen and made for their types
		// as any function is
		for( auto &c : candidates ) {
			if( not c->params.empty( ) and c->params.back( )->is_pack ) {
				c = expand_pack( *c,
				                 std::vector<ASTNodeExpression *>(
				                   args.begin( ) + static_cast<std::ptrdiff_t>(
				                                     c->params.size( ) - 1 ),
				                   args.end( ) ) );
			}
		}
		auto arg_types = std::vector<TypePtr>( args.size( ) );
		auto check_args_for = [&]( ASTNodeStatementFunctionUser const &f ) {
			for( std::size_t n = 0; n < args.size( ); ++n ) {
				auto const &param = f.params[n];
				auto hint = param->type                      ? param->checked_type
				            : is_untyped_literal( *args[n] ) ? literal_hint
				                                             : nullptr;
				arg_types[n] = check_expr( *args[n], hint );
				fail_if( not arg_types[n],
				         std::format( "Argument {} of {} has no value", n + 1, name ) );
			}
		};
		ASTNodeStatementFunctionUser *chosen = nullptr;
		if( candidates.size( ) == 1 ) {
			chosen = candidates.front( );
			check_args_for( *chosen );
			auto const why =
			  unmet_where( *chosen, with_default_types( *chosen, arg_types ) );
			fail_if( not why.empty( ), std::format( "{} {} {}", kind, name, why ) );
		} else {
			for( std::size_t n = 0; n < args.size( ); ++n ) {
				arg_types[n] = check_expr(
				  *args[n], is_untyped_literal( *args[n] ) ? literal_hint : nullptr );
			}
			int best_score = -1;
			bool ambiguous = false;
			auto unmet = std::string( );
			for( auto *c : candidates ) {
				int score = 0;
				for( std::size_t n = 0; n < args.size( ) and score >= 0; ++n ) {
					auto const &param = c->params[n];
					if( not param->type ) {
						continue;
					}
					// A parameter whose type was worked out from the argument is a
					// worse match than one declared with the type, but better than
					// one the argument has to be converted for, and than an
					// untyped one.  T[] is better than T
					auto const at_most = [&] {
						switch( param->deduced ) {
						case ast::Deduced::No:
							return 16;
						case ast::Deduced::Part:
							return 6;
						case ast::Deduced::Whole:
							return 4;
						}
						return 16;
					}( );
					if( param->checked_type == arg_types[n] ) {
						score += at_most;
					} else if( ( not param->is_mutable and
					             views_as( arg_types[n], param->checked_type ) ) or
					           implicitly_convertible( arg_types[n],
					                                   param->checked_type ) or
					           literal_can_be(
					             *args[n], arg_types[n], param->checked_type ) ) {
						// A literal and a view are not conversions, so they rank above
						// an exact generic match, which widening ranks below
						bool const widened =
						  param->deduced == ast::Deduced::No and
						  not literal_can_be(
						    *args[n], arg_types[n], param->checked_type ) and
						  not views_as( arg_types[n], param->checked_type );
						score += widened ? 3 : std::min( at_most, 8 );
					} else if( not param->is_mutable and
					           param->deduced == ast::Deduced::No and
					           can_user_implicitly_convert( arg_types[n],
					                                        param->checked_type ) ) {
						score += 2;
					} else {
						score = -1;
					}
				}
				if( score < 0 or score < best_score ) {
					continue;
				}
				// A WHERE that is FALSE takes a function out of the choice, and of
				// two that match as well, one with a WHERE is chosen
				if( auto why = unmet_where( *c, with_default_types( *c, arg_types ) );
				    not why.empty( ) ) {
					if( unmet.empty( ) ) {
						unmet = std::format( ".  One {} {}", kind, why );
					}
					continue;
				}
				if( kind == "function" and chosen and score == best_score and
				    in_prelude_file( *c ) != in_prelude_file( *chosen ) ) {
					// The program's own function is chosen over one of the prelude's
					if( not in_prelude_file( *c ) ) {
						chosen = c;
						ambiguous = false;
					}
					continue;
				}
				bool const constrained = static_cast<bool>( c->where );
				bool const best_constrained = chosen and chosen->where;
				if( score > best_score or ( constrained and not best_constrained ) ) {
					best_score = score;
					chosen = c;
					ambiguous = false;
				} else if( constrained == best_constrained ) {
					ambiguous = true;
				}
			}
			fail_if( best_score < 0,
			         std::format(
			           "No {} matches the arguments of {}{}", kind, name, unmet ) );
			fail_if( ambiguous, std::format( "The call of {} is ambiguous", name ) );
			check_args_for( *chosen );
		}
		for( std::size_t n = 0; n < args.size( ); ++n ) {
			auto const &param = chosen->params[n];
			if( param->is_mutable ) {
				// The parameter refers to the argument, so the argument has to be
				// a variable of exactly the parameter's type
				auto const *root = lvalue_root( *args[n] );
				fail_if( not root or constant_root( *args[n] ),
				         std::format( "Argument {} of {} is passed to the mutable "
				                      "parameter {}, so it must be a variable",
				                      n + 1,
				                      name,
				                      param->name ) );
				fail_if( param->type and arg_types[n] != param->checked_type,
				         std::format( "Argument {} of {} is passed to the mutable "
				                      "parameter {}, so it must be a {}, not a {}",
				                      n + 1,
				                      name,
				                      param->name,
				                      type_name( param->checked_type ),
				                      type_name( arg_types[n] ) ) );
			} else if( param->type and
			           not views_as( arg_types[n], param->checked_type ) and
			           not can_user_implicitly_convert( arg_types[n],
			                                            param->checked_type ) ) {
				require_convertible( arg_types[n],
				                     param->checked_type,
				                     std::format( "Argument {} of {}", n + 1, name ) );
			}
		}
		for( std::size_t n = 0; n < args.size( ); ++n ) {
			if( not chosen->params[n]->is_mutable or not through_index( *args[n] ) ) {
				continue;
			}
			// A MUTABLE element refers into its array's storage, which moves
			// when the array changes size
			auto const *root = lvalue_root( *args[n] );
			for( std::size_t m = 0; m < args.size( ); ++m ) {
				fail_if(
				  m != n and chosen->params[m]->is_mutable and
				    lvalue_root( *args[m] ) == root and not through_index( *args[m] ),
				  std::format( "Argument {} of {} is an element of an array that "
					             "argument {} also passes to a mutable parameter, "
					             "which could change the array's size",
				               n + 1,
				               name,
				               m + 1 ) );
			}
		}
		fail_if(
		  not chosen->foreign_name.empty( ) and
		    not( ctx and ctx->function->is_unsafe ),
		  std::format( "{} is a lib function.  Calling it is an unsafe operation, "
			             "so it can only be done in an unsafe function",
			             name ) );
		fail_if( chosen->intrinsic == "asm" and
		           not( ctx and ctx->function->is_unsafe ),
		         "asm is an unsafe operation, so it can only be used in an unsafe "
		         "function" );
		// A system call, or an address, can reach any memory
		fail_if(
		  ( is_one_of( chosen->intrinsic, { "syscall", "array_address" } ) or
		    chosen->intrinsic.starts_with( "llvm." ) or
		    chosen->intrinsic.starts_with( "atomic_" ) or
		    is_one_of( chosen->intrinsic,
		               { "handle_store",
		                 "copy_to_handle",
		                 "move_to_handle",
		                 "move_from_handle",
		                 "global_slot",
		                 "tls_slot",
		                 "array_handle",
		                 "array_own_handle",
		                 "make_mutable_view",
		                 "sys_mutable_view",
		                 "sys_readonly_view",
		                 "task_move_in",
		                 "call_task_entry",
		                 "channel_offer",
		                 "channel_offered",
		                 "channel_slot",
		                 "channel_received" } ) or
		    is_view_function( chosen ) ) and
		    not( ctx and ctx->function->is_unsafe ),
		  std::format(
		    "Calling {} is an unsafe operation, so it can only be done in an "
		    "unsafe function",
		    name ) );
		if( chosen->is_generic( ) ) {
			return instantiate( *chosen, with_default_types( *chosen, arg_types ) );
		}
		ensure_checked( *chosen );
		return chosen;
	}
	/// Whether a call with count arguments can call f: parameters with
	/// default values can be left out from the end
	bool checker::accepts_count( ASTNodeStatementFunctionUser const &f,
	                             std::size_t count ) {
		if( f.takes_types( ) ) {
			// Only its copies made for types are called, see candidate
			return false;
		}
		if( not f.params.empty( ) and f.params.back( )->is_pack ) {
			// A pack takes the rest, which can be none
			return count + 1 >= f.params.size( );
		}
		if( count > f.params.size( ) ) {
			return false;
		}
		for( std::size_t n = count; n < f.params.size( ); ++n ) {
			if( not f.params[n]->default_value ) {
				return false;
			}
		}
		return true;
	}
	bool checker::is_instance( ASTNodeStatementFunctionUser const &f ) const {
		// What calls a std.Function's target is called by its name
		if( function_adapters.contains( &f ) ) {
			return false;
		}
		for( auto const &i : prog.instances ) {
			if( i.get( ) == &f ) {
				return true;
			}
		}
		return false;
	}
} // namespace daw::basically::check::detail
