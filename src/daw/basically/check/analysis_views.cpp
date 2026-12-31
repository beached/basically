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
	// Elements of classes that are changed
	// ************************************************************
	void checker::check_not_readonly( ASTNodeExpression const &e ) {
		auto const *cur = strip_brackets( &e );
		if( not cur ) {
			return;
		}
		auto const is_own_ctor = [&]( ASTNodeStatementVar const *v ) {
			if( not ctx or not ctx->function or not ctx->function->is_constructor ) {
				return false;
			}
			auto const it = prog.member_of.find( v );
			return it != prog.member_of.end( ) and
			       it->second->decl == ctx->function->owner;
		};
		auto const is_direct_self = [&]( ASTNodeExpression const *obj ) {
			auto const *id =
			  dynamic_cast<ASTNodeIdentifier const *>( strip_brackets( obj ) );
			return id and ctx and ctx->function and id->declaration == ctx->function;
		};
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( cur );
		    m ) {
			if( m->declaration and m->declaration->is_cache ) {
				// Changing a CACHE VAR does not mutate its object
				return;
			}
			if( m->declaration and m->declaration->is_readonly ) {
				if( not( is_own_ctor( m->declaration ) and
				         is_direct_self( m->object.get( ) ) ) ) {
					auto const *owner = prog.member_of.at( m->declaration );
					fail( std::format(
					  "READONLY member {}.{} cannot be mutated outside its constructor",
					  owner->decl->name,
					  m->member ) );
				}
			}
			check_not_readonly( *m->object );
			return;
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( cur );
		    ix and not ix->created_element ) {
			check_not_readonly( *ix->target );
			return;
		}
		if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( cur ); id ) {
			if( auto const binding = ast::as_payload_binding( id->declaration );
			    binding.source ) {
				fail_if( not binding.is_mutable,
				         std::format( "The payload binding {0} is read-only; bind it "
				                      "with ( {0} mutable ) to change it",
				                      *binding.name ) );
				check_not_readonly( *binding.source );
				return;
			}
			if( auto const *v =
			      dynamic_cast<ASTNodeStatementVar const *>( id->declaration );
			    v and v->is_readonly ) {
				if( prog.member_of.contains( v ) ) {
					if( not is_own_ctor( v ) ) {
						auto const *owner = prog.member_of.at( v );
						fail( std::format(
						  "READONLY member {}.{} cannot be mutated outside its constructor",
						  owner->decl->name,
						  v->identifier->identifier_name ) );
					}
				} else {
					fail( std::format( "READONLY VAR {} cannot be mutated",
					                   v->identifier->identifier_name ) );
				}
				return;
			}
			if( auto const *p = dynamic_cast<ASTNodeStatementFunctionParam const *>(
			      id->declaration );
			    p ) {
				fail_if(
				  prog.main and not prog.main->params.empty( ) and
				    p == prog.main->params[0].get( ),
				  std::format( "Main's parameter {} is READONLY and cannot be mutated",
				               p->name ) );
				fail_if(
				  p->is_readonly,
				  std::format( "READONLY parameter {} cannot be mutated", p->name ) );
			}
			if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>(
			      id->declaration );
			    fe ) {
				if( fe->is_readonly ) {
					fail( std::format( "READONLY FOREACH element {} cannot be mutated",
					                   fe->element ) );
				}
				if( fe->group_is_variable ) {
					check_not_readonly( *fe->group );
				}
				return;
			}
			find_capture_sources( );
			if( auto const it = capture_sources.find( id->declaration );
			    it != capture_sources.end( ) ) {
				check_not_readonly( *it->second );
			}
		}
	}
	/// Marks the elements of classes that changing e changes: each is read
	/// with OPERATOR [], changed, and written back with OPERATOR []=
	void checker::mark_changed_place( ASTNodeExpression const &e,
	                                  bool check_readonly ) {
		if( check_readonly ) {
			auto const here = impl::location_scope( e.line, e.file );
			check_not_readonly( e );
		}
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			mark_changed_place( *b->expression, false );
			return;
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e );
		    m ) {
			mark_changed_place( *m->object, false );
			return;
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element ) {
			if( ix->getter and not ix->assigned ) {
				auto const &ci = class_of( ix->target->checked_type->class_decl );
				fail_if(
				  not ix->setter,
				  std::format( "An element of CLASS {} is changed, but it has no "
				               "OPERATOR []= taking the same indices and a {}",
				               ci.decl->name,
				               type_name( ix->checked_type ) ) );
				check_access( ix->setter->access,
				              ci,
				              std::format( "OPERATOR []= of {}", ci.decl->name ) );
				prog.changed_elements.insert( ix );
			} else if( not ix->getter and not ix->assigned ) {
				prog.changed_elements.insert( ix );
			}
			mark_changed_place( *ix->target, false );
			return;
		}
		if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
			if( auto const binding = ast::as_payload_binding( id->declaration );
			    binding.source ) {
				mark_changed_place( *binding.source, false );
				return;
			}
			auto const *fe =
			  dynamic_cast<ASTNodeStatementLoopForEach const *>( id->declaration );
			if( not fe ) {
				return;
			}
			if( fe->getter ) {
				auto const &ci = class_of( fe->group->checked_type->class_decl );
				fail_if( fe->has_function,
				         std::format( "The FOREACH element {} is read-only, as it is a "
				                      "copy of what CLASS {} has",
				                      fe->element,
				                      ci.decl->name ) );
				fail_if( not fe->setter,
				         std::format(
				           "The FOREACH element {} is read-only, as CLASS {} has no "
				           "OPERATOR []=( index AS Int64, value AS {} )",
				           fe->element,
				           ci.decl->name,
				           type_name( fe->element_type ) ) );
				check_access( fe->setter->access,
				              ci,
				              std::format( "OPERATOR []= of {}", ci.decl->name ) );
			}
			auto const here = impl::location_scope( id->line, id->file );
			fail_if( view_call( fe->group.get( ) ),
			         std::format( "The FOREACH element {} is part of what "
			                      "std.sys.view refers to, which can only be read",
			                      fe->element ) );
			prog.changed_elements.insert( id );
			if( fe->group_is_variable ) {
				mark_changed_place( *fe->group, false );
			}
		}
	}
	void checker::find_capture_sources( ) {
		if( capture_sources.empty( ) ) {
			for( auto const &[t, ci] : prog.classes ) {
				for( auto const &c : ci.captures ) {
					capture_sources[c.decl.get( )] = c.source.get( );
				}
			}
		}
	}
	/// The variable an expression refers to.  One that a lambda captures is
	/// the function's own variable, however many lambdas it goes through
	ASTNode const *checker::original_root( ASTNodeExpression const &e ) {
		find_capture_sources( );
		auto const *root = lvalue_root( e );
		for( auto it = capture_sources.find( root ); it != capture_sources.end( );
		     it = capture_sources.find( root ) ) {
			root = lvalue_root( *it->second );
		}
		return root;
	}
	/// Whether two variables can be the same object, or one a part of the
	/// other: self's declaration is the member function it is in
	bool checker::same_object( ASTNode const *a, ASTNode const *b ) const {
		if( not a or not b ) {
			return false;
		}
		auto is_self = []( ASTNode const *n ) {
			return dynamic_cast<ASTNodeStatementFunctionUser const *>( n ) != nullptr;
		};
		return a == b or
		       ( is_self( a ) and
		         ( is_self( b ) or prog.member_of.contains( b ) ) ) or
		       ( is_self( b ) and prog.member_of.contains( a ) );
	}
	/// Member-access chain from the root variable, stopping before any
	/// dynamic index.  Two paths with the same root are disjoint when they
	/// diverge at two different member variables before any index
	std::vector<ASTNodeStatementVar const *>
	checker::member_path( ASTNodeExpression const *e ) {
		auto path = std::vector<ASTNodeStatementVar const *>( );
		auto const *cur = strip_brackets( e );
		while( cur ) {
			if( auto const *m =
			      dynamic_cast<ASTNodeExpressionMemberAccess const *>( cur );
			    m ) {
				path.push_back( m->declaration );
				cur = strip_brackets( m->object.get( ) );
			} else if( auto const *ix =
			             dynamic_cast<ASTNodeExpressionIndex const *>( cur );
			           ix ) {
				// Dynamic index: anything inside it cannot prove disjointness
				path.clear( );
				cur = strip_brackets( ix->target.get( ) );
			} else {
				break;
			}
		}
		std::reverse( path.begin( ), path.end( ) );
		return path;
	}
	bool checker::expressions_may_alias( ASTNode const *root_a,
	                                     ASTNodeExpression const *expr_a,
	                                     ASTNode const *root_b,
	                                     ASTNodeExpression const *expr_b ) const {
		if( not same_object( root_a, root_b ) ) {
			return false;
		}
		if( root_a != root_b or not expr_a or not expr_b ) {
			return true;
		}
		auto const pa = member_path( expr_a );
		auto const pb = member_path( expr_b );
		auto const len = std::min( pa.size( ), pb.size( ) );
		for( std::size_t i = 0; i < len; ++i ) {
			if( pa[i] and pb[i] and pa[i] != pb[i] ) {
				return false;
			}
		}
		return true;
	}
	/// Whether n can change, or move, the variable that source is part of
	bool checker::changes_source( ASTNode const *n, ASTNode const *root,
	                              ASTNodeExpression const *source,
	                              ASTNodeStatementFunctionUser const &self ) {
		slice_source = root;
		slice_lambdas.clear( );
		auto const *original = source ? original_root( *source ) : root;
		for( auto const &[t, ci] : prog.classes ) {
			if( ci.is_lambda and
			    std::any_of(
			      ci.captures.begin( ), ci.captures.end( ), [&]( auto const &c ) {
				      return c.changed and
				             same_object( original_root( *c.source ), original );
			      } ) ) {
				slice_lambdas.insert( &ci );
			}
		}
		bool const result = changes( n, root, self );
		slice_source = nullptr;
		return result;
	}
	/// e, when it is a call of an array's slice( ), or null
	ASTNodeExpressionMethodCall const *
	checker::slice_call( ASTNodeExpression const *e ) {
		auto const *m =
		  dynamic_cast<ASTNodeExpressionMethodCall const *>( strip_brackets( e ) );
		return m and m->array_method == ArrayMethod::Slice ? m : nullptr;
	}
	/// Whether an expression is a variable, or a part of one, that is in
	/// memory for as long as the variable is, not a copy made to read it
	bool checker::is_lasting( ASTNodeExpression const *e ) {
		e = strip_brackets( e );
		if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
			if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>(
			      id->declaration );
			    fe ) {
				return not fe->getter;
			}
			return not dynamic_cast<ASTNodeStatementConst const *>(
			         id->declaration ) or
			       is_fixed_array( id->checked_type );
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( e );
		    m ) {
			return is_lasting( m->object.get( ) );
		}
		auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e );
		return ix and not ix->created_element and not ix->getter and
		       is_lasting( ix->target.get( ) );
	}
	/// When e is a slice whose result is only read, by the call or loop that
	/// is during: has it refer to the array it is of, unless during could
	/// change that.  Every other slice is a copy
	void checker::mark_slice( ASTNodeExpression const *e, ASTNode const &during,
	                          ASTNodeStatementLoopForEach const *loop ) {
		if( not marking_slices or not ctx ) {
			return;
		}
		auto slices = std::vector<ASTNodeExpressionMethodCall const *>( );
		auto const *source = e;
		for( auto const *m = slice_call( e ); m; m = slice_call( source ) ) {
			slices.push_back( m );
			source = strip_brackets( m->object.get( ) );
		}
		if( slices.empty( ) or
		    not prog.lambdas_in( source->checked_type ).empty( ) ) {
			return;
		}
		auto const &self = *ctx->function;
		if( lvalue_root( *source ) ) {
			auto const *root = changed_root( source, self );
			// Nothing says when a CACHE VAR changes
			if( not root or changes_source( &during, root, source, self ) ) {
				return;
			}
		} else if( not dynamic_cast<ASTNodeExpressionFunctionCall const *>(
		             source ) and
		           not dynamic_cast<ASTNodeExpressionMethodCall const *>(
		             source ) and
		           not dynamic_cast<ASTNodeExpressionArrayLiteral const *>(
		             source ) ) {
			return;
		} else if( view_call( source ) ) {
			return;
		}
		if( loop and
		    ( not is_lasting( source ) or
		      changes_source( loop->loop_body.get( ), loop, nullptr, self ) ) ) {
			// It ends before the loop, or the loop changes its own elements
			return;
		}
		prog.slice_views.insert( slices.begin( ), slices.end( ) );
	}
	/// Finds the places changed in n: assignments, MUTABLE arguments, and
	/// objects of member functions that change them
	void checker::mark_changed_elements( ASTNode const *n ) {
		if( not n ) {
			return;
		}
		auto all = [&]( auto const &nodes ) {
			for( auto const &item : nodes ) {
				mark_changed_elements( item.get( ) );
			}
		};
		// Where the uses nested in n start
		auto const first_use = mutable_uses.size( );
		if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
			all( b->body );
		} else if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n );
		           v ) {
			mark_changed_elements( v->rhs.get( ) );
		} else if( auto const *i =
		             dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
		           i ) {
			mark_changed_elements( i->condition.get( ) );
			if( i->static_condition ) {
				mark_changed_elements( *i->static_condition ? i->true_block.get( )
				                                            : i->false_block.get( ) );
			} else {
				mark_changed_elements( i->true_block.get( ) );
				mark_changed_elements( i->false_block.get( ) );
			}
		} else if( auto const *l =
		             dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n );
		           l ) {
			mark_changed_elements( l->loop_body.get( ) );
			mark_changed_elements( l->step_body.get( ) );
		} else if( auto const *sw =
		             dynamic_cast<ASTNodeStatementSwitch const *>( n );
		           sw ) {
			mark_changed_elements( sw->expression.get( ) );
			for( auto const &c : sw->cases ) {
				for( auto const &v2 : c->values ) {
					mark_changed_elements( v2->first.get( ) );
					mark_changed_elements( v2->last.get( ) );
				}
				mark_changed_elements( c->body.get( ) );
			}
			mark_changed_elements( sw->default_body.get( ) );
		} else if( auto const *r =
		             dynamic_cast<ASTNodeStatementReturn const *>( n );
		           r ) {
			mark_changed_elements( r->expression.get( ) );
		} else if( auto const *fe =
		             dynamic_cast<ASTNodeStatementLoopForEach const *>( n );
		           fe ) {
			mark_changed_elements( fe->group.get( ) );
			mark_changed_elements( fe->loop_body.get( ) );
			mark_slice( fe->group.get( ), *fe, fe );
		} else if( auto const *a = dynamic_cast<
		             ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
		           a ) {
			mark_changed_place( *a->left, not a->is_loop_step );
			mark_changed_elements( a->left.get( ) );
			mark_changed_elements( a->right.get( ) );
			check_held_element( *a, *a->left, first_use );
		} else if( auto const *op =
		             dynamic_cast<ASTNodeExpressionOperatorCall const *>( n );
		           op ) {
			auto args = std::vector<ASTNodeExpression const *>( );
			if( op->left ) {
				args.push_back( op->left.get( ) );
			}
			args.push_back( op->right.get( ) );
			mark_changed_elements( op->left.get( ) );
			mark_changed_elements( op->right.get( ) );
			mark_mutable_arguments( op->target, args );
			mark_slice_arguments( *op, op->target, args );
			check_mutable_aliasing( *op, op->target, nullptr, args );
			note_mutable_uses( *op, op->target, nullptr, false, args, first_use );
			check_lambda_changes( *op, op->target, nullptr, args );
		} else if( auto const *fc =
		             dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
		           fc and fc->object_call ) {
			mark_changed_elements( fc->object_call.get( ) );
		} else if( auto const *am =
		             dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
		           am and am->object_call ) {
			mark_changed_elements( am->object_call.get( ) );
		} else if( auto const *oc =
		             dynamic_cast<ASTNodeExpressionCall const *>( n );
		           oc and oc->object_call ) {
			mark_changed_elements( oc->object_call.get( ) );
		} else if( auto const *c =
		             dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
		           c ) {
			all( c->params );
			mark_mutable_arguments( c->target, c->params );
			mark_slice_arguments( *c, c->target, c->params );
			check_mutable_aliasing( *c, c->target, nullptr, c->params );
			note_mutable_uses( *c, c->target, nullptr, false, c->params, first_use );
			check_lambda_changes( *c, c->target, nullptr, c->params );
		} else if( auto const *mc =
		             dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
		           mc ) {
			mark_changed_elements( mc->object.get( ) );
			all( mc->params );
			if( auto const *viewed = view_call( mc->object.get( ) );
			    viewed and changes_array( mc->array_method ) ) {
				auto const here = impl::location_scope( mc->line, mc->file );
				fail( std::format(
				  "{} would change what std.sys.view refers to, which can only be read",
				  mc->method ) );
			}
			if( ( mc->target and mc->target->mutates_me ) or
			    changes_array( mc->array_method ) or mc->is_mutable_view_create ) {
				mark_changed_place( *mc->object );
			}
			mark_mutable_arguments( mc->target, mc->params );
			mark_slice_arguments( *mc, mc->target, mc->params );
			check_mutable_aliasing( *mc, mc->target, mc->object.get( ), mc->params );
			note_mutable_uses( *mc,
			                   mc->target,
			                   mc->object.get( ),
			                   changes_array( mc->array_method ) or
			                     mc->is_mutable_view_create,
			                   mc->params,
			                   first_use );
			if( mc->array_method == ArrayMethod::AppendAll ) {
				mark_slice( mc->params[0].get( ), *mc );
			}
			if( mc->array_method != ArrayMethod::None and
			    not changes_array( mc->array_method ) ) {
				mark_slice( mc->object.get( ), *mc );
			}
			check_lambda_changes( *mc, mc->target, mc->object.get( ), mc->params );
		} else if( auto const *m =
		             dynamic_cast<ASTNodeExpressionMemberAccess const *>( n );
		           m ) {
			mark_changed_elements( m->object.get( ) );
		} else if( auto const *br =
		             dynamic_cast<ASTNodeExpressionBracketed const *>( n );
		           br ) {
			mark_changed_elements( br->expression.get( ) );
		} else if( auto const *cv =
		             dynamic_cast<ASTNodeExpressionConvert const *>( n );
		           cv ) {
			mark_changed_elements( cv->expression.get( ) );
		} else if( auto const *ix =
		             dynamic_cast<ASTNodeExpressionIndex const *>( n );
		           ix ) {
			mark_changed_elements( ix->target.get( ) );
			all( ix->indices );
			if( not ix->created_element and
			    not passed_by_pointer( ix->checked_type ) ) {
				mark_slice( ix->target.get( ), *ix );
			}
		} else if( auto const *ac =
		             dynamic_cast<ASTNodeExpressionCall const *>( n );
		           ac ) {
			all( ac->params );
			mark_mutable_arguments( ac->constructor, ac->params );
			mark_slice_arguments( *ac, ac->constructor, ac->params );
			check_mutable_aliasing( *ac, ac->constructor, nullptr, ac->params );
			note_mutable_uses(
			  *ac, ac->constructor, nullptr, false, ac->params, first_use );
			check_lambda_changes( *ac, ac->constructor, nullptr, ac->params );
		} else if( auto const *al =
		             dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n );
		           al ) {
			all( al->elements );
		} else if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n );
		           t ) {
			mark_changed_elements( t->body.get( ) );
			for( auto const &c2 : t->catches ) {
				mark_changed_elements( c2->body.get( ) );
			}
			mark_changed_elements( t->finally_body.get( ) );
		} else if( auto const *th =
		             dynamic_cast<ASTNodeStatementThrow const *>( n );
		           th ) {
			mark_changed_elements( th->value.get( ) );
		} else if( auto const *rf =
		             dynamic_cast<ASTNodeExpressionReflection const *>( n );
		           rf ) {
			mark_changed_elements( rf->value.get( ) );
		}
		// A constant object holds only literals
	}
	void checker::mark_all_changed_elements( ) {
		for( auto const *cf : prog.functions ) {
			auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
			auto context = function_context{ &f, false };
			ctx = &context;
			mark_changed_elements( f.body.get( ) );
			ctx = nullptr;
		}
		for( auto const &[t, ci] : prog.classes ) {
			for( auto const *m : ci.members ) {
				mark_changed_elements( m->rhs.get( ) );
			}
		}
	}
	bool checker::is_view_type( TypePtr t ) {
		if( not t ) {
			return false;
		}
		auto const *ci = class_of( t );
		return ci and ci->is_view;
	}
	bool checker::is_mutable_view_type( TypePtr t, std::set<TypePtr> &seen ) {
		if( not t or not seen.insert( t ).second ) {
			return false;
		}
		if( auto const *ci = class_of( t ); ci ) {
			if( ci->is_mutable_view ) {
				return true;
			}
			if( ci->is_lambda ) {
				for( auto const &c : ci->captures ) {
					if( is_mutable_view_type( c.decl->checked_type, seen ) ) {
						return true;
					}
				}
			}
			for( auto const *m : ci->members ) {
				if( m->checked_type and
				    is_mutable_view_type( m->checked_type, seen ) ) {
					return true;
				}
			}
		}
		return false;
	}
	bool checker::is_mutable_view_type( TypePtr t ) {
		auto seen = std::set<TypePtr>( );
		return is_mutable_view_type( t, seen );
	}
	bool checker::is_non_escaping( TypePtr t, std::set<TypePtr> &seen ) {
		if( not t or not seen.insert( t ).second ) {
			return false;
		}
		if( is_array( t ) or is_fixed_array( t ) ) {
			return is_non_escaping( prog.types.element_of( t ), seen );
		}
		if( auto const *ci = class_of( t ); ci ) {
			if( ci->is_view or ci->is_dispatch_table ) {
				return true;
			}
			if( ci->is_lambda ) {
				for( auto const &c : ci->captures ) {
					if( is_non_escaping( c.decl->checked_type, seen ) ) {
						return true;
					}
				}
			}
			for( auto const *m : ci->members ) {
				if( m->checked_type and is_non_escaping( m->checked_type, seen ) ) {
					return true;
				}
			}
		}
		return false;
	}
	bool checker::is_non_escaping( TypePtr t ) {
		auto seen = std::set<TypePtr>( );
		return is_non_escaping( t, seen );
	}
	/// Enforces non-escaping rules, scope containment, and lexical mutation
	/// locking for View( of T ), MutableView( of T ), and any class or lambda
	/// that holds one
	void checker::check_all_views( ) {
		// 1. Heap-allocated Box cannot hold non-escaping values; user classes that
		// hold a View become virally non-escaping themselves
		for( auto const &[t, ci] : prog.classes ) {
			if( not ci.is_boxed ) {
				continue;
			}
			for( auto const *m : ci.members ) {
				if( m->checked_type and is_non_escaping( m->checked_type ) ) {
					auto const here = impl::location_scope( m->line, m->file );
					fail( "std.Box cannot hold a View or a non-escaping value" );
				}
			}
		}
		for( auto const &[t, ci] : prog.classes ) {
			if( ci.decl->layout != ClassLayout::Variant ) {
				continue;
			}
			for( auto const *m : ci.members ) {
				if( m->checked_type and is_non_escaping( m->checked_type ) ) {
					auto const here = impl::location_scope( m->line, m->file );
					fail( "A VARIANT cannot hold a View or a non-escaping value" );
				}
			}
		}
		// 2. Functions cannot return non-escaping values or take arrays of them
		for( auto const *cf : prog.functions ) {
			if( cf->owner ) {
				auto const &oci = class_of( cf->owner );
				if( oci.is_view ) {
					continue;
				}
				if( ast::is_prelude( oci.decl->file ) and
				    oci.decl->name.starts_with( "std.Optional(" ) ) {
					continue;
				}
			}
			auto const here = impl::location_scope( cf->line, cf->file );
			if( not cf->is_constructor and
			    not is_one_of( cf->intrinsic,
			                   { "make_mutable_view",
			                     "sys_mutable_view",
			                     "sys_readonly_view" } ) and
			    cf->checked_result_type and
			    is_non_escaping( cf->checked_result_type ) ) {
				fail(
				  "A View or a value that holds one cannot be returned from a "
				  "function" );
			}
			for( auto const &p : cf->params ) {
				if( p->checked_type and
				    ( is_array( p->checked_type ) or
				      is_fixed_array( p->checked_type ) ) and
				    is_non_escaping( p->checked_type ) ) {
					fail( "An array cannot hold a View or a lambda that captures one" );
				}
			}
			if( cf->body ) {
				check_function_views( *cf );
			}
		}
	}
	void checker::check_function_views( ASTNodeStatementFunctionUser const &f ) {
		struct view_lock {
			ASTNode const *view_var;
			std::string view_name;
			std::set<ASTNode const *> roots;
			bool exclusive = false;
		};
		std::map<ASTNode const *, int> decl_depth{ };
		std::map<ASTNode const *, std::set<ASTNode const *>> view_roots{ };
		std::vector<std::vector<view_lock>> active_locks{ };
		int scope_depth = 0;

		// Parameters and self live at depth 0
		decl_depth[&f] = 0;
		for( auto const &p : f.params ) {
			decl_depth[p.get( )] = 0;
		}
		if( f.owner ) {
			auto const &oci = class_of( f.owner );
			for( auto const *m : oci.members ) {
				decl_depth[m] = 0;
			}
		}

		auto depth_of = [&]( ASTNode const *root ) -> int {
			if( not root ) {
				return -1;
			}
			if( auto const it = decl_depth.find( root ); it != decl_depth.end( ) ) {
				return it->second;
			}
			// Top-level CONST or outer capture from enclosing function
			return -1;
		};

		auto name_of_root = [&]( ASTNode const *root ) -> std::string {
			if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( root );
			    v ) {
				return v->identifier->identifier_name;
			}
			if( auto const *p =
			      dynamic_cast<ASTNodeStatementFunctionParam const *>( root );
			    p ) {
				return p->name;
			}
			if( auto const *fe =
			      dynamic_cast<ASTNodeStatementLoopForEach const *>( root );
			    fe ) {
				return fe->element;
			}
			if( dynamic_cast<ASTNodeStatementFunctionUser const *>( root ) ) {
				return "self";
			}
			if( auto const binding = ast::as_payload_binding( root );
			    binding.source ) {
				return *binding.name;
			}
			return "the viewed variable";
		};

		std::function<std::set<ASTNode const *>( ASTNodeExpression const * )>
		  roots_of_view_expr =
		    [&]( ASTNodeExpression const *e ) -> std::set<ASTNode const *> {
			e = strip_brackets( e );
			if( not e ) {
				return { };
			}
			if( auto const *fc =
			      dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
			    fc and fc->object_call ) {
				return roots_of_view_expr( fc->object_call.get( ) );
			}
			if( auto const *mc =
			      dynamic_cast<ASTNodeExpressionMethodCall const *>( e );
			    mc ) {
				if( mc->object_call ) {
					return roots_of_view_expr( mc->object_call.get( ) );
				}
				if( mc->is_view_create ) {
					if( is_view_type( mc->object->checked_type ) ) {
						return roots_of_view_expr( mc->object.get( ) );
					}
					if( auto const *r = original_root( *mc->object ); r ) {
						return { r };
					}
					return { };
				}
				if( is_non_escaping( mc->checked_type ) ) {
					auto result = roots_of_view_expr( mc->object.get( ) );
					if( not is_view_type( mc->object->checked_type ) ) {
						for( auto const &arg : mc->params ) {
							if( is_non_escaping( arg->checked_type ) ) {
								auto sub = roots_of_view_expr( arg.get( ) );
								result.insert( sub.begin( ), sub.end( ) );
							}
						}
					}
					return result;
				}
			}
			if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
				if( auto const it = view_roots.find( id->declaration );
				    it != view_roots.end( ) ) {
					return it->second;
				}
				return { };
			}
			if( auto const *ma =
			      dynamic_cast<ASTNodeExpressionMemberAccess const *>( e );
			    ma ) {
				return roots_of_view_expr( ma->object.get( ) );
			}
			if( auto const *fc =
			      dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
			    fc and fc->target and fc->target->is_constructor ) {
				auto result = std::set<ASTNode const *>( );
				for( auto const &p : fc->params ) {
					if( is_non_escaping( p->checked_type ) ) {
						auto sub = roots_of_view_expr( p.get( ) );
						result.insert( sub.begin( ), sub.end( ) );
					}
				}
				return result;
			}
			if( auto const *lam = dynamic_cast<ASTNodeExpressionLambda const *>( e );
			    lam ) {
				auto result = std::set<ASTNode const *>( );
				if( auto const *lci = class_of( lam->checked_type ); lci ) {
					for( auto const &c : lci->captures ) {
						if( is_non_escaping( c.decl->checked_type ) ) {
							auto sub = roots_of_view_expr( c.source.get( ) );
							result.insert( sub.begin( ), sub.end( ) );
						}
					}
				}
				return result;
			}
			return { };
		};

		auto is_locked = [&]( ASTNode const *root,
		                      ASTNode const *ignore_view =
		                        nullptr ) -> view_lock const * {
			if( not root ) {
				return nullptr;
			}
			for( auto const &frame : active_locks ) {
				for( auto const &lock : frame ) {
					if( ignore_view and lock.view_var == ignore_view ) {
						continue;
					}
					for( auto const *r : lock.roots ) {
						if( same_object( r, root ) ) {
							return &lock;
						}
					}
				}
			}
			return nullptr;
		};

		auto is_exclusively_locked = [&]( ASTNode const *root,
		                                  ASTNode const *ignore_view =
		                                    nullptr ) -> view_lock const * {
			if( not root ) {
				return nullptr;
			}
			for( auto const &frame : active_locks ) {
				for( auto const &lock : frame ) {
					if( not lock.exclusive or
					    ( ignore_view and lock.view_var == ignore_view ) ) {
						continue;
					}
					for( auto const *r : lock.roots ) {
						if( same_object( r, root ) ) {
							return &lock;
						}
					}
				}
			}
			return nullptr;
		};

		auto lock_kind = []( view_lock const &lock ) {
			if( ast::as_payload_binding( lock.view_var ).source ) {
				return lock.exclusive ? "mutable payload binding" : "payload binding";
			}
			return lock.exclusive ? "mutable view" : "view";
		};

		auto check_not_locked = [&]( ASTNode const *root,
		                             ASTNode const &site,
		                             ASTNode const *ignore_view = nullptr ) {
			// Changing a payload binding changes what it is part of, which others
			// may also be looking at
			while( root ) {
				if( auto const *lock = is_locked( root, ignore_view ); lock ) {
					auto const here = impl::location_scope( site.line, site.file );
					fail( std::format( "Cannot change {} while {} {} is active",
					                   name_of_root( root ),
					                   lock_kind( *lock ),
					                   lock->view_name ) );
				}
				auto const binding = ast::as_payload_binding( root );
				if( not binding.source ) {
					break;
				}
				ignore_view = root;
				root = original_root( *binding.source );
			}
		};

		auto check_not_exclusively_locked = [&]( ASTNode const *root,
		                                         ASTNode const &site,
		                                         ASTNode const *ignore_view =
		                                           nullptr ) {
			if( auto const *lock = is_exclusively_locked( root, ignore_view );
			    lock ) {
				auto const here = impl::location_scope( site.line, site.file );
				fail( std::format( "Cannot access {} while {} {} is active",
				                   name_of_root( root ),
				                   lock_kind( *lock ),
				                   lock->view_name ) );
			}
		};

		// The MutableView variable that a new mutable view is made from, e.g. w in
		// w.mutable_view( 2, 4 ), or null
		auto viewed_view = [&]( ASTNodeExpression const *e ) -> ASTNode const * {
			e = strip_brackets( e );
			if( auto const *fc =
			      dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
			    fc and fc->object_call ) {
				e = strip_brackets( fc->object_call.get( ) );
			}
			auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( e );
			if( not mc or not mc->is_view_create or
			    not is_view_type( mc->object->checked_type ) ) {
				return nullptr;
			}
			return original_root( *mc->object );
		};

		// A mutable view can be made of what parent, a mutable view, is of.  It
		// borrows from parent, and from what parent borrowed, but from no other
		// view of the same
		auto check_not_locked_by_others = [&]( ASTNode const *root,
		                                       ASTNode const *parent,
		                                       ASTNode const &site,
		                                       ASTNode const *self = nullptr ) {
			auto const of_parent = view_roots.find( parent );
			for( auto const &frame : active_locks ) {
				for( auto const &lock : frame ) {
					if( lock.view_var == parent or lock.view_var == self or
					    ( of_parent != view_roots.end( ) and
					      of_parent->second.contains( lock.view_var ) ) ) {
						continue;
					}
					for( auto const *r : lock.roots ) {
						if( same_object( r, root ) ) {
							auto const here = impl::location_scope( site.line, site.file );
							fail( std::format( "Cannot change {} while {} {} is active",
							                   name_of_root( root ),
							                   lock_kind( lock ),
							                   lock.view_name ) );
						}
					}
				}
			}
		};

		auto check_enclosing = [&]( ASTNode const *view_var,
		                            std::string const &view_name,
		                            std::set<ASTNode const *> const &roots,
		                            ASTNode const &site ) {
			int const vdepth = depth_of( view_var );
			for( auto const *r : roots ) {
				if( depth_of( r ) > vdepth ) {
					auto const here = impl::location_scope( site.line, site.file );
					fail( std::format( "View {} cannot refer to {}, which ends before it",
					                   view_name,
					                   name_of_root( r ) ) );
				}
			}
		};

		auto check_call_views = [&]( ASTNode const &call,
		                             ASTNodeStatementFunctionUser const *target,
		                             ASTNodeExpression const *object,
		                             std::vector<ASTNodeExpression const *> const
		                               &args,
		                             ArrayMethod array_method ) {
			auto mutated = std::vector<ASTNode const *>( );
			if( object ) {
				bool const mutates_obj = ( ( target and target->mutates_me ) or
				                           changes_array( array_method ) ) and
				                         not is_non_escaping( object->checked_type );
				if( mutates_obj ) {
					if( auto const *r = original_root( *object ); r ) {
						check_not_locked( r, call );
						mutated.push_back( r );
					}
				}
			} else if( target and target->owner and not target->is_constructor and
			           target->mutates_me ) {
				check_not_locked( &f, call );
				mutated.push_back( &f );
			}
			if( target ) {
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
				     ++n ) {
					if( target->params[n]->is_mutable and
					    not is_non_escaping( args[n]->checked_type ) ) {
						if( auto const *r = original_root( *args[n] ); r ) {
							check_not_locked( r, call );
							mutated.push_back( r );
						}
					}
				}
			}
			// If a mutating method on a non-escaping object (or a MUTABLE
			// non-escaping parameter) is given another non-escaping argument, it may
			// store that view, so require enclosing scope and propagate its roots to
			// the receiver's lock
			auto propagate_stored_views = [&]( ASTNode const *receiver,
			                                   ASTNodeExpression const *skip_expr ) {
				if( not receiver ) {
					return;
				}
				auto incoming = std::set<ASTNode const *>( );
				for( auto const *a : args ) {
					if( a != skip_expr and is_non_escaping( a->checked_type ) ) {
						auto sub = roots_of_view_expr( a );
						incoming.insert( sub.begin( ), sub.end( ) );
					}
				}
				if( incoming.empty( ) ) {
					return;
				}
				check_enclosing( receiver, name_of_root( receiver ), incoming, call );
				view_roots[receiver].insert( incoming.begin( ), incoming.end( ) );
				for( auto &frame : active_locks ) {
					for( auto &lock : frame ) {
						if( lock.view_var == receiver ) {
							lock.roots.insert( incoming.begin( ), incoming.end( ) );
						}
					}
				}
			};
			if( object and target and target->mutates_me and
			    is_non_escaping( object->checked_type ) and
			    not is_view_type( object->checked_type ) ) {
				propagate_stored_views( original_root( *object ), nullptr );
			}
			if( target ) {
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
				     ++n ) {
					if( target->params[n]->is_mutable and
					    is_non_escaping( args[n]->checked_type ) ) {
						propagate_stored_views( original_root( *args[n] ), args[n] );
					}
				}
			}
			// Check view argument vs mutated root aliasing at this call site
			auto view_arg_roots = std::set<ASTNode const *>( );
			auto mut_view_arg_roots = std::vector<ASTNode const *>( );
			auto read_arg_roots = std::vector<ASTNode const *>( );
			auto collect_view_arg = [&]( ASTNodeExpression const *e ) {
				if( not e ) {
					return;
				}
				if( is_mutable_view_type( e->checked_type ) ) {
					auto r = roots_of_view_expr( e );
					for( auto const *rr : r ) {
						mut_view_arg_roots.push_back( rr );
					}
				} else if( is_non_escaping( e->checked_type ) ) {
					auto r = roots_of_view_expr( e );
					view_arg_roots.insert( r.begin( ), r.end( ) );
				} else if( auto const *r = original_root( *e ); r ) {
					read_arg_roots.push_back( r );
				}
			};
			collect_view_arg( object );
			for( auto const *a : args ) {
				collect_view_arg( a );
			}
			// Two MutableView arguments cannot alias each other, nor any other
			// argument
			if( not mut_view_arg_roots.empty( ) ) {
				auto const here = impl::location_scope( call.line, call.file );
				for( std::size_t i = 0; i < mut_view_arg_roots.size( ); ++i ) {
					for( std::size_t j = i + 1; j < mut_view_arg_roots.size( ); ++j ) {
						if( same_object( mut_view_arg_roots[i], mut_view_arg_roots[j] ) ) {
							fail( std::format(
							  "Cannot pass two mutable views of {} in the same call",
							  name_of_root( mut_view_arg_roots[i] ) ) );
						}
					}
					for( auto const *vr : view_arg_roots ) {
						if( same_object( mut_view_arg_roots[i], vr ) ) {
							fail(
							  std::format( "Cannot pass a mutable view and another view of "
							               "{} in the same call",
							               name_of_root( mut_view_arg_roots[i] ) ) );
						}
					}
					for( auto const *mr : mutated ) {
						if( same_object( mut_view_arg_roots[i], mr ) ) {
							fail(
							  std::format( "Cannot pass a mutable view of {} to a call that "
							               "also changes it",
							               name_of_root( mut_view_arg_roots[i] ) ) );
						}
					}
					for( auto const *rr : read_arg_roots ) {
						if( same_object( mut_view_arg_roots[i], rr ) ) {
							fail(
							  std::format( "Cannot pass a mutable view of {} alongside {} in "
							               "the same call",
							               name_of_root( mut_view_arg_roots[i] ),
							               name_of_root( rr ) ) );
						}
					}
				}
			}
			if( not view_arg_roots.empty( ) and not mutated.empty( ) ) {
				auto const here = impl::location_scope( call.line, call.file );
				for( auto const *mr : mutated ) {
					for( auto const *vr : view_arg_roots ) {
						if( same_object( mr, vr ) ) {
							fail( std::format(
							  "Cannot pass a view of {} to a call that also changes it",
							  name_of_root( mr ) ) );
						}
					}
				}
			}
			// Check if any lambda argument or callable object mutates a currently
			// locked root
			auto lambdas = std::vector<class_info const *>( );
			auto add_lambdas = [&]( TypePtr t ) {
				if( t ) {
					auto found = prog.lambdas_in( t );
					lambdas.insert( lambdas.end( ), found.begin( ), found.end( ) );
				}
			};
			if( object ) {
				add_lambdas( object->checked_type );
			}
			for( auto const *a : args ) {
				add_lambdas( a->checked_type );
			}
			if( not lambdas.empty( ) and not active_locks.empty( ) ) {
				if( not memory_analysed ) {
					memory_analysed = true;
					analyse_memory_changes( );
				}
				for( auto const *lc : lambdas ) {
					for( auto const &c : lc->captures ) {
						auto const in_mem = memory_changes.find( c.decl.get( ) );
						auto const of_handles =
						  in_mem != memory_changes.end( ) and in_mem->second;
						if( not lambda_changes( *lc, c.decl.get( ) ) and not of_handles ) {
							continue;
						}
						auto const *r = original_root( *c.source );
						auto const changed =
						  of_handles ? handle_sources( { r } ) : node_set{ r };
						for( auto const *ch : changed ) {
							check_not_locked( ch, call );
						}
					}
				}
			}
		};

		// The variant cannot change while a payload binding is another name for
		// part of it
		auto lock_binding = [&]( ASTNode const &decl ) {
			auto const binding = ast::as_payload_binding( &decl );
			decl_depth[&decl] = scope_depth;
			if( auto const *root = original_root( *binding.source ); root ) {
				if( binding.is_mutable ) {
					check_not_locked( root, decl );
				}
				active_locks.back( ).push_back(
				  { &decl, *binding.name, { root }, binding.is_mutable } );
			}
		};

		std::function<void( ASTNode const * )> walk = [&]( ASTNode const *n ) {
			if( not n ) {
				return;
			}
			if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
				++scope_depth;
				active_locks.emplace_back( );
				for( auto const &item : b->body ) {
					walk( item.get( ) );
				}
				active_locks.pop_back( );
				--scope_depth;
				return;
			}
			if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
				if( v->checked_type and
				    ( is_array( v->checked_type ) or
				      is_fixed_array( v->checked_type ) ) and
				    is_non_escaping( v->checked_type ) ) {
					auto const here = impl::location_scope( v->line, v->file );
					fail( "An array cannot hold a View or a lambda that captures one" );
				}
				walk( v->rhs.get( ) );
				// If rhs was a moved identifier whose move was cancelled by an active
				// view, don't share storage
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>(
				      strip_brackets( v->rhs.get( ) ) );
				    id and prog.shared_moves.contains( v ) and
				    not prog.moves.contains( id ) ) {
					prog.shared_moves.erase( v );
				}
				decl_depth[v] = scope_depth;
				if( v->checked_type and is_non_escaping( v->checked_type ) ) {
					auto roots = roots_of_view_expr( v->rhs.get( ) );
					bool const exclusive = is_mutable_view_type( v->checked_type );
					auto const &vname = v->identifier->identifier_name;
					check_enclosing( v, vname, roots, *v );
					if( exclusive ) {
						if( auto const *parent = viewed_view( v->rhs.get( ) ); parent ) {
							// parent is locked while v is used
							roots.insert( parent );
							for( auto const *r : roots ) {
								check_not_locked_by_others( r, parent, *v );
							}
						} else {
							for( auto const *r : roots ) {
								check_not_locked( r, *v );
							}
						}
					}
					view_roots[v] = roots;
					if( not active_locks.empty( ) ) {
						active_locks.back( ).push_back(
						  { v, vname, std::move( roots ), exclusive } );
					}
				}
				return;
			}
			if( auto const *a =
			      dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>(
			        n );
			    a ) {
				walk( a->right.get( ) );
				if( a->left->checked_type and
				    is_non_escaping( a->left->checked_type ) ) {
					// Rebinding a view, non-escaping lambda, or non-escaping class /
					// member
					auto new_roots = roots_of_view_expr( a->right.get( ) );
					auto const *vdecl = original_root( *a->left );
					auto const vname = name_of_root( vdecl );
					check_enclosing( vdecl, vname, new_roots, *a );
					if( is_mutable_view_type( a->left->checked_type ) ) {
						auto const *parent = viewed_view( a->right.get( ) );
						if( parent and parent != vdecl ) {
							new_roots.insert( parent );
							for( auto const *r : new_roots ) {
								check_not_locked_by_others( r, parent, *a, vdecl );
							}
						} else {
							for( auto const *r : new_roots ) {
								check_not_locked( r, *a, vdecl );
							}
						}
					}
					view_roots[vdecl].insert( new_roots.begin( ), new_roots.end( ) );
					for( auto &frame : active_locks ) {
						for( auto &lock : frame ) {
							if( lock.view_var == vdecl ) {
								lock.roots.insert( new_roots.begin( ), new_roots.end( ) );
							}
						}
					}
					return;
				}
				walk( a->left.get( ) );
				check_not_locked( original_root( *a->left ), *a );
				return;
			}
			if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( n ); id ) {
				auto const *root = original_root( *id );
				check_not_exclusively_locked( root, *id );
				// Reading a locked variable must copy, never move
				if( prog.moves.contains( id ) and is_locked( root ) ) {
					prog.moves.erase( id );
				}
				return;
			}
			if( auto const *th = dynamic_cast<ASTNodeStatementThrow const *>( n );
			    th ) {
				walk( th->value.get( ) );
				if( th->value and th->value->checked_type and
				    is_non_escaping( th->value->checked_type ) ) {
					auto const here = impl::location_scope( th->line, th->file );
					fail( "A View or a lambda that captures one cannot be thrown" );
				}
				return;
			}
			if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n );
			    r ) {
				walk( r->expression.get( ) );
				return;
			}
			if( auto const *i =
			      dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n );
			    i ) {
				walk( i->condition.get( ) );
				if( i->variant_binding_expr ) {
					++scope_depth;
					active_locks.emplace_back( );
					lock_binding( *i );
					walk( i->true_block.get( ) );
					active_locks.pop_back( );
					--scope_depth;
					walk( i->false_block.get( ) );
					return;
				}
				if( i->static_condition ) {
					walk( *i->static_condition ? i->true_block.get( )
					                           : i->false_block.get( ) );
				} else {
					walk( i->true_block.get( ) );
					walk( i->false_block.get( ) );
				}
				return;
			}
			if( auto const *l =
			      dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n );
			    l ) {
				// Walk twice so loop-carried view rebindings catch mutations on the
				// next iteration
				walk( l->loop_body.get( ) );
				walk( l->step_body.get( ) );
				walk( l->loop_body.get( ) );
				walk( l->step_body.get( ) );
				return;
			}
			if( auto const *fe =
			      dynamic_cast<ASTNodeStatementLoopForEach const *>( n );
			    fe ) {
				walk( fe->group.get( ) );
				++scope_depth;
				active_locks.emplace_back( );
				decl_depth[fe] = scope_depth;
				// Lock the viewed container during FOREACH over a View or .view()
				if( fe->group and fe->group->checked_type and
				    is_non_escaping( fe->group->checked_type ) ) {
					auto roots = roots_of_view_expr( fe->group.get( ) );
					if( auto const *parent = viewed_view( fe->group.get( ) ); parent ) {
						roots.insert( parent );
					}
					active_locks.back( ).push_back(
					  { fe,
					    fe->element,
					    std::move( roots ),
					    is_mutable_view_type( fe->group->checked_type ) } );
				}
				walk( fe->loop_body.get( ) );
				walk( fe->loop_body.get( ) );
				active_locks.pop_back( );
				--scope_depth;
				return;
			}
			if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n );
			    sw ) {
				walk( sw->expression.get( ) );
				for( auto const &c : sw->cases ) {
					for( auto const &v2 : c->values ) {
						walk( v2->first.get( ) );
						walk( v2->last.get( ) );
					}
					if( c->binding_source ) {
						++scope_depth;
						active_locks.emplace_back( );
						lock_binding( *c );
						walk( c->body.get( ) );
						active_locks.pop_back( );
						--scope_depth;
					} else {
						walk( c->body.get( ) );
					}
				}
				walk( sw->default_body.get( ) );
				return;
			}
			if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
				walk( t->body.get( ) );
				for( auto const &c2 : t->catches ) {
					walk( c2->body.get( ) );
				}
				walk( t->finally_body.get( ) );
				return;
			}
			if( auto const *fc =
			      dynamic_cast<ASTNodeExpressionFunctionCall const *>( n );
			    fc ) {
				if( fc->object_call ) {
					walk( fc->object_call.get( ) );
					return;
				}
				auto args = std::vector<ASTNodeExpression const *>( );
				for( auto const &p : fc->params ) {
					walk( p.get( ) );
					args.push_back( p.get( ) );
				}
				check_call_views( *fc, fc->target, nullptr, args, ArrayMethod::None );
				return;
			}
			if( auto const *mc =
			      dynamic_cast<ASTNodeExpressionMethodCall const *>( n );
			    mc ) {
				if( mc->object_call ) {
					walk( mc->object_call.get( ) );
					return;
				}
				walk( mc->object.get( ) );
				auto args = std::vector<ASTNodeExpression const *>( );
				for( auto const &p : mc->params ) {
					walk( p.get( ) );
					args.push_back( p.get( ) );
				}
				if( mc->is_mutable_view_create and
				    not is_view_type( mc->object->checked_type ) ) {
					check_not_locked( original_root( *mc->object ), *mc );
				}
				if( not mc->is_view_create ) {
					check_call_views(
					  *mc, mc->target, mc->object.get( ), args, mc->array_method );
				}
				return;
			}
			if( auto const *op =
			      dynamic_cast<ASTNodeExpressionOperatorCall const *>( n );
			    op ) {
				auto args = std::vector<ASTNodeExpression const *>( );
				if( op->left ) {
					walk( op->left.get( ) );
					args.push_back( op->left.get( ) );
				}
				walk( op->right.get( ) );
				args.push_back( op->right.get( ) );
				check_call_views( *op, op->target, nullptr, args, ArrayMethod::None );
				return;
			}
			if( auto const *ac = dynamic_cast<ASTNodeExpressionCall const *>( n );
			    ac ) {
				if( ac->object_call ) {
					walk( ac->object_call.get( ) );
					return;
				}
				auto args = std::vector<ASTNodeExpression const *>( );
				for( auto const &p : ac->params ) {
					walk( p.get( ) );
					args.push_back( p.get( ) );
				}
				check_call_views(
				  *ac, ac->constructor, nullptr, args, ArrayMethod::None );
				return;
			}
			if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( n );
			    is ) {
				walk( is->expression.get( ) );
				return;
			}
			if( auto const *m =
			      dynamic_cast<ASTNodeExpressionMemberAccess const *>( n );
			    m ) {
				walk( m->object.get( ) );
				return;
			}
			if( auto const *br =
			      dynamic_cast<ASTNodeExpressionBracketed const *>( n );
			    br ) {
				walk( br->expression.get( ) );
				return;
			}
			if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n );
			    cv ) {
				walk( cv->expression.get( ) );
				return;
			}
			if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n );
			    ix ) {
				if( ix->checked_type and
				    ( is_array( ix->checked_type ) or
				      is_fixed_array( ix->checked_type ) ) and
				    is_non_escaping( ix->checked_type ) ) {
					auto const here = impl::location_scope( ix->line, ix->file );
					fail( "An array cannot hold a View or a lambda that captures one" );
				}
				walk( ix->target.get( ) );
				for( auto const &idx : ix->indices ) {
					walk( idx.get( ) );
				}
				return;
			}
			if( auto const *al =
			      dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n );
			    al ) {
				if( al->checked_type and is_non_escaping( al->checked_type ) ) {
					auto const here = impl::location_scope( al->line, al->file );
					fail( "An array cannot hold a View or a lambda that captures one" );
				}
				for( auto const &el : al->elements ) {
					walk( el.get( ) );
				}
				return;
			}
		};

		walk( f.body.get( ) );
	}
	std::vector<ASTNodeStatementFunctionUser *>
	checker::class_functions( class_info const &ci ) {
		auto result = ci.constructors;
		result.insert( result.end( ), ci.methods.begin( ), ci.methods.end( ) );
		result.insert(
		  result.end( ), ci.conversions.begin( ), ci.conversions.end( ) );
		result.insert( result.end( ), ci.getters.begin( ), ci.getters.end( ) );
		result.insert( result.end( ), ci.setters.begin( ), ci.setters.end( ) );
		if( ci.destructor ) {
			result.push_back( ci.destructor );
		}
		return result;
	}
} // namespace daw::basically::check::detail
