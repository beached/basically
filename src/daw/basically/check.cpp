// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "check/checker.h"

namespace daw::basically::check::detail {
	void checker::run( ASTNodeBlock &root ) {
		struct activate {
			explicit activate( checker *c ) {
				active = c;
			}
			activate( activate const & ) = delete;
			activate &operator=( activate const & ) = delete;
			~activate( ) {
				active = nullptr;
			}
		} const activated( this );
		take_customizations( root );
		// Class types first, as everything else can use them
		for( auto &item : root.body ) {
			if( auto *c = ast::dyn_cast<ASTNodeStatementClass>( item.get( ) ); c ) {
				register_class( *c );
			} else if( auto *e = ast::dyn_cast<ASTNodeStatementEnum>( item.get( ) );
			           e ) {
				register_enum( *e );
			}
		}
		// Generic ALIASes are only looked through where they are used, so they can
		// be in any order
		for( auto &item : root.body ) {
			if( auto *a = ast::dyn_cast<ASTNodeStatementAlias>( item.get( ) );
			    a and not a->type_params.empty( ) ) {
				register_generic_alias( *a );
			}
		}
		for( auto &[t, ci] : prog.classes ) {
			// One with a WHEN waits until its conditions can be worked out
			if( ci.decl->whens.empty( ) ) {
				collect_class( ci );
			}
		}
		prog.string_type = find_type( "std.String", 0 );
		fail_if( not prog.string_type, "The prelude has no class String" );
		for( auto &item : root.body ) {
			if( auto *c = ast::dyn_cast<ASTNodeStatementConst>( item.get( ) ); c ) {
				top_constants.push_back( c );
			}
		}
		early_limit = top_constants.size( );
		// Top level ALIASes next, as signatures can use them
		auto top_aliases = std::vector<ASTNodeStatementAlias const *>( );
		for( auto &item : root.body ) {
			if( auto *a = ast::dyn_cast<ASTNodeStatementAlias>( item.get( ) ); a ) {
				top_aliases.push_back( a );
			}
		}
		check_alias_order( top_aliases );
		for( auto &item : root.body ) {
			if( auto *a = ast::dyn_cast<ASTNodeStatementAlias>( item.get( ) ); a ) {
				check_stmt( *a );
			}
		}
		// The values of the ENUMs, which signatures can have as defaults.  Their
		// numbers can use other CONSTs, so they wait for those, or for a use
		auto enum_value = []( ASTNodeStatementConst const &c ) {
			return ast::dyn_cast<ASTNodeExpressionValueEnum>( c.value.get( ) );
		};
		for( auto &item : root.body ) {
			if( auto *c = ast::dyn_cast<ASTNodeStatementConst>( item.get( ) );
			    c and enum_value( *c ) ) {
				auto const here = impl::location_scope( c->line, c->file );
				(void)check_expr( *c->value, nullptr );
				declare( c->name, c );
				constants_checked_early.insert( c );
			}
		}
		for( auto &item : root.body ) {
			ASTNode *node = item.get( );
			if( auto *f = ast::dyn_cast<ASTNodeStatementFunctionUser>( node ); f ) {
				add_callable( callable{ f->name, false, f } );
			} else if( auto *o = ast::dyn_cast<ASTNodeStatementOperator>( node );
			           o ) {
				auto *op_fn =
				  ast::dyn_cast<ASTNodeStatementFunctionUser>( o->m_func.get( ) );
				fail_if( not op_fn, "Unexpected operator definition" );
				add_callable( callable{ op_fn->name, true, op_fn } );
			} else if( auto *d = ast::dyn_cast<ASTNodeStatementDeclare>( node );
			           d and d->is_variable ) {
				// Named as a CONST is, and not something that can be called
				auto const here = impl::location_scope( d->line, d->file );
				d->checked_type = resolve_type( *d->result_type );
				fail_if(
				  not( is_numeric( d->checked_type ) or is_boolean( d->checked_type ) or
					     is_handle( d->checked_type ) ),
				  std::format( "declare var {}: a number, Boolean or Handle, not a {}",
					             d->name,
					             type_name( d->checked_type ) ) );
				declare( d->name, d );
			} else if( d ) {
				add_callable( callable{ d->name, false, make_declared( *d ) } );
			} else if( ast::dyn_cast<ASTNodeStatementAlias>( node ) or
			           ast::dyn_cast<ASTNodeStatementConst>( node ) or
			           ast::dyn_cast<ASTNodeStatementEnum>( node ) or
			           ast::dyn_cast<ASTNodeStatementClass>( node ) ) {
				continue;
			} else {
				fail( std::format( "A top level {} is not supported yet",
				                   node_kind( *node ) ) );
			}
		}
		for( auto const *a : top_aliases ) {
			auto const here = impl::location_scope( a->line, a->file );
			auto const &name = a->identifier->identifier;
			auto const unit = options->files->file( a->file ).unit;
			fail_if(
			  std::any_of( callables.begin( ),
			               callables.end( ),
			               [&]( callable const &f ) {
				               return not f.is_operator and f.name == name and
				                      options->files->file( f.function->file ).unit ==
				                        unit;
			               } ),
			  std::format( "alias {}: {} is already a function", name, name ) );
		}
		for( auto const &[alias, target] : globals.function_aliases ) {
			check_function_alias( alias, target );
		}
		for( auto const &c : callables ) {
			// A generic function's typed parameters are resolved too, so calls
			// can check their arguments against them
			(void)recover( [&] {
				prepare_signature( *c.function );
			} );
		}
		for( auto &[t, ci] : prog.classes ) {
			if( ci.decl->generic ) {
				// Checked as they are needed
				continue;
			}
			if( not ci.decl->whens.empty( ) ) {
				unsigned_classes.insert( &ci );
				continue;
			}
			(void)recover( [&] {
				sign_class( ci );
			} );
		}
		for( auto const &c : callables ) {
			if( c.is_operator ) {
				(void)recover( [&] {
					check_library_operator( *c.function );
				} );
			}
		}
		// Nothing can be checked against a declaration with an error
		if( has_errors( ) ) {
			return;
		}
		signatures_ready = true;
		// The CONSTs worked out while compiling wait until the classes are
		// complete, as running code needs them
		defer_evaluation = true;
		for( std::size_t n = 0; n < waiting_defaults.size( ); ++n ) {
			check_default_values( *waiting_defaults[n] );
		}
		waiting_defaults.clear( );
		for( std::size_t n = 0; n < top_constants.size( ); ++n ) {
			auto *c = top_constants[n];
			// Its value cannot use a CONST written after it, though the
			// functions that are checked for it can
			early_limit = n;
			if( auto const *v = enum_value( *c ); v ) {
				number_enum( *v->decl );
			} else if( constants_checked_early.insert( c ).second ) {
				check_stmt( *c );
			}
		}
		constants_declared = true;
		defer_evaluation = false;
		for( auto &[t, ci] : prog.classes ) {
			if( not ci.decl->generic ) {
				resolve_whens( ci );
				ensure_members( ci );
			}
		}
		// Mistakes in the program's ALIASes are found even when they are not used
		auto declared = std::vector<ASTNodeStatementClass const *>( );
		for( auto const &[t, ci] : prog.classes ) {
			if( not ci.decl->generic and
			    not options->files->is_library( ci.decl->file ) and
			    not ast::is_system( ci.decl->file ) and
			    not ci.decl->aliases.empty( ) ) {
				declared.push_back( ci.decl );
			}
		}
		for( auto const *c : declared ) {
			auto const *saved_class = std::exchange( outer_class, c );
			for( auto const &a : c->aliases ) {
				(void)class_alias( *c, a->identifier->identifier );
			}
			outer_class = saved_class;
		}
		find_string_functions( );
		instantiate_customizations( );
		(void)recover( [&] {
			check_main( );
		} );
		// callables grows as instances are made, so index rather than iterate
		for( std::size_t n = 0; n < callables.size( ); ++n ) {
			auto *f = callables[n].function;
			// A library's functions are checked when they are used
			if( not f->is_generic( ) and not is_excluded( *f ) and
			    not options->files->is_library( f->file ) ) {
				(void)recover( [&] {
					ensure_checked( *f );
				} );
			}
		}
		for( auto &[t, ci] : prog.classes ) {
			// A lambda is checked where it is made.  After an error one can be
			// left that never was, and it cannot be checked from here
			if( ci.decl->generic or ( ci.is_lambda and has_errors( ) ) ) {
				continue;
			}
			for( auto *f : class_functions( ci ) ) {
				if( not f->is_generic( ) and not is_excluded( *f ) ) {
					(void)recover( [&] {
						ensure_checked( *f );
					} );
				}
			}
		}
		(void)recover( [&] {
			check_customization_functions( );
		} );
		(void)recover( [&] {
			finish_class_instances( );
		} );
		(void)recover( [&] {
			fill_function_values( );
		} );
		// What follows needs the whole program
		if( has_errors( ) ) {
			return;
		}
		for( auto &[t, ci] : prog.classes ) {
			(void)compute_needs_destroy( ci );
		}
		// The prelude's that nothing uses are left, so that a program does not
		// wait for them.  The program's are worked out, as they can have errors
		std::erase_if( pending_constants, [&]( pending_constant const &p ) {
			return not options->files->is_program( p.c->file ) and not p.function and
			       not looked_up.contains( p.c );
		} );
		// The CONSTs whose values nothing needed while checking, all at once
		evaluate_pending( std::exchange( pending_constants, { } ) );
		check_all_annotations( );
		for( auto &[t, ci] : prog.classes ) {
			(void)compute_copyable( ci );
		}
		check_all_invariants( );
		analyse_throws( );
		// The functions for the errors of isolated entries are made once what
		// they throw is known, and then checked as the rest were
		while( add_isolated_errors( ) ) {
			finish_class_instances( );
			fill_function_values( );
			for( auto &[t, ci] : prog.classes ) {
				(void)compute_needs_destroy( ci );
			}
			evaluate_pending( std::exchange( pending_constants, { } ) );
			for( auto &[t, ci] : prog.classes ) {
				(void)compute_copyable( ci );
			}
			check_all_invariants( );
			analyse_throws( );
		}
		fail_if( not prog.isolated.empty( ) and not prog.main,
		         "std.process.isolate starts this program again, so it needs a "
		         "Main" );
		analyse_changes( );
		check_function_targets( );
		restrict_lambda_copies( );
		validate_contracts( );
		analyse_moves( );
		for( auto const &[t, ci] : prog.classes ) {
			for( auto const *f : ci.conversions ) {
				fail_if( f->mutates_me,
				         std::format( "class {}: operator as {} cannot change self",
				                      ci.decl->name,
				                      type_name( f->checked_result_type ) ) );
			}
		}
		marking_slices = true;
		mark_all_changed_elements( );
		check_all_views( );
		check_exports( root );
	}
	/// A lambda that changes a member of self, or self, cannot be copied: a
	/// copy has its own copy of self's members, which it could only read
	void checker::restrict_lambda_copies( ) {
		for( auto &[t, ci] : prog.classes ) {
			if( not ci.is_lambda ) {
				continue;
			}
			for( auto &c : ci.captures ) {
				c.changed = lambda_changes( ci, c.decl.get( ) );
			}
			for( auto &c : ci.captures ) {
				auto const *source = c.source->declaration;
				bool const of_self =
				  prog.member_of.contains( source ) or
				  ast::dyn_cast<ASTNodeStatementFunctionUser>( source );
				c.stays = of_self and c.changed;
				if( c.stays ) {
					ci.copyable = false;
					ci.not_copyable_reason = std::format(
					  "it changes {}, which is {}, and a copy of a lambda can only read "
					  "self and its members",
					  c.decl->name,
					  is_me( c.decl->name ) ? "the object" : "a member of self" );
					break;
				}
			}
		}
	}
	/// OPERATOR [] gives an element and OPERATOR []= changes one.  Neither
	/// can change its arguments
	void checker::check_index_operators( class_info const &ci ) {
		auto const &name = ci.decl->name;
		for( auto const *f : ci.getters ) {
			for( auto const &param : f->params ) {
				fail_if(
				  param->is_mutable,
				  std::format( "class {}: the parameters of operator [] cannot be "
					             "mutable",
					             name ) );
			}
		}
		for( auto const *f : ci.setters ) {
			fail_if( static_cast<bool>( f->result_type ),
			         std::format( "class {}: operator []= has no result", name ) );
			for( auto const &param : f->params ) {
				fail_if(
				  param->is_mutable,
				  std::format( "class {}: the parameters of operator []= cannot be "
					             "mutable",
					             name ) );
			}
		}
	}
	/// Each OPERATOR AS Type of a class converts to a different type, which
	/// is not the class itself
	void checker::check_conversion_operators( class_info const &ci ) {
		auto const &name = ci.decl->name;
		for( std::size_t n = 0; n < ci.conversions.size( ); ++n ) {
			auto const to = ci.conversions[n]->checked_result_type;
			fail_if(
			  to == ci.type,
			  std::format( "class {}: operator as {} is not needed, as a value "
				             "converts to its own type",
			               name,
			               name ) );
			for( std::size_t m = 0; m < n; ++m ) {
				fail_if( ci.conversions[m]->checked_result_type == to,
				         std::format( "class {} has more than one operator as {}",
				                      name,
				                      type_name( to ) ) );
			}
		}
	}
} // namespace daw::basically::check::detail

namespace daw::basically::check {
	bool is_view_function( ast::ASTNodeStatementFunctionUser const *f ) {
		return f and ast::is_prelude( f->file ) and f->name == "std.sys.view";
	}

	ast::ASTNodeExpressionFunctionCall const *
	view_call( ast::ASTNodeExpression const *e ) {
		while( auto const *b =
		         ast::dyn_cast<ast::ASTNodeExpressionBracketed>( e ) ) {
			e = b->expression.get( );
		}
		auto const *c = ast::dyn_cast<ast::ASTNodeExpressionFunctionCall>( e );
		return c and is_view_function( c->target ) ? c : nullptr;
	}

	daw::unique_ptr<program> check_program( ast::ASTNodeBlock &root,
	                                        check_options const &options ) {
		// The prelude's std.target constants are the target's
		for( auto &item : root.body ) {
			if( auto *c = ast::dyn_cast<ast::ASTNodeStatementConst>( item.get( ) );
			    c ) {
				if( c->name == "std.target.arch" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueString>(
					  options.target_arch );
				} else if( c->name == "std.target.os" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueString>(
					  options.target_os );
				} else if( c->name == "std.target.is_debug" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueBoolean>(
					  options.is_debug );
				}
			}
		}
		auto result = daw::make_unique<program>( );
		auto c = detail::checker{ *result };
		c.options = &options;
		try {
			try {
				c.run( root );
			} catch( detail::checker::skipped_check const & ) {
				// The error that it follows from has been given to on_error
			}
		} catch( detail::checker::skipped_check const & ) {
			// The error that caused it has been given
		}
		return result;
	}
} // namespace daw::basically::check
