// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

#include "daw/basically/ast/payload_binding.h"

namespace daw::basically::check::detail {
	// ************************************************************
	// What functions change
	// ************************************************************
	/// The variable an expression refers to, for working out what a
	/// function changes.  A member's name inside a member function is self,
	/// which is the function itself
	ASTNode const *
	checker::changed_root( ASTNodeExpression const *e,
	                       ASTNodeStatementFunctionUser const &self ) const {
		if( not e ) {
			return nullptr;
		}
		if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
			if( prog.member_of.contains( id->declaration ) ) {
				// Changing a CACHE VAR does not change its object
				if( auto const *v =
				      dynamic_cast<ASTNodeStatementVar const *>( id->declaration );
				    v and v->is_cache ) {
					return nullptr;
				}
				return &self;
			}
			// Changing a FOREACH element changes the group
			if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>(
			      id->declaration );
			    fe and fe->group_is_variable ) {
				return changed_root( fe->group.get( ), self );
			}
			// Changing a payload binding changes the variant
			if( auto const binding = ast::as_payload_binding( id->declaration );
			    binding.source ) {
				return changed_root( binding.source, self );
			}
			return id->declaration;
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( e );
		    m ) {
			if( m->declaration and m->declaration->is_cache ) {
				return nullptr;
			}
			return changed_root( m->object.get( ), self );
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e );
		    ix and not ix->created_element ) {
			if( ix->target->checked_type ) {
				if( auto const it = prog.classes.find( ix->target->checked_type );
				    it != prog.classes.end( ) and it->second.is_mutable_view ) {
					return nullptr;
				}
			}
			return changed_root( ix->target.get( ), self );
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e );
		    b ) {
			return changed_root( b->expression.get( ), self );
		}
		return nullptr;
	}
	/// Whether calling f changes the object it is called on, or, for
	/// of_memory, memory that it refers to
	bool checker::changes_self( ASTNodeStatementFunctionUser const *f ) const {
		return f and ( of_memory ? f->changes_memory : f->mutates_me );
	}
	/// The variables that a Handle, or an object with one in it, is of or is
	/// worked out from
	checker::node_set
	checker::handle_roots( ASTNodeExpression const *e,
	                       ASTNodeStatementFunctionUser const &self ) const {
		e = strip_brackets( e );
		if( not e ) {
			return { };
		}
		if( auto const *c =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
		    c ) {
			if( c->object_call ) {
				return handle_roots( c->object_call.get( ), self );
			}
			if( c->constructs and not c->target ) {
				if( c->is_memberwise or c->variant_index ) {
					auto out = node_set{ };
					for( auto const &p : c->params ) {
						auto r = copied_roots( p.get( ), self );
						out.insert( r.begin( ), r.end( ) );
					}
					return out;
				}
				// The implicit copy
				return c->params.size( ) == 1
				         ? copied_roots( c->params.front( ).get( ), self )
				         : node_set{ };
			}
			if( not c->target ) {
				return { };
			}
			if( c->constructs ) {
				return handles_out( *c->target, objects_from, { }, c->params, self );
			}
			if( is_one_of( c->target->intrinsic,
			               { "handle_offset",
			                 "array_handle",
			                 "array_own_handle",
			                 "take_value" } ) ) {
				return handle_roots( c->params.front( ).get( ), self );
			}
			return handles_out(
			  *c->target, results_from, own_object( *c, self ), c->params, self );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( e );
		    c ) {
			if( c->object_call ) {
				return handle_roots( c->object_call.get( ), self );
			}
			if( c->array_method == ArrayMethod::Slice ) {
				return copied_roots( c->object.get( ), self );
			}
			auto const object = handle_roots( c->object.get( ), self );
			// Other methods of an array, such as pop, give its elements
			return c->target ? handles_out(
			                     *c->target, results_from, object, c->params, self )
			                 : object;
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( e ); c ) {
			if( c->object_call ) {
				return handle_roots( c->object_call.get( ), self );
			}
			// An array, each element of which is made from the arguments
			if( c->constructor ) {
				return handles_out(
				  *c->constructor, objects_from, { }, c->params, self );
			}
			return c->params.size( ) == 1
			         ? copied_roots( c->params.front( ).get( ), self )
			         : node_set{ };
		}
		if( auto const *op =
		      dynamic_cast<ASTNodeExpressionOperatorCall const *>( e );
		    op ) {
			if( not op->target ) {
				return { };
			}
			auto args = std::vector<ASTNodeExpression const *>( );
			if( op->left ) {
				args.push_back( op->left.get( ) );
			}
			args.push_back( op->right.get( ) );
			return handles_out( *op->target, results_from, { }, args, self );
		}
		if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( e );
		    cv ) {
			auto const args =
			  std::vector<ASTNodeExpression const *>{ cv->expression.get( ) };
			if( cv->target ) {
				return handles_out( *cv->target,
				                    results_from,
				                    handle_roots( args.front( ), self ),
				                    std::vector<ASTNodeExpression const *>( ),
				                    self );
			}
			if( cv->function ) {
				return handles_out( *cv->function, results_from, { }, args, self );
			}
			if( cv->constructor ) {
				return handles_out( *cv->constructor, objects_from, { }, args, self );
			}
			return copied_roots( args.front( ), self );
		}
		if( auto const *a =
		      dynamic_cast<ASTNodeExpressionArrayLiteral const *>( e );
		    a ) {
			auto result = node_set( );
			for( auto const &item : a->elements ) {
				result.merge( copied_roots( item.get( ), self ) );
			}
			return result;
		}
		auto const *root = changed_root( e, self );
		return root ? node_set{ root } : node_set{ };
	}
	/// The object of a member function that is called by name, which is self
	checker::node_set
	checker::own_object( ASTNodeExpressionFunctionCall const &c,
	                     ASTNodeStatementFunctionUser const &self ) {
		return c.target and c.target->owner and not c.constructs ? node_set{ &self }
		                                                         : node_set{ };
	}
	/// Whether a Handle is one of root, or is worked out from one, also
	/// through other variables and functions.  The order that variables are
	/// given values in does not matter
	bool checker::handle_of( ASTNodeExpression const *e, ASTNode const *root,
	                         ASTNodeStatementFunctionUser const &self ) const {
		return handle_sources( handle_roots( e, self ) ).contains( root );
	}
	/// Variables, and all those whose Handles they can hold
	checker::node_set checker::handle_sources( node_set const &variables ) const {
		auto result = node_set( );
		auto next =
		  std::vector<ASTNode const *>( variables.begin( ), variables.end( ) );
		while( not next.empty( ) ) {
			auto const *v = next.back( );
			next.pop_back( );
			if( not v or not result.insert( v ).second ) {
				continue;
			}
			if( auto const it = handles_from.find( v ); it != handles_from.end( ) ) {
				next.insert( next.end( ), it->second.begin( ), it->second.end( ) );
			}
		}
		return result;
	}
	/// The variables that what is made from a value, by a copy or move, has
	/// Handles of.  A class with a copy constructor makes copies that have
	/// their own memory, but a function's own variable may be moved
	checker::node_set
	checker::copied_roots( ASTNodeExpression const *value,
	                       ASTNodeStatementFunctionUser const &self ) const {
		value = strip_brackets( value );
		if( not value or not value->checked_type ) {
			return { };
		}
		auto const [holds, has_copy] = handle_facts( value->checked_type );
		if( not holds ) {
			return { };
		}
		if( has_copy and changed_root( value, self ) ) {
			auto const *id = dynamic_cast<ASTNodeIdentifier const *>( value );
			if( not id or not dynamic_cast<ASTNodeStatementVar const *>(
			                changed_root( id, self ) ) ) {
				return { };
			}
		}
		return handle_roots( value, self );
	}
	/// Finds what the variables in n are given Handles from, and what self
	/// returns them from.  Returns whether it found more than before
	bool checker::find_handles( ASTNode const *n,
	                            ASTNodeStatementFunctionUser const &self ) {
		if( not n ) {
			return false;
		}
		bool more = false;
		auto add = [&]( auto &to, ASTNode const *variable, node_set const &from ) {
			for( auto const *v : from ) {
				if( v != variable or &to == &results_from ) {
					more = to[variable].insert( v ).second or more;
				}
			}
		};
		auto visit = [&]( auto const &node ) {
			more = find_handles( node.get( ), self ) or more;
		};
		auto given = [&]( ASTNode const *variable, node_set const &from ) {
			if( variable ) {
				add( variable == &self ? objects_from : handles_from, variable, from );
			}
		};
		// What a function gives its MUTABLE arguments, and its object
		auto call = [&]( ASTNodeStatementFunctionUser const *target,
		                 ASTNode const *on,
		                 node_set const &object,
		                 auto const &args ) {
			if( target and target->intrinsic == "swap" and args.size( ) == 2 ) {
				given( changed_root( &*args[0], self ),
				       handle_roots( &*args[1], self ) );
				given( changed_root( &*args[1], self ),
				       handle_roots( &*args[0], self ) );
				return;
			}
			if( target and on ) {
				given( on, handles_out( *target, objects_from, object, args, self ) );
			}
			for( std::size_t p = 0;
			     target and p < args.size( ) and p < target->params.size( );
			     ++p ) {
				if( target->params[p]->is_mutable ) {
					given( changed_root( &*args[p], self ),
					       handles_out( *target,
					                    handles_from,
					                    object,
					                    args,
					                    self,
					                    target->params[p].get( ) ) );
				}
			}
		};
		if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
			for( auto const &item : b->body ) {
				visit( item );
			}
		} else if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n );
		           v ) {
			visit( v->rhs );
			given( v, copied_roots( v->rhs.get( ), self ) );
		} else if( auto const *a = dynamic_cast<
		             ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
		           a ) {
			visit( a->right );
			given( changed_root( a->left.get( ), self ),
			       copied_roots( a->right.get( ), self ) );
		} else if( auto const *ret =
		             dynamic_cast<ASTNodeStatementReturn const *>( n );
		           ret ) {
			visit( ret->expression );
			add( results_from, &self, copied_roots( ret->expression.get( ), self ) );
		} else if( auto const *i =
		             dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
		           i ) {
			visit( i->condition );
			if( not i->static_condition or *i->static_condition ) {
				visit( i->true_block );
			}
			if( not i->static_condition or not *i->static_condition ) {
				visit( i->false_block );
			}
		} else if( auto const *l =
		             dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n );
		           l ) {
			visit( l->loop_body );
			visit( l->step_body );
		} else if( auto const *fe =
		             dynamic_cast<ASTNodeStatementLoopForEach const *>( n );
		           fe ) {
			visit( fe->group );
			visit( fe->loop_body );
		} else if( auto const *sw =
		             dynamic_cast<ASTNodeStatementSwitch const *>( n );
		           sw ) {
			visit( sw->expression );
			for( auto const &c : sw->cases ) {
				visit( c->body );
			}
			visit( sw->default_body );
		} else if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n );
		           t ) {
			visit( t->body );
			for( auto const &c : t->catches ) {
				visit( c->body );
			}
			visit( t->finally_body );
		} else if( auto const *br =
		             dynamic_cast<ASTNodeExpressionBracketed const *>( n );
		           br ) {
			visit( br->expression );
		} else if( auto const *op =
		             dynamic_cast<ASTNodeExpressionOperatorCall const *>( n );
		           op ) {
			visit( op->left );
			visit( op->right );
		} else if( auto const *fc =
		             dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
		           fc ) {
			if( fc->object_call ) {
				visit( fc->object_call );
			} else {
				for( auto const &p : fc->params ) {
					visit( p );
				}
				auto const object = own_object( *fc, self );
				call(
				  fc->target, object.empty( ) ? nullptr : &self, object, fc->params );
			}
		} else if( auto const *mc =
		             dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
		           mc ) {
			if( mc->object_call ) {
				visit( mc->object_call );
			} else {
				visit( mc->object );
				for( auto const &p : mc->params ) {
					visit( p );
					if( changes_array( mc->array_method ) ) {
						// Such as append
						given( changed_root( mc->object.get( ), self ),
						       copied_roots( p.get( ), self ) );
					}
				}
				call( mc->target,
				      changed_root( mc->object.get( ), self ),
				      handle_roots( mc->object.get( ), self ),
				      mc->params );
			}
		} else if( auto const *oc =
		             dynamic_cast<ASTNodeExpressionCall const *>( n );
		           oc ) {
			visit( oc->object_call );
			for( auto const &p : oc->params ) {
				visit( p );
			}
		}
		return more;
	}
	/// Whether a type is a Handle or has one in it, and whether it, or
	/// anything in it, has a copy constructor
	std::pair<bool, bool> checker::handle_facts( TypePtr t ) const {
		auto const [it, is_new] = handle_types.try_emplace( t );
		if( is_new ) {
			// The members of every type are known by now, so nothing is changed
			auto &checker =
			  const_cast<std::remove_cvref_t<decltype( *this )> &>( *this );
			it->second = { checker.any_held( t,
			                                 []( TypePtr held, class_info const * ) {
				                                 return is_handle( held );
			                                 } ),
			               checker.any_held( t, []( TypePtr, class_info const *ci ) {
				               return ci and ci->copy_constructor;
			               } ) };
		}
		return it->second;
	}
	/// Whether a call writes to the memory that a Handle of root refers to:
	/// storing and copying to it, and a C function with no result, such as
	/// free, that is given it.  One with a result may only read it
	bool
	checker::writes_memory( ASTNodeExpressionFunctionCall const &c,
	                        ASTNode const *root,
	                        ASTNodeStatementFunctionUser const &self ) const {
		if( not c.target ) {
			return false;
		}
		auto const is_store = c.target->intrinsic == "handle_store" or
		                      c.target->intrinsic == "move_to_handle" or
		                      ( c.target->intrinsic.starts_with( "atomic_" ) and
		                        c.target->intrinsic.ends_with( "_at" ) and
		                        c.target->intrinsic != "atomic_load_at" ) or
		                      c.target->intrinsic == "sys_mutable_view" or
		                      c.target->intrinsic == "make_mutable_view";
		auto const is_copy = c.target->intrinsic == "copy_to_handle";
		if( is_store or is_copy ) {
			auto const dest = is_store ? 0UL : 1UL;
			return dest < c.params.size( ) and
			       handle_of( c.params[dest].get( ), root, self );
		}
		if( c.target->foreign_name.empty( ) or c.target->checked_result_type ) {
			return false;
		}
		return std::any_of(
		  c.params.begin( ), c.params.end( ), [&]( auto const &p ) {
			  return p->checked_type and is_handle( p->checked_type ) and
			         handle_of( p.get( ), root, self );
		  } );
	}
	/// Whether n moves the variable of the slice being looked at, or has a
	/// lambda in it that changes the variable, wherever that was made
	bool checker::ends_slice( ASTNode const &n ) const {
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &n );
		if( id and id->declaration == slice_source and prog.moves.contains( id ) ) {
			return true;
		}
		auto const *e = dynamic_cast<ASTNodeExpression const *>( &n );
		if( not e or not e->checked_type ) {
			return false;
		}
		if( dynamic_cast<ASTNodeExpressionLambda const *>( e ) ) {
			if( auto const *lc = lambda_class_of( e->checked_type ); lc ) {
				for( auto const &c : lc->captures ) {
					if( c.source->declaration == slice_source and
					    prog.moves.contains( c.source.get( ) ) ) {
						return true;
					}
				}
			}
		}
		if( slice_lambdas.empty( ) ) {
			return false;
		}
		auto const found = prog.lambdas_in( e->checked_type );
		return std::any_of( found.begin( ), found.end( ), [&]( auto const *lc ) {
			return slice_lambdas.contains( lc );
		} );
	}
	/// Whether n can change root: by assigning to it or a member of it,
	/// passing it as a MUTABLE argument, or calling a member function on it
	/// that changes self
	bool checker::changes( ASTNode const *n, ASTNode const *root,
	                       ASTNodeStatementFunctionUser const &self ) const {
		if( not n ) {
			return false;
		}
		if( slice_source and ends_slice( *n ) ) {
			return true;
		}
		if( dynamic_cast<ASTNodeIdentifier const *>( n ) or
		    dynamic_cast<ASTNodeExpressionLambda const *>( n ) ) {
			// A lambda made in this function changes the variables its function
			// changes, wherever it is called
			auto const *e = static_cast<ASTNodeExpression const *>( n );
			if( auto const *lc = lambda_class_of( e->checked_type ); lc ) {
				auto const it = lambda_made_in.find( lc->decl );
				if( it != lambda_made_in.end( ) and it->second == &self ) {
					for( auto const &c : lc->captures ) {
						auto const is_of_root =
						  of_memory ? handle_of( c.source.get( ), root, self )
						            : changed_root( c.source.get( ), self ) == root;
						if( is_of_root and lambda_changes( *lc, c.decl.get( ) ) ) {
							return true;
						}
					}
				}
			} else if( e->checked_type ) {
				if( auto const dt_it = prog.classes.find( e->checked_type );
				    dt_it != prog.classes.end( ) and dt_it->second.is_dispatch_table ) {
					for( auto const *hlc : prog.lambdas_in( e->checked_type ) ) {
						auto const it = lambda_made_in.find( hlc->decl );
						if( it != lambda_made_in.end( ) and it->second == &self ) {
							for( auto const &c : hlc->captures ) {
								auto const is_of_root =
								  of_memory ? handle_of( c.source.get( ), root, self )
								            : changed_root( c.source.get( ), self ) == root;
								if( is_of_root and lambda_changes( *hlc, c.decl.get( ) ) ) {
									return true;
								}
							}
						}
					}
				}
			}
		}
		auto any = [&]( auto const &nodes ) {
			for( auto const &item : nodes ) {
				if( changes( item.get( ), root, self ) ) {
					return true;
				}
			}
			return false;
		};
		if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
			return any( b->body );
		}
		if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
			return changes( v->rhs.get( ), root, self );
		}
		if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
		    i ) {
			if( i->static_condition ) {
				return changes( *i->static_condition ? i->true_block.get( )
				                                     : i->false_block.get( ),
				                root,
				                self );
			}
			return changes( i->condition.get( ), root, self ) or
			       changes( i->true_block.get( ), root, self ) or
			       changes( i->false_block.get( ), root, self );
		}
		if( auto const *l =
		      dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n );
		    l ) {
			return changes( l->loop_body.get( ), root, self ) or
			       changes( l->step_body.get( ), root, self );
		}
		if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n );
		    sw ) {
			if( changes( sw->expression.get( ), root, self ) or
			    changes( sw->default_body.get( ), root, self ) ) {
				return true;
			}
			for( auto const &c : sw->cases ) {
				if( changes( c->body.get( ), root, self ) ) {
					return true;
				}
				for( auto const &v : c->values ) {
					if( changes( v->first.get( ), root, self ) or
					    changes( v->last.get( ), root, self ) ) {
						return true;
					}
				}
			}
			return false;
		}
		if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
			return changes( r->expression.get( ), root, self );
		}
		if( auto const *a =
		      dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
		    a ) {
			return ( not of_memory and
			         changed_root( a->left.get( ), self ) == root ) or
			       ( of_memory and changes( a->left.get( ), root, self ) ) or
			       changes( a->right.get( ), root, self );
		}
		if( auto const *op =
		      dynamic_cast<ASTNodeExpressionOperatorCall const *>( n );
		    op ) {
			auto args = std::vector<ASTNodeExpression const *>( );
			if( op->left ) {
				args.push_back( op->left.get( ) );
			}
			args.push_back( op->right.get( ) );
			return changes( op->left.get( ), root, self ) or
			       changes( op->right.get( ), root, self ) or
			       passes_mutable( op->target, args, root, self );
		}
		if( auto const *c =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
		    c and c->object_call ) {
			return changes( c->object_call.get( ), root, self );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
		    c and c->object_call ) {
			return changes( c->object_call.get( ), root, self );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n );
		    c and c->object_call ) {
			return changes( c->object_call.get( ), root, self );
		}
		if( auto const *c =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
		    c ) {
			// A member function called by name runs on self
			bool const on_me = c->target and c->target->owner and
			                   not c->constructs and changes_self( c->target ) and
			                   root == &self;
			return on_me or ( of_memory and writes_memory( *c, root, self ) ) or
			       any( c->params ) or
			       passes_mutable( c->target, c->params, root, self );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
		    c ) {
			if( not c->dispatch_targets.empty( ) ) {
				auto forwarded = std::vector<ASTNodeExpression const *>( );
				for( std::size_t i = 1; i < c->params.size( ); ++i ) {
					forwarded.push_back( c->params[i].get( ) );
				}
				for( auto const *t : c->dispatch_targets ) {
					if( passes_mutable( t, forwarded, root, self ) ) {
						return true;
					}
				}
				if( c->dispatch_default_target and
				    passes_mutable(
				      c->dispatch_default_target, forwarded, root, self ) ) {
					return true;
				}
			}
			// What is written through a mutable view is not traced back to what it
			// is of, so making one counts as changing that
			bool const changes_object =
			  changes_self( c->target ) or
			  ( not of_memory and
			    ( changes_array( c->array_method ) or c->is_mutable_view_create ) );
			auto const on_root = [&] {
				return of_memory ? handle_of( c->object.get( ), root, self )
				                 : changed_root( c->object.get( ), self ) == root;
			};
			return ( changes_object and on_root( ) ) or
			       changes( c->object.get( ), root, self ) or any( c->params ) or
			       passes_mutable( c->target, c->params, root, self );
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( n );
		    m ) {
			return changes( m->object.get( ), root, self );
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( n );
		    b ) {
			return changes( b->expression.get( ), root, self );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionConvert const *>( n );
		    c ) {
			return changes( c->expression.get( ), root, self );
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n );
		    ix ) {
			return changes( ix->target.get( ), root, self ) or any( ix->indices );
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c ) {
			return changes( c->callee.get( ), root, self ) or any( c->params ) or
			       passes_mutable( c->constructor, c->params, root, self );
		}
		if( dynamic_cast<ASTNodeExpressionConstantObject const *>( n ) or
		    dynamic_cast<ASTNodeExpressionValueEnum const *>( n ) ) {
			// Only literals, which change, move and throw nothing
			return false;
		}
		if( auto const *a =
		      dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n );
		    a ) {
			return any( a->elements );
		}
		if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n );
		    fe ) {
			return changes( fe->group.get( ), root, self ) or
			       changes( fe->loop_body.get( ), root, self );
		}
		if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
			return changes( t->body.get( ), root, self ) or
			       std::any_of( t->catches.begin( ),
			                    t->catches.end( ),
			                    [&]( auto const &c ) {
				                    return changes( c->body.get( ), root, self );
			                    } ) or
			       changes( t->finally_body.get( ), root, self );
		}
		if( auto const *t = dynamic_cast<ASTNodeStatementThrow const *>( n ); t ) {
			return changes( t->value.get( ), root, self );
		}
		if( auto const *rf = dynamic_cast<ASTNodeExpressionReflection const *>( n );
		    rf ) {
			return changes( rf->value.get( ), root, self );
		}
		return false;
	}
	/// Whether an array method changes the array
	bool checker::changes_array( ArrayMethod m ) {
		switch( m ) {
		case ArrayMethod::Append:
		case ArrayMethod::AppendAll:
		case ArrayMethod::Insert:
		case ArrayMethod::Remove:
		case ArrayMethod::Pop:
		case ArrayMethod::Resize:
		case ArrayMethod::Clear:
		case ArrayMethod::Reserve:
		case ArrayMethod::Fill:
		case ArrayMethod::Reverse:
			return true;
		case ArrayMethod::None:
		case ArrayMethod::Size:
		case ArrayMethod::IsEmpty:
		case ArrayMethod::Rank:
		case ArrayMethod::Slice:
			return false;
		}
		return false;
	}
	/// Works out which functions change memory that Handles of self or of
	/// their parameters refer to
	void checker::analyse_memory_changes( ) {
		of_memory = true;
		find_capture_sources( );
		for( auto const &[t, ci] : prog.classes ) {
			auto const made_in = lambda_made_in.find( ci.decl );
			if( made_in != lambda_made_in.end( ) and made_in->second ) {
				for( auto const &c : ci.captures ) {
					handles_from[c.decl.get( )].insert(
					  changed_root( c.source.get( ), *made_in->second ) );
				}
			}
		}
		// What a function gives out can depend on what those that it calls do
		bool changed = true;
		while( changed ) {
			changed = false;
			for( auto const *f : analysed_functions( ) ) {
				changed = find_handles( f->body.get( ), *f ) or changed;
			}
		}
		changed = true;
		while( changed ) {
			changed = false;
			capture_changes.clear( );
			for( auto const *cf : analysed_functions( ) ) {
				auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
				if( f.owner and not f.changes_memory and
				    changes( f.body.get( ), &f, f ) ) {
					f.changes_memory = true;
					changed = true;
				}
				for( auto &param : f.params ) {
					if( not param->changes_memory and
					    changes( f.body.get( ), param.get( ), f ) ) {
						param->changes_memory = true;
						changed = true;
					}
				}
			}
		}
		for( auto const &[t, ci] : prog.classes ) {
			for( auto const &c : ci.captures ) {
				(void)lambda_changes( ci, c.decl.get( ) );
			}
		}
		memory_changes = std::move( capture_changes );
		capture_changes.clear( );
		of_memory = false;
	}
	/// Works out which member functions change self, and which class
	/// parameters a function changes and so needs its own copy of
	void checker::analyse_changes( ) {
		bool changed = true;
		while( changed ) {
			// A member function that calls one that changes self changes it too,
			// so repeat until nothing more is found
			changed = false;
			capture_changes.clear( );
			for( auto const *cf : analysed_functions( ) ) {
				auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
				if( f.owner and not f.mutates_me and changes( f.body.get( ), &f, f ) ) {
					f.mutates_me = true;
					changed = true;
				}
			}
		}
		for( auto const *cf : analysed_functions( ) ) {
			auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
			for( auto &param : f.params ) {
				// A changed private copy has no corresponding value at the call site.
				for( auto &c : f.contracts ) {
					if( c.post and not param->is_mutable and
					    std::ranges::find( c.parameters, param.get( ) ) !=
					      c.parameters.end( ) and
					    changes( f.body.get( ), param.get( ), f ) ) {
						c.caller_visible = false;
					}
				}
				param->needs_copy = is_object( param->checked_type ) and
				                    not param->is_mutable and
				                    changes( f.body.get( ), param.get( ), f );
			}
		}
	}
	bool checker::is_allowed_contract_foreign(
	  ASTNodeStatementFunctionUser const &fn ) {
		return ast::is_system( fn.file ) and
		       is_one_of( fn.foreign_name, { "malloc", "realloc", "free" } );
	}
	bool checker::is_disallowed_contract_intrinsic(
	  ASTNodeStatementFunctionUser const &fn ) {
		return not fn.asm_template.empty( ) or
		       ( fn.intrinsic.starts_with( "atomic_" ) and
		         not fn.intrinsic.starts_with( "atomic_load" ) ) or
		       is_one_of( fn.intrinsic,
		                  { "write_line",
		                    "write_units",
		                    "syscall",
		                    "call_task_entry",
		                    "task_move_in",
		                    "task_take",
		                    "channel_offer",
		                    "channel_offered",
		                    "channel_slot",
		                    "channel_received" } );
	}
	void checker::verify_contract_callee(
	  ASTNodeStatementFunctionUser const *callee,
	  std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
	  std::set<ASTNodeStatementFunctionUser const *> &pure_visiting ) {
		if( not callee or pure_ok.contains( callee ) or
		    pure_visiting.contains( callee ) ) {
			return;
		}
		if( auto const it = states.find( callee );
		    it == states.end( ) or it->second != CheckState::Done ) {
			return;
		}
		fail_if( not callee->foreign_name.empty( ) and
		           not is_allowed_contract_foreign( *callee ),
		         std::format( "Pre and Post cannot call foreign LIB function '{}'",
		                      callee->name ) );
		fail_if( is_disallowed_contract_intrinsic( *callee ),
		         std::format(
		           "Pre and Post cannot call '{}' because it performs I/O, system, "
		           "assembly or task operations",
		           callee->name ) );
		pure_visiting.insert( callee );
		auto on_inner = [&]( ASTNodeStatementFunctionUser const *inner ) {
			verify_contract_callee( inner, pure_ok, pure_visiting );
		};
		for_each_called_function( callee->body.get( ), on_inner );
		for( auto const &cc : callee->contracts ) {
			for_each_called_function( cc.condition.get( ), on_inner );
			for( auto const &arg : cc.message_args ) {
				for_each_called_function( arg.get( ), on_inner );
			}
		}
		pure_visiting.erase( callee );
		pure_ok.insert( callee );
	}
	void checker::validate_contract_expr(
	  ASTNodeExpression const *e,
	  std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
	  std::set<ASTNodeStatementFunctionUser const *> &pure_visiting ) {
		if( not e ) {
			return;
		}
		auto check_call = [&]( ASTNodeStatementFunctionUser const *callee,
		                       bool is_method_on_existing,
		                       std::size_t given_args ) {
			if( not callee ) {
				return;
			}
			fail_if(
			  prog.throws.contains( callee ),
			  std::format( "Pre and Post cannot call '{}' because it can throw",
			               callee->name ) );
			fail_if( is_method_on_existing and callee->mutates_me,
			         std::format(
			           "Pre and Post cannot call '{}' because it mutates its object",
			           callee->name ) );
			for( auto const &p : callee->params ) {
				fail_if( p->is_mutable,
				         std::format( "Pre and Post cannot call '{}' because it takes "
				                      "a MUTABLE parameter",
				                      callee->name ) );
			}
			verify_contract_callee( callee, pure_ok, pure_visiting );
			for( std::size_t i = given_args; i < callee->params.size( ); ++i ) {
				if( callee->params[i]->default_value ) {
					validate_contract_expr(
					  callee->params[i]->default_value.get( ), pure_ok, pure_visiting );
				}
			}
		};
		if( dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>(
		      e ) ) {
			fail( "Pre and Post cannot mutate variables or parameters" );
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e );
		    b ) {
			validate_contract_expr( b->expression.get( ), pure_ok, pure_visiting );
			return;
		}
		if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( e );
		    r ) {
			validate_contract_expr( r->value.get( ), pure_ok, pure_visiting );
			return;
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( e );
		    m ) {
			validate_contract_expr( m->object.get( ), pure_ok, pure_visiting );
			return;
		}
		if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( e );
		    t ) {
			validate_contract_expr( t->expression.get( ), pure_ok, pure_visiting );
			return;
		}
		if( auto const *a =
		      dynamic_cast<ASTNodeExpressionArrayLiteral const *>( e );
		    a ) {
			for( auto const &elem : a->elements ) {
				validate_contract_expr( elem.get( ), pure_ok, pure_visiting );
			}
			return;
		}
		if( auto const *op =
		      dynamic_cast<ASTNodeExpressionOperatorCall const *>( e );
		    op ) {
			validate_contract_expr( op->left.get( ), pure_ok, pure_visiting );
			validate_contract_expr( op->right.get( ), pure_ok, pure_visiting );
			if( op->target ) {
				check_call(
				  op->target, op->target->owner != nullptr, op->left ? 2U : 1U );
			}
			return;
		}
		if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( e );
		    cv ) {
			validate_contract_expr( cv->expression.get( ), pure_ok, pure_visiting );
			if( cv->target ) {
				check_call( cv->target, true, 0U );
			}
			if( cv->constructor ) {
				check_call( cv->constructor, false, 1U );
			}
			if( cv->function ) {
				check_call( cv->function, false, 1U );
			}
			return;
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e );
		    ix ) {
			validate_contract_expr( ix->target.get( ), pure_ok, pure_visiting );
			for( auto const &index : ix->indices ) {
				validate_contract_expr( index.get( ), pure_ok, pure_visiting );
			}
			fail_if( ix->setter != nullptr and ix->assigned,
			         "Pre and Post cannot mutate variables or parameters" );
			if( ix->getter ) {
				check_call( ix->getter, true, ix->indices.size( ) );
			}
			return;
		}
		if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( e );
		    m ) {
			if( m->object_call ) {
				validate_contract_expr( m->object_call.get( ), pure_ok, pure_visiting );
				return;
			}
			fail_if( m->array_method != ArrayMethod::None and
			           changes_array( m->array_method ),
			         "Pre and Post cannot mutate variables or parameters" );
			validate_contract_expr( m->object.get( ), pure_ok, pure_visiting );
			for( auto const &arg : m->params ) {
				validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
			}
			if( m->target ) {
				check_call( m->target, true, m->params.size( ) );
			}
			return;
		}
		if( auto const *fc =
		      dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
		    fc ) {
			if( fc->object_call ) {
				validate_contract_expr(
				  fc->object_call.get( ), pure_ok, pure_visiting );
				return;
			}
			for( auto const &arg : fc->params ) {
				validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
			}
			if( fc->target ) {
				check_call( fc->target,
				            fc->target->owner != nullptr and not fc->constructs,
				            fc->params.size( ) );
			} else if( fc->params.empty( ) ) {
				if( auto const *ci = class_of( fc->checked_type );
				    ci and ci->default_constructor ) {
					check_call( ci->default_constructor, false, 0U );
				}
			}
			return;
		}
		if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( e ); c ) {
			if( c->object_call ) {
				validate_contract_expr( c->object_call.get( ), pure_ok, pure_visiting );
				return;
			}
			validate_contract_expr( c->callee.get( ), pure_ok, pure_visiting );
			for( auto const &arg : c->params ) {
				validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
			}
			if( c->constructor ) {
				check_call( c->constructor, false, c->params.size( ) );
			}
			return;
		}
		if( auto const *l = dynamic_cast<ASTNodeExpressionLambda const *>( e );
		    l ) {
			if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
				for( auto const &cap : lc->captures ) {
					fail_if( cap.changed,
					         "Pre and Post cannot mutate variables or parameters" );
				}
				for( auto const *fn : class_functions( *lc ) ) {
					verify_contract_callee( fn, pure_ok, pure_visiting );
				}
			}
			return;
		}
	}
	void
	checker::check_contract_cycles( ASTNodeStatementFunctionUser const *root ) {
		std::set<ASTNodeStatementFunctionUser const *> visited{ };
		std::vector<ASTNodeStatementFunctionUser const *> worklist{ };
		auto enqueue = [&]( ASTNodeStatementFunctionUser const *callee ) {
			if( not callee ) {
				return;
			}
			fail_if(
			  callee == root,
			  std::format( "Pre and Post of '{}' cannot recursively invoke '{}'",
			               root->name,
			               root->name ) );
			if( visited.insert( callee ).second ) {
				if( auto const it = states.find( callee );
				    it != states.end( ) and it->second == CheckState::Done ) {
					worklist.push_back( callee );
				}
			}
		};
		for( auto const &c : root->contracts ) {
			auto const here =
			  impl::location_scope( c.condition->line, c.condition->file );
			for_each_called_function( c.condition.get( ), enqueue );
			for( auto const &arg : c.message_args ) {
				for_each_called_function( arg.get( ), enqueue );
			}
			while( not worklist.empty( ) ) {
				auto const *cur = worklist.back( );
				worklist.pop_back( );
				for_each_called_function( cur->body.get( ), enqueue );
				for( auto const &cc : cur->contracts ) {
					for_each_called_function( cc.condition.get( ), enqueue );
					for( auto const &arg : cc.message_args ) {
						for_each_called_function( arg.get( ), enqueue );
					}
				}
			}
		}
	}
	void checker::check_invariant_members( class_info const &ci ) {
		auto const *inv = ci.decl->invariant_fn.get( );
		std::set<ASTNodeStatementFunctionUser const *> visited{ inv };
		auto worklist = std::vector<ASTNodeStatementFunctionUser const *>{ inv };
		auto enqueue = [&]( ASTNodeStatementFunctionUser const *callee ) {
			if( callee and visited.insert( callee ).second ) {
				worklist.push_back( callee );
			}
		};
		while( not worklist.empty( ) ) {
			auto const *cur = worklist.back( );
			worklist.pop_back( );
			if( auto const used = members_used.find( cur );
			    used != members_used.end( ) ) {
				for( auto const &v : ci.decl->variables ) {
					auto const here = impl::location_scope( inv->line, inv->file );
					fail_if( v->access != Access::Private and
					           used->second.contains( v.get( ) ),
					         std::format(
					           "CLASS {}: Invariant requires member VAR {} to be PRIVATE",
					           ci.decl->name,
					           v->identifier->identifier_name ) );
				}
			}
			for_each_called_function( cur->body.get( ), enqueue );
			for( auto const &cc : cur->contracts ) {
				for_each_called_function( cc.condition.get( ), enqueue );
				for( auto const &arg : cc.message_args ) {
					for_each_called_function( arg.get( ), enqueue );
				}
			}
		}
	}
	void checker::validate_contracts( ) {
		std::set<ASTNodeStatementFunctionUser const *> pure_ok{ };
		std::set<ASTNodeStatementFunctionUser const *> pure_visiting{ };
		for( auto const *f : analysed_functions( ) ) {
			if( f->contracts.empty( ) ) {
				continue;
			}
			for( auto const &c : f->contracts ) {
				auto const here =
				  impl::location_scope( c.condition->line, c.condition->file );
				validate_contract_expr( c.condition.get( ), pure_ok, pure_visiting );
				for( auto const &arg : c.message_args ) {
					validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
				}
				auto check_old_copyable =
				  [&]( ASTNodeExpressionFunctionCall const *old_call ) {
					  if( is_object( old_call->checked_type ) ) {
						  fail_if( not type_copyable( old_call->checked_type ),
						           std::format(
						             "old( ) cannot capture {} because it cannot be copied",
						             type_name( old_call->checked_type ) ) );
					  }
				  };
				for( auto const *old_call : c.old_exprs ) {
					check_old_copyable( old_call );
				}
				for( auto const *old_call : c.message_old_exprs ) {
					check_old_copyable( old_call );
				}
			}
			check_contract_cycles( f );
		}
		for( auto const &[t, ci] : prog.classes ) {
			if( not ci.decl->invariant_fn or
			    not invariant_checked.contains( ci.decl ) ) {
				continue;
			}
			for( auto const &c : ci.decl->invariant_fn->contracts ) {
				auto const here =
				  impl::location_scope( c.condition->line, c.condition->file );
				validate_contract_expr( c.condition.get( ), pure_ok, pure_visiting );
				for( auto const &arg : c.message_args ) {
					validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
				}
			}
			check_contract_cycles( ci.decl->invariant_fn.get( ) );
			check_invariant_members( ci );
		}
	}
} // namespace daw::basically::check::detail
