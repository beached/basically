// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

namespace daw::basically::check::detail {
	/// Whether a value of type t is an object.  The type of an expression in
	/// a branch that is never generated can be unknown
	bool checker::object_type( TypePtr t ) {
		return t and is_object( t );
	}
	ASTNodeExpression const *
	checker::strip_brackets( ASTNodeExpression const *e ) {
		while( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( e ) ) {
			e = b->expression.get( );
		}
		return e;
	}
	/// The movable variable an expression is, or null
	ASTNode const *checker::movable_variable( ASTNodeExpression const *e,
	                                          move_context const &moving ) {
		auto const *id = ast::dyn_cast<ASTNodeIdentifier>( strip_brackets( e ) );
		return id and moving.movable.contains( id->declaration ) ? id->declaration
		                                                         : nullptr;
	}
	/// Whether an argument for parameter n of f is copied into it
	bool checker::copied_into( ASTNodeStatementFunctionUser const *f,
	                           std::size_t n ) {
		return f and n < f->params.size( ) and f->params[n]->is_owned;
	}
	/// The uses of movable variables in an expression, in the order they are
	/// evaluated, and the variables it gives a whole new value.  copies is
	/// whether the expression's value is copied into another place
	void checker::find_uses( ASTNode const *n, bool copies, move_context &moving,
	                         std::vector<variable_use> &uses,
	                         decl_set &defined ) const {
		if( not n ) {
			return;
		}
		auto each = [&]( auto const &nodes, auto &&copies_n ) {
			for( std::size_t i = 0; i < nodes.size( ); ++i ) {
				find_uses( nodes[i].get( ), copies_n( i ), moving, uses, defined );
			}
		};
		auto none = []( std::size_t ) {
			return false;
		};
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( n ); id ) {
			if( moving.movable.contains( id->declaration ) ) {
				uses.push_back(
				  { id,
				    id->declaration,
				    copies and not moving.captured.contains( id->declaration ) } );
			}
			return;
		}
		if( auto const *l = ast::dyn_cast<ASTNodeExpressionLambda>( n ); l ) {
			// A lambda that is copied into another place takes its variables
			// with it
			if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
				for( auto const &c : lc->captures ) {
					if( moving.movable.contains( c.source->declaration ) ) {
						uses.push_back(
						  { c.source.get( ), c.source->declaration, copies } );
					}
				}
			}
			return;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( n ); b ) {
			find_uses( b->expression.get( ), copies, moving, uses, defined );
			return;
		}
		if( auto const *a =
		      ast::dyn_cast<ASTNodeExpressionOperatorBuiltinAssignment>( n );
		    a ) {
			auto const *left = strip_brackets( a->left.get( ) );
			auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( left );
			bool const by_setter = ix and ix->assigned and ix->setter;
			// The value is built first, then the old one is replaced.  x = x
			// is not a move
			bool const self_assignment =
			  movable_variable( left, moving ) and
			  movable_variable( left, moving ) ==
			    movable_variable( a->right.get( ), moving );
			find_uses( a->right.get( ),
			           not self_assignment and
			             ( by_setter ? ix->setter->params.back( )->is_owned
			                         : object_type( a->left->checked_type ) ),
			           moving,
			           uses,
			           defined );
			if( auto const *v = movable_variable( left, moving );
			    v and moving.captured.contains( v ) ) {
				// A lambda made before sees the new value, so it needs the
				// variable
				moving.assigned.insert( v );
				uses.push_back(
				  { ast::dyn_cast<ASTNodeIdentifier>( left ), v, false } );
			} else if( v ) {
				defined.insert( v );
				moving.assigned.insert( v );
				// It is counted, so that x = x is not a move
				uses.push_back(
				  { ast::dyn_cast<ASTNodeIdentifier>( left ), v, false, true } );
			} else if( by_setter ) {
				find_uses( ix->target.get( ), false, moving, uses, defined );
				each( ix->indices, none );
			} else {
				find_uses( left, false, moving, uses, defined );
			}
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionFunctionCall>( n );
		    c and c->object_call ) {
			find_uses( c->object_call.get( ), copies, moving, uses, defined );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionMethodCall>( n );
		    c and c->object_call ) {
			find_uses( c->object_call.get( ), copies, moving, uses, defined );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( n );
		    c and c->object_call ) {
			find_uses( c->object_call.get( ), copies, moving, uses, defined );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionFunctionCall>( n ); c ) {
			if( c->constructs and not c->target ) {
				if( c->is_memberwise or c->variant_index ) {
					each( c->params, []( std::size_t ) {
						return true;
					} );
					return;
				}
				// The implicit copy, Point( p ), or a default
				each( c->params, none );
				return;
			}
			each( c->params, [&]( std::size_t i ) {
				return copied_into( c->target, i );
			} );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( n ); m ) {
			find_uses( m->object.get( ), false, moving, uses, defined );
			if( not m->dispatch_targets.empty( ) ) {
				each( m->params, [&]( std::size_t i ) {
					if( i == 0 ) {
						return false;
					}
					for( auto const *t : m->dispatch_targets ) {
						if( not copied_into( t, i - 1 ) ) {
							return false;
						}
					}
					if( m->dispatch_default_target and
					    not copied_into( m->dispatch_default_target, i - 1 ) ) {
						return false;
					}
					return true;
				} );
				return;
			}
			switch( m->array_method ) {
			case ArrayMethod::None:
				each( m->params, [&]( std::size_t i ) {
					return copied_into( m->target, i );
				} );
				return;
			case ArrayMethod::Append:
				each( m->params, [&]( std::size_t i ) {
					return i == 0 and object_type( m->params[0]->checked_type );
				} );
				return;
			case ArrayMethod::Insert:
				each( m->params, [&]( std::size_t i ) {
					return i == 1 and object_type( m->params[1]->checked_type );
				} );
				return;
			case ArrayMethod::Size:
			case ArrayMethod::IsEmpty:
			case ArrayMethod::Rank:
			case ArrayMethod::AppendAll:
			case ArrayMethod::Remove:
			case ArrayMethod::Pop:
			case ArrayMethod::Resize:
			case ArrayMethod::Clear:
			case ArrayMethod::Reserve:
			case ArrayMethod::Fill:
			case ArrayMethod::Reverse:
			case ArrayMethod::Slice:
				each( m->params, none );
				return;
			}
			moving.unknown = true;
			return;
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( n );
		    op ) {
			auto const last = op->target ? op->target->params.size( ) - 1U : 0U;
			if( op->left ) {
				find_uses( op->left.get( ),
				           copied_into( op->target, 0 ),
				           moving,
				           uses,
				           defined );
			}
			find_uses( op->right.get( ),
			           op->target and copied_into( op->target, last ),
			           moving,
			           uses,
			           defined );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( n ); m ) {
			find_uses( m->object.get( ), false, moving, uses, defined );
			return;
		}
		if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( n ); cv ) {
			// A conversion to its own type, or {...} AS Type[], is the value
			// itself
			bool const value_copies = cv->constructor
			                            ? copied_into( cv->constructor, 0 )
			                          : cv->target ? false
			                                       : copies;
			find_uses( cv->expression.get( ), value_copies, moving, uses, defined );
			return;
		}
		if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( n ); ix ) {
			find_uses( ix->target.get( ), false, moving, uses, defined );
			each( ix->indices, none );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( n ); c ) {
			// Type[count]( args ) uses the arguments for every element
			find_uses( c->callee.get( ), false, moving, uses, defined );
			each( c->params, none );
			return;
		}
		if( ast::dyn_cast<ASTNodeExpressionConstantObject>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueEnum>( n ) or
		    // Class( of Type ).name, a CONST
		    ast::dyn_cast<ASTNodeExpressionTypeName>( n ) ) {
			// Only literals, which change, move and throw nothing
			return;
		}
		if( auto const *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( n ); a ) {
			each( a->elements, [&]( std::size_t i ) {
				return object_type( a->elements[i]->checked_type );
			} );
			return;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeExpressionIsType>( n ); t ) {
			find_uses( t->expression.get( ), false, moving, uses, defined );
			return;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( n ) ) {
			if( r->query == "alignof" ) {
				find_uses( r->value.get( ), false, moving, uses, defined );
			}
			return;
		}
		if( ast::dyn_cast<ASTNodeExpressionValueInteger>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueFloat>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueBoolean>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueString>( n ) ) {
			return;
		}
		moving.unknown = true;
	}
	/// What is live before a full expression, given what is live after it.
	/// Decides which of its uses that copy are moves: those of a variable
	/// that is not live after it, and is used only once in it.  extra_def is
	/// a VAR the statement declares
	checker::decl_set
	checker::expression_live( std::vector<ASTNode const *> const &nodes,
	                          bool copies, decl_set const &after,
	                          move_context &moving,
	                          ASTNode const *extra_def ) const {
		auto uses = std::vector<variable_use>( );
		auto defined = decl_set( );
		for( auto const *n : nodes ) {
			find_uses( n, copies, moving, uses, defined );
		}
		auto pinned_after = after;
		pinned_after.insert( moving.pinned.begin( ), moving.pinned.end( ) );
		auto const &after_all = pinned_after;
		// The uses that read the variable.  An assignment that gives it a new
		// value is not one
		auto count = std::map<ASTNode const *, std::size_t>( );
		for( auto const &u : uses ) {
			if( not u.is_definition ) {
				++count[u.decl];
			}
		}
		// Live before: what is live after, less what this gives a new value,
		// and what it reads
		auto live = after;
		for( auto const *d : defined ) {
			live.erase( d );
		}
		if( extra_def ) {
			live.erase( extra_def );
		}
		for( auto const &u : uses ) {
			if( u.copies ) {
				// Its value is not needed afterwards when it is not live, or when this
				// gives it a new value after reading it, as in x = x + y
				bool const replaced =
				  defined.contains( u.decl ) and not moving.pinned.contains( u.decl );
				moving.decisions[u.identifier] =
				  ( replaced or not after_all.contains( u.decl ) ) and
				  count[u.decl] == 1;
			}
			if( not u.is_definition ) {
				live.insert( u.decl );
			}
		}
		live.insert( moving.pinned.begin( ), moving.pinned.end( ) );
		return live;
	}
	/// What is live before a statement, given what is live after it
	checker::decl_set checker::statement_live( ASTNode const *n,
	                                           decl_set const &after,
	                                           move_context &moving ) const {
		if( not n ) {
			return after;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeBlock>( n ); b ) {
			auto live = after;
			for( auto it = b->body.rbegin( ); it != b->body.rend( ); ++it ) {
				live = statement_live( it->get( ), live, moving );
			}
			return live;
		}
		if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( n ); v ) {
			return expression_live(
			  { v->rhs.get( ) }, object_type( v->checked_type ), after, moving, v );
		}
		if( auto const *i = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( n ); i ) {
			if( i->static_condition ) {
				return statement_live( *i->static_condition ? i->true_block.get( )
				                                            : i->false_block.get( ),
				                       after,
				                       moving );
			}
			auto branches = statement_live( i->true_block.get( ), after, moving );
			branches.merge( statement_live( i->false_block.get( ), after, moving ) );
			return expression_live(
			  { i->condition.get( ) }, false, branches, moving );
		}
		if( auto const *l = ast::dyn_cast<ASTNodeStatementLoopLoopEndLoop>( n );
		    l ) {
			// Until what is live at the start of an iteration stops growing
			auto head = decl_set( );
			while( true ) {
				// A FOR loop's step ends it with a BREAK
				moving.loops.emplace_back( after, head );
				auto const step = statement_live( l->step_body.get( ), head, moving );
				moving.loops.pop_back( );
				moving.loops.emplace_back( after, step );
				auto body = statement_live( l->loop_body.get( ), step, moving );
				moving.loops.pop_back( );
				if( body == head ) {
					return head;
				}
				head = std::move( body );
			}
		}
		if( auto const *fe = ast::dyn_cast<ASTNodeStatementLoopForEach>( n ); fe ) {
			// A group that is a variable is looked at before every iteration.
			// Any other is worked out once, before the loop
			auto head = decl_set( );
			while( true ) {
				moving.loops.emplace_back( after, head );
				auto body = statement_live( fe->loop_body.get( ), head, moving );
				moving.loops.pop_back( );
				body.merge( decl_set( after ) );
				if( fe->group_is_variable ) {
					body = expression_live( { fe->group.get( ) }, false, body, moving );
				}
				if( body == head ) {
					break;
				}
				head = std::move( body );
			}
			return fe->group_is_variable
			         ? head
			         : expression_live( { fe->group.get( ) }, false, head, moving );
		}
		if( auto const *sw = ast::dyn_cast<ASTNodeStatementSwitch>( n ); sw ) {
			auto bodies = sw->default_body
			                ? statement_live( sw->default_body.get( ), after, moving )
			                : after;
			auto tested = std::vector<ASTNode const *>{ sw->expression.get( ) };
			for( auto const &c : sw->cases ) {
				bodies.merge( statement_live( c->body.get( ), after, moving ) );
				for( auto const &v : c->values ) {
					tested.push_back( v->first.get( ) );
					tested.push_back( v->last.get( ) );
				}
			}
			return expression_live( tested, false, bodies, moving );
		}
		if( auto const *r = ast::dyn_cast<ASTNodeStatementReturn>( n ); r ) {
			if( auto const *v = movable_variable( r->expression.get( ), moving );
			    v and ast::dyn_cast<ASTNodeStatementVar>( v ) and
			    not moving.captured.contains( v ) and
			    not holds_captures(
			      static_cast<ASTNodeStatementVar const *>( v )->checked_type ) ) {
				moving.returned.insert( v );
			} else if( r->expression ) {
				moving.returns_other = true;
			}
			bool const object =
			  r->expression and object_type( r->expression->checked_type );
			return expression_live( { r->expression.get( ) }, object, { }, moving );
		}
		if( auto const *t = ast::dyn_cast<ASTNodeStatementThrow>( n ); t ) {
			// What reads a variable after it is a CATCH or FINALLY, whose
			// variables are pinned
			bool const object = t->value and object_type( t->value->checked_type );
			return expression_live( { t->value.get( ) }, object, { }, moving );
		}
		if( auto const *t = ast::dyn_cast<ASTNodeStatementTry>( n ); t ) {
			// What the handlers read, worked out on a copy, so that their
			// decisions are made again below
			auto reads = [&]( ASTNode const *handler, decl_set const &out ) {
				auto scratch = moving;
				return statement_live( handler, out, scratch );
			};
			auto const saved = moving.pinned;
			auto const finally_reads = reads( t->finally_body.get( ), { } );
			moving.pinned.insert( finally_reads.begin( ), finally_reads.end( ) );
			auto const finally_live =
			  statement_live( t->finally_body.get( ), after, moving );
			auto catches_live = decl_set( );
			auto handler_reads = decl_set( finally_reads );
			for( auto const &c : t->catches ) {
				catches_live.merge(
				  statement_live( c->body.get( ), finally_live, moving ) );
				auto const r = reads( c->body.get( ), { } );
				handler_reads.insert( r.begin( ), r.end( ) );
			}
			moving.pinned.insert( handler_reads.begin( ), handler_reads.end( ) );
			auto body = statement_live( t->body.get( ), finally_live, moving );
			moving.pinned = saved;
			body.merge( catches_live );
			body.insert( handler_reads.begin( ), handler_reads.end( ) );
			return body;
		}
		if( ast::dyn_cast<ASTNodeStatementBreak>( n ) ) {
			return moving.loops.back( ).first;
		}
		if( ast::dyn_cast<ASTNodeStatementContinue>( n ) ) {
			return moving.loops.back( ).second;
		}
		if( ast::dyn_cast<ASTNodeStatementAlias>( n ) or
		    ast::dyn_cast<ASTNodeStatementConst>( n ) ) {
			return after;
		}
		if( ast::dyn_cast<ASTNodeExpression>( n ) ) {
			return expression_live( { n }, false, after, moving );
		}
		moving.unknown = true;
		return after;
	}
	/// The VARs declared in a block and the blocks inside it
	void checker::collect_vars( ASTNode const *n, decl_set &vars ) {
		if( not n ) {
			return;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeBlock>( n ); b ) {
			for( auto const &item : b->body ) {
				collect_vars( item.get( ), vars );
			}
		} else if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( n ); v ) {
			vars.insert( v );
		} else if( auto const *i = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( n );
		           i ) {
			collect_vars( i->true_block.get( ), vars );
			collect_vars( i->false_block.get( ), vars );
		} else if( auto const *l =
		             ast::dyn_cast<ASTNodeStatementLoopLoopEndLoop>( n );
		           l ) {
			collect_vars( l->loop_body.get( ), vars );
			collect_vars( l->step_body.get( ), vars );
		} else if( auto const *fe = ast::dyn_cast<ASTNodeStatementLoopForEach>( n );
		           fe ) {
			collect_vars( fe->loop_body.get( ), vars );
		} else if( auto const *sw = ast::dyn_cast<ASTNodeStatementSwitch>( n );
		           sw ) {
			collect_vars( sw->default_body.get( ), vars );
			for( auto const &c : sw->cases ) {
				collect_vars( c->body.get( ), vars );
			}
		} else if( auto const *t = ast::dyn_cast<ASTNodeStatementTry>( n ); t ) {
			collect_vars( t->body.get( ), vars );
			for( auto const &c : t->catches ) {
				collect_vars( c->body.get( ), vars );
			}
			collect_vars( t->finally_body.get( ), vars );
		}
	}
	void checker::add_calls( ASTNodeStatementFunctionUser const *f, type_set &out,
	                         throw_walk &walk ) const {
		if( not f ) {
			return;
		}
		if( walk.callees ) {
			walk.callees->push_back( f );
		}
		if( auto it = prog.throws.find( f ); it != prog.throws.end( ) ) {
			out.insert( it->second.begin( ), it->second.end( ) );
			if( auto const slot = prog.slots.find( f ); slot != prog.slots.end( ) ) {
				walk.slot->insert( slot->second.begin( ), slot->second.end( ) );
			}
		}
	}
	/// The types n can throw, out of it.  current is the CATCH n is in, for
	/// THROW without a value
	void checker::throws_of( ASTNode const *n, type_set &out, throw_walk &walk ) {
		if( not n ) {
			return;
		}
		auto each = [&]( auto const &nodes ) {
			for( auto const &node : nodes ) {
				throws_of( node.get( ), out, walk );
			}
		};
		// A left out argument is the parameter's default value, evaluated
		// where it is called
		auto defaults = [&]( ASTNodeStatementFunctionUser const *f,
		                     std::size_t given ) {
			if( f ) {
				for( auto i = given; i < f->params.size( ); ++i ) {
					throws_of( f->params[i]->default_value.get( ), out, walk );
				}
			}
		};
		if( auto const *b = ast::dyn_cast<ASTNodeBlock>( n ); b ) {
			each( b->body );
			return;
		}
		if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( n ); v ) {
			throws_of( v->rhs.get( ), out, walk );
			return;
		}
		if( auto const *i = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( n ); i ) {
			if( i->static_condition ) {
				throws_of( *i->static_condition ? i->true_block.get( )
				                                : i->false_block.get( ),
				           out,
				           walk );
				return;
			}
			throws_of( i->condition.get( ), out, walk );
			throws_of( i->true_block.get( ), out, walk );
			throws_of( i->false_block.get( ), out, walk );
			return;
		}
		if( auto const *l = ast::dyn_cast<ASTNodeStatementLoopLoopEndLoop>( n );
		    l ) {
			throws_of( l->loop_body.get( ), out, walk );
			throws_of( l->step_body.get( ), out, walk );
			return;
		}
		if( auto const *fe = ast::dyn_cast<ASTNodeStatementLoopForEach>( n ); fe ) {
			throws_of( fe->group.get( ), out, walk );
			add_calls( fe->size_function, out, walk );
			add_calls( fe->has_function, out, walk );
			add_calls( fe->getter, out, walk );
			add_calls( fe->setter, out, walk );
			throws_of( fe->loop_body.get( ), out, walk );
			return;
		}
		if( auto const *sw = ast::dyn_cast<ASTNodeStatementSwitch>( n ); sw ) {
			throws_of( sw->expression.get( ), out, walk );
			for( auto const &c : sw->cases ) {
				for( auto const &v : c->values ) {
					throws_of( v->first.get( ), out, walk );
					throws_of( v->last.get( ), out, walk );
				}
				throws_of( c->body.get( ), out, walk );
			}
			throws_of( sw->default_body.get( ), out, walk );
			return;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeStatementReturn>( n ); r ) {
			throws_of( r->expression.get( ), out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>( n ); c ) {
			throws_of( c->value.get( ), out, walk );
			return;
		}
		if( ast::dyn_cast<ASTNodeStatementBreak>( n ) or
		    ast::dyn_cast<ASTNodeStatementContinue>( n ) or
		    ast::dyn_cast<ASTNodeStatementAlias>( n ) ) {
			return;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeStatementThrow>( n ); t ) {
			if( t->value and not t->rethrows ) {
				throws_of( t->value.get( ), out, walk );
				out.insert( t->value->checked_type );
				walk.slot->insert( t->value->checked_type );
				return;
			}
			walk.rethrown.insert( t->rethrows );
			if( t->rethrows->checked_type ) {
				out.insert( t->rethrows->checked_type );
				walk.slot->insert( t->rethrows->checked_type );
			} else {
				auto const &reaching = prog.caught[t->rethrows];
				out.insert( reaching.begin( ), reaching.end( ) );
				walk.slot->insert( reaching.begin( ), reaching.end( ) );
			}
			return;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeStatementTry>( n ); t ) {
			auto remaining = type_set( );
			auto own = type_set( );
			auto *const outer = std::exchange( walk.slot, &own );
			throws_of( t->body.get( ), remaining, walk );
			walk.slot = outer;
			auto const body = remaining;
			for( auto const &c : t->catches ) {
				if( c->checked_type ) {
					remaining.erase( c->checked_type );
				} else {
					prog.caught[c.get( )] = std::exchange( remaining, { } );
				}
			}
			out.insert( remaining.begin( ), remaining.end( ) );
			// An error thrown again only goes to the slot outside when it gets out
			// of its CATCH, and is not caught again inside it
			bool shared = not remaining.empty( );
			for( auto const &c : t->catches ) {
				auto from_catch = type_set( );
				throws_of( c->body.get( ), from_catch, walk );
				out.insert( from_catch.begin( ), from_catch.end( ) );
				if( walk.rethrown.contains( c.get( ) ) ) {
					shared =
					  shared or
					  ( c->checked_type ? from_catch.contains( c->checked_type )
					                    : std::ranges::any_of(
					                        prog.caught[c.get( )], [&]( TypePtr error ) {
						                        return from_catch.contains( error );
					                        } ) );
				}
			}
			if( shared ) {
				outer->insert( own.begin( ), own.end( ) );
				own.clear( );
			}
			prog.tries[t] = {
			  shared, not remaining.empty( ), body, std::move( own ) };
			auto from_finally = type_set( );
			throws_of( t->finally_body.get( ), from_finally, walk );
			if( not from_finally.empty( ) ) {
				walk.problems.push_back(
				  std::format( "A finally can throw {}, but it cannot throw, as it "
					             "also runs while an error "
				               "leaves.  Catch it inside",
				               type_name( *from_finally.begin( ) ) ) );
			}
			return;
		}
		// Expressions
		if( ast::dyn_cast<ASTNodeIdentifier>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueInteger>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueFloat>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueBoolean>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueString>( n ) ) {
			return;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( n ); b ) {
			throws_of( b->expression.get( ), out, walk );
			return;
		}
		if( auto const *a =
		      ast::dyn_cast<ASTNodeExpressionOperatorBuiltinAssignment>( n );
		    a ) {
			throws_of( a->right.get( ), out, walk );
			throws_of( a->left.get( ), out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionFunctionCall>( n );
		    c and c->object_call ) {
			throws_of( c->object_call.get( ), out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionMethodCall>( n );
		    c and c->object_call ) {
			throws_of( c->object_call.get( ), out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( n );
		    c and c->object_call ) {
			throws_of( c->object_call.get( ), out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionFunctionCall>( n ); c ) {
			each( c->params );
			add_calls( c->target, out, walk );
			defaults( c->target, c->params.size( ) );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( n ); m ) {
			throws_of( m->object.get( ), out, walk );
			each( m->params );
			add_calls( m->target, out, walk );
			defaults( m->target, m->params.size( ) );
			for( auto const *t : m->dispatch_targets ) {
				add_calls( t, out, walk );
			}
			if( m->dispatch_default_target ) {
				add_calls( m->dispatch_default_target, out, walk );
			}
			return;
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( n );
		    op ) {
			throws_of( op->left.get( ), out, walk );
			throws_of( op->right.get( ), out, walk );
			add_calls( op->target, out, walk );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( n ); m ) {
			throws_of( m->object.get( ), out, walk );
			return;
		}
		if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( n ); cv ) {
			throws_of( cv->expression.get( ), out, walk );
			add_calls( cv->target, out, walk );
			add_calls( cv->constructor, out, walk );
			return;
		}
		if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( n ); ix ) {
			throws_of( ix->target.get( ), out, walk );
			each( ix->indices );
			add_calls( ix->getter, out, walk );
			add_calls( ix->setter, out, walk );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( n ); c ) {
			throws_of( c->callee.get( ), out, walk );
			each( c->params );
			auto made = type_set( );
			add_calls( c->constructor, made, walk );
			if( not made.empty( ) ) {
				walk.problems.push_back(
				  std::format( "Making several {} at once with a constructor that can "
				               "throw {} is not "
				               "supported yet.  Make them one at a time",
				               c->constructor->owner->name,
				               type_name( *made.begin( ) ) ) );
			}
			return;
		}
		if( ast::dyn_cast<ASTNodeExpressionConstantObject>( n ) or
		    ast::dyn_cast<ASTNodeExpressionValueEnum>( n ) or
		    // Class( of Type ).name, a CONST
		    ast::dyn_cast<ASTNodeExpressionTypeName>( n ) ) {
			// Only literals, which change, move and throw nothing
			return;
		}
		if( auto const *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( n ); a ) {
			each( a->elements );
			return;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeExpressionIsType>( n ); t ) {
			throws_of( t->expression.get( ), out, walk );
			return;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( n ) ) {
			if( r->query == "alignof" ) {
				throws_of( r->value.get( ), out, walk );
			}
			return;
		}
		if( ast::dyn_cast<ASTNodeExpressionLambda>( n ) ) {
			// Making one only records where its variables are.  Calling it is a
			// call of its OPERATOR ()
			return;
		}
		fail( std::format( "Unexpected {} while finding what can be thrown",
		                   node_kind( *n ) ) );
	}
	/// Works out the types each function can throw, which grow through the
	/// calls until nothing changes.  Then makes sure that what runs while an
	/// error leaves, or that the compiler calls on its own, cannot throw
	void checker::analyse_throws( ) {
		if( prog.thrown_types.empty( ) ) {
			return;
		}
		auto walk = throw_walk( );
		auto const &fns = analysed_functions( );
		auto prev_changed =
		  std::unordered_set<ASTNodeStatementFunctionUser const *>( );
		auto next_changed =
		  std::unordered_set<ASTNodeStatementFunctionUser const *>( );
		auto fn_problems =
		  std::unordered_map<ASTNodeStatementFunctionUser const *, std::string>( );
		bool first_pass = true;
		bool changed = true;
		while( changed ) {
			changed = false;
			next_changed.clear( );
			for( auto const *f : fns ) {
				auto cached = fn_body_callees.find( f );
				bool const is_special =
				  f->intrinsic == "task_take" or f->intrinsic == "isolated_throw";
				if( not first_pass and not is_special and
				    cached != fn_body_callees.end( ) ) {
					bool dep_changed = false;
					for( auto const *callee : cached->second ) {
						if( prev_changed.contains( callee ) ) {
							dep_changed = true;
							break;
						}
					}
					if( not dep_changed ) {
						continue;
					}
				}
				auto thrown = type_set( );
				auto slot = type_set( );
				walk.slot = &slot;
				walk.problems.clear( );
				auto direct = std::vector<ASTNodeStatementFunctionUser const *>( );
				bool const collect = cached == fn_body_callees.end( );
				walk.callees = collect ? &direct : nullptr;
				throws_of( f->body.get( ), thrown, walk );
				walk.callees = nullptr;
				if( collect ) {
					if( auto const st = states.find( f );
					    st != states.end( ) and st->second == CheckState::Done ) {
						std::sort( direct.begin( ), direct.end( ) );
						direct.erase( std::unique( direct.begin( ), direct.end( ) ),
						              direct.end( ) );
						fn_body_callees.emplace( f, std::move( direct ) );
					}
				}
				if( walk.problems.empty( ) ) {
					fn_problems.erase( f );
				} else {
					fn_problems[f] = walk.problems.front( );
				}
				if( f->intrinsic == "task_take" ) {
					// What any task with this type of result can throw
					for( auto const &[t, adapter] : task_adapters ) {
						if( adapter->checked_result_type == f->checked_result_type ) {
							add_calls( adapter, thrown, walk );
						}
					}
				}
				if( f->intrinsic == "isolated_throw" ) {
					// What the function of the entry can throw
					auto const *adapter =
					  static_cast<ASTNodeStatementFunctionUser const *>(
					    f->params[0]->callback_adapter );
					for( auto const &entry : prog.isolated ) {
						if( entry.adapter != adapter ) {
							continue;
						}
						add_calls( adapter, thrown, walk );
						for( auto const &error : entry.errors ) {
							add_calls( error.rethrow, thrown, walk );
						}
					}
				}
				if( thrown.empty( ) ) {
					continue;
				}
				auto &known = prog.throws[f];
				auto &known_slot = prog.slots[f];
				if( known.size( ) != thrown.size( ) or
				    known_slot.size( ) != slot.size( ) ) {
					known = std::move( thrown );
					known_slot = std::move( slot );
					next_changed.insert( f );
					changed = true;
				}
			}
			first_pass = false;
			prev_changed.swap( next_changed );
		}
		if( not fn_problems.empty( ) ) {
			for( auto const *f : fns ) {
				if( auto const it = fn_problems.find( f ); it != fn_problems.end( ) ) {
					fail( it->second );
				}
			}
		}
		for( auto const &[t, adapter] : task_adapters ) {
			auto const it = prog.throws.find( adapter );
			if( it == prog.throws.end( ) ) {
				continue;
			}
			// Where the callable is, as the adapter is made in the prelude
			auto const *callable = class_of( t )->decl;
			auto const here = impl::location_scope( callable->line, callable->file );
			for( auto const error : it->second ) {
				auto seen = std::set<TypePtr>( );
				auto const why = not_sendable( error, seen );
				fail_if( not why.empty( ),
				         std::format( "A task's {} can throw {}, which cannot be given "
				                      "to the thread that waits "
				                      "for it: {}",
				                      type_name( t ),
				                      type_name( error ),
				                      why ) );
			}
		}
		auto cannot_throw = [&]( ASTNodeStatementFunctionUser const *f,
		                         std::string const &what,
		                         std::string const &why ) {
			if( auto it = prog.throws.find( f ); f and it != prog.throws.end( ) ) {
				fail( std::format( "{} can throw {}, but {}.  Catch it inside",
				                   what,
				                   type_name( *it->second.begin( ) ),
				                   why ) );
			}
		};
		for( auto const &[t, ci] : prog.classes ) {
			auto const &name = ci.decl->name;
			cannot_throw(
			  ci.destructor,
			  "The destructor of class " + name,
			  "a destructor cannot throw, as it runs while an error leaves" );
			cannot_throw(
			  ci.copy_constructor,
			  "The copy constructor of class " + name,
			  "objects are copied in places that do not look for errors" );
			cannot_throw(
			  ci.default_constructor,
			  "The default constructor of class " + name,
			  "it is not supported yet, as arrays and member variables make objects "
			  "with it" );
			for( auto const *m : ci.members ) {
				auto thrown = type_set( );
				auto unused = type_set( );
				walk.slot = &unused;
				throws_of( m->rhs.get( ), thrown, walk );
				fail_if( not thrown.empty( ),
				         std::format(
				           "In class {}: the value of the member variable {} can throw "
				           "{}, which is not supported yet",
				           name,
				           m->identifier->identifier_name,
				           type_name( *thrown.begin( ) ) ) );
			}
		}
		for( auto const &site : musttail_calls ) {
			bool const caller_throws = prog.throws.contains( site.caller );
			bool const callee_throws = prog.throws.contains( site.callee );
			if( caller_throws != callee_throws ) {
				auto const here =
				  impl::location_scope( site.where.line, site.where.file );
				fail(
				  std::format( "tail_return requires caller ({}) and callee ({}) "
					             "to both throw or neither throw",
				               site.caller->name,
				               site.callee->name ) );
			}
		}
	}
	/// Finds the moves of one function.  Gives whether it made a parameter
	/// owned, which can make more moves in the functions that call it
	bool checker::analyse_function_moves( ASTNodeStatementFunctionUser &f ) {
		auto moving = move_context( );
		auto vars = decl_set( );
		collect_vars( f.body.get( ), vars );
		// A variable that several lambdas refer to stays where it is, as does
		// an array of lambdas, whose elements can refer to variables
		auto add = [&]( ASTNode const *v, TypePtr t ) {
			auto const it = captured_variables.find( v );
			bool const captured = it != captured_variables.end( );
			if( not object_type( t ) or ( captured and it->second > 1U ) or
			    ( ( is_array( t ) or is_fixed_array( t ) ) and
			      holds_captures( t ) ) ) {
				return;
			}
			moving.movable.insert( v );
			if( captured ) {
				moving.captured.insert( v );
			}
		};
		for( auto const *v : vars ) {
			add( v, static_cast<ASTNodeStatementVar const *>( v )->checked_type );
		}
		for( auto const &p : f.params ) {
			bool const needed =
			  std::ranges::any_of( f.contracts, [&]( auto const &c ) {
				  return c.post and
				         ( std::ranges::find( c.parameters, p.get( ) ) !=
				             c.parameters.end( ) or
				           std::ranges::find( c.message_parameters, p.get( ) ) !=
				             c.message_parameters.end( ) );
			  } );
			if( not p->is_mutable and not needed ) {
				add( p.get( ), p->checked_type );
			}
		}
		(void)statement_live( f.body.get( ), { }, moving );
		if( moving.unknown ) {
			return false;
		}
		bool owned_more = false;
		for( auto const &[id, is_move] : moving.decisions ) {
			if( not is_move ) {
				continue;
			}
			// What a result views is the caller's, and stays where it is
			if( auto const *p =
			      ast::dyn_cast<ASTNodeStatementFunctionParam>( id->declaration );
			    p and p->is_viewed ) {
				continue;
			}
			prog.moves.insert( id );
			prog.moved_from.insert( id->declaration );
			for( auto &p : f.params ) {
				if( p.get( ) == id->declaration and not p->is_owned ) {
					p->is_owned = true;
					owned_more = true;
				}
			}
		}
		for( auto const *v : vars ) {
			auto const *var = static_cast<ASTNodeStatementVar const *>( v );
			auto const *id = var->rhs ? ast::dyn_cast<ASTNodeIdentifier>(
			                              strip_brackets( var->rhs.get( ) ) )
			                          : nullptr;
			if( not var->requested_alignment and id and prog.moves.contains( id ) and
			    not moving.assigned.contains( id->declaration ) and
			    id->checked_type == var->checked_type ) {
				prog.shared_moves.insert( var );
			}
		}
		if( moving.returned.size( ) == 1 and not moving.returns_other ) {
			auto const *var = *moving.returned.begin( );
			if( not static_cast<ASTNodeStatementVar const *>( var )
			          ->requested_alignment and
			    not prog.shared_moves.contains( var ) ) {
				prog.result_vars[&f] = var;
			}
		}
		return owned_more;
	}
	/// Finds the moves of every function.  A function that moves a parameter
	/// on owns it, so its callers can move into it; repeat until no more
	/// parameters become owned
	void checker::analyse_moves( ) {
		for( auto const *cf : analysed_functions( ) ) {
			auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
			for( auto &p : f.params ) {
				p->is_owned = p->needs_copy;
			}
			if( f.intrinsic == "move_to_handle" and
			    object_type( f.params[1]->checked_type ) ) {
				// The object is the memory's from then on
				f.params[1]->is_owned = true;
			}
		}
		bool owned_more = true;
		while( owned_more ) {
			owned_more = false;
			prog.moves.clear( );
			prog.moved_from.clear( );
			prog.shared_moves.clear( );
			prog.result_vars.clear( );
			for( auto const *cf : analysed_functions( ) ) {
				auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
				if( f.body and f.intrinsic.empty( ) and f.foreign_name.empty( ) ) {
					owned_more = analyse_function_moves( f ) or owned_more;
				}
			}
		}
	}
	/// The parts of the prelude's text support that the compiler calls
	void checker::find_string_functions( ) {
		auto const units = prog.types.get( "Char8", 1 );
		for( auto const &c : callables ) {
			if( not c.is_operator and c.name == "__DecodeLossy" ) {
				prog.string_from_argument = c.function;
			}
		}
		prog.text_type = units;
		prog.string_store = find_member( *class_of( prog.string_type ), "store" );
		fail_if( not prog.string_store or
		           not class_of( prog.string_store->checked_type ) or
		           class_of( prog.string_store->checked_type )->decl->name !=
		             "__TextStore",
		         "The prelude's String needs the member store, a __TextStore" );
		prog.string_places = find_member( *class_of( prog.string_type ), "places" );
		if( prog.string_places ) {
			if( auto *boxed = class_of( prog.string_places->checked_type ); boxed ) {
				ensure_members( *boxed );
				if( boxed->maybe ) {
					if( auto *places = class_of( boxed->maybe->checked_type ); places ) {
						ensure_members( *places );
						prog.char_places_count = find_member( *places, "count" );
					}
				}
			}
		}
		fail_if( not prog.string_from_argument,
		         "The prelude needs function __DecodeLossy( units as Char8[] ) as "
		         "String" );
	}
	/// An OPERATOR has no namespace, so a library's has to be for a type of
	/// its own, or two libraries could have the same one
	void checker::check_library_operator(
	  ASTNodeStatementFunctionUser const &f ) const {
		if( not options->files->is_library( f.file ) ) {
			return;
		}
		auto const &library = options->files->unit_of( f.file ).name;
		auto is_own = [&]( ast::ASTNodeExpressionTypeName const *t ) {
			auto const name = t ? t->display_name( ) : std::string( );
			for( auto at = name.find( library + "." ); at != std::string::npos;
			     at = name.find( library + ".", at + 1 ) ) {
				if( at == 0 or name[at - 1] == ' ' ) {
					return true;
				}
			}
			return false;
		};
		auto const own =
		  std::any_of( f.params.begin( ), f.params.end( ), [&]( auto const &p ) {
			  return is_own( p->checked_type
			                   ? p->checked_type
						: ast::dyn_cast<ast::ASTNodeExpressionTypeName>( p->type.get( ) ) );
		  } );
		auto const here = impl::location_scope( f.line, f.file );
		fail_if( not own,
		         std::format( "operator {} in library {} needs a parameter of one "
		                      "of the library's own types",
		                      f.name,
		                      library ) );
	}
} // namespace daw::basically::check::detail
