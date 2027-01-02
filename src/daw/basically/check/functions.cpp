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
	// Functions
	// ************************************************************
	/// The names given to types in a declaration
	void
	checker::check_type_names( std::string const &what,
	                           std::vector<std::string> const &names ) const {
		for( std::size_t n = 0; n < names.size( ); ++n ) {
			auto info = type_info{ TypeKind::Boolean, 0 };
			fail_if(
			  names[n] == "Type" or builtin_type_info( names[n], info ),
			  std::format(
			    "{}: {} is a type, so it cannot be the name of a type parameter",
			    what,
			    names[n] ) );
			auto const before = names.begin( ) + static_cast<std::ptrdiff_t>( n );
			fail_if( std::find( names.begin( ), before, names[n] ) != before,
			         std::format( "{} has two types called {}", what, names[n] ) );
		}
	}
	/// Whether a type, as written, uses a name that can be worked out from
	/// a type that matches it
	bool checker::mentions( ASTNodeExpressionTypeName const &type,
	                        std::string const &name ) {
		if( type.computed or type.outer ) {
			return false;
		}
		if( type.element ) {
			return mentions( *type.element, name );
		}
		if( type.type_args.empty( ) ) {
			return type.identifier == name;
		}
		return std::any_of(
		  type.type_args.begin( ), type.type_args.end( ), [&]( auto const &a ) {
			  return mentions( *a, name );
		  } );
	}
	/// The part of T.Name or T.U.Name that the type before it does not have,
	/// as a reason, or empty
	std::string checker::missing_name( std::string_view name ) {
		auto dot = name.find( '.' );
		auto t = dot == std::string_view::npos
		           ? nullptr
		           : bound_type( name.substr( 0, dot ) );
		while( t and dot != std::string_view::npos ) {
			auto const next = name.find( '.', dot + 1 );
			auto const part = name.substr(
			  dot + 1, next == std::string_view::npos ? next : next - dot - 1 );
			auto const member = type_member( t, part );
			if( not member ) {
				auto const *ci =
				  is_array( t ) or is_fixed_array( t ) ? nullptr : class_of( t );
				if( ci and
				    find_const_of( constants_of( *ci->decl ), std::string( part ) ) ) {
					return { };
				}
				return std::format( "needs {}, which {} does not have",
				                    name.substr( 0, next ),
				                    type_name( t ) );
			}
			t = member;
			dot = next;
		}
		return { };
	}
	/// The same, for a type or an expression in a signature
	std::string checker::missing_name( ASTNodeExpression const *e ) {
		if( not e ) {
			return { };
		}
		auto why = std::string( );
		auto look = [&]( ASTNodeExpression const *part ) {
			if( why.empty( ) ) {
				why = missing_name( part );
			}
		};
		auto look_all = [&]( auto const &parts ) {
			for( auto const &part : parts ) {
				look( part.get( ) );
			}
		};
		if( auto const *t = ast::dyn_cast<ASTNodeExpressionTypeName>( e ); t ) {
			look( t->computed.get( ) );
			look( t->element.get( ) );
			look( t->outer.get( ) );
			look( t->value.get( ) );
			look_all( t->type_args );
			look_all( t->extent_exprs );
			if( why.empty( ) and not t->computed and not t->element and
			    not t->outer ) {
				why = missing_name( std::string_view( t->identifier ) );
			}
		} else if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( e ); i ) {
			why = missing_name( std::string_view( i->identifier_name ) );
		} else if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( e );
		           b ) {
			look( b->expression.get( ) );
		} else if( auto const *op =
		             ast::dyn_cast<ASTNodeExpressionOperatorCall>( e );
		           op ) {
			look( op->left.get( ) );
			look( op->right.get( ) );
		} else if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( e );
		           r ) {
			// std.refl.is_valid( ... ) asks whether there is one
			if( r->query != "is_valid" ) {
				look_all( r->params );
			}
		} else if( auto const *c =
		             ast::dyn_cast<ASTNodeExpressionFunctionCall>( e );
		           c ) {
			look( c->constructed.get( ) );
			look_all( c->params );
			if( why.empty( ) and not c->constructed ) {
				why = missing_name( std::string_view( c->identifier ) );
			}
		} else if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( e );
		           m ) {
			look( m->object.get( ) );
			look_all( m->params );
		} else if( auto const *a =
		             ast::dyn_cast<ASTNodeExpressionMemberAccess>( e );
		           a ) {
			look( a->object.get( ) );
		} else if( auto const *v = ast::dyn_cast<ASTNodeExpressionConvert>( e );
		           v ) {
			look( v->expression.get( ) );
			look( v->type.get( ) );
		} else if( auto const *x = ast::dyn_cast<ASTNodeExpressionIndex>( e ); x ) {
			look( x->target.get( ) );
			look_all( x->indices );
		} else if( auto const *k = ast::dyn_cast<ASTNodeExpressionCall>( e ); k ) {
			look( k->callee.get( ) );
			look_all( k->params );
		}
		return why;
	}
	/// Finds what the signature of a function made for types is missing.  The
	/// types are those of outer_bindings.  Returns whether it can be called
	bool checker::has_signature_names( ASTNodeStatementFunctionUser const &f ) {
		bool const looked_up_by_type =
		  f.owner and is_one_of( f.name, { "[]", "[]=", "as" } );
		if( f.type_bindings.empty( ) or looked_up_by_type ) {
			return true;
		}
		auto why = missing_name( f.result_type.get( ) );
		for( auto const &p : f.params ) {
			if( why.empty( ) ) {
				why = missing_name( p->type.get( ) );
			}
		}
		if( why.empty( ) ) {
			return true;
		}
		missing_names[&f] = std::move( why );
		return false;
	}
	/// Whether a function cannot be called, for that reason.  why is set to it
	/// when there is no other yet
	bool checker::misses_name( ASTNodeStatementFunctionUser const &f,
	                           std::string &why ) const {
		auto const it = missing_names.find( &f );
		if( it == missing_names.end( ) ) {
			return false;
		}
		if( why.empty( ) ) {
			bool const constructor = f.owner and f.name == f.owner->name;
			bool const is_symbol =
			  f.name[0] != '_' and
			  not std::isalpha( static_cast<unsigned char>( f.name[0] ) );
			why = std::format( "{} {} {}",
			                   constructor ? "The constructor"
			                   : is_symbol ? "operator"
			                               : "function",
			                   constructor ? "of " + f.name : f.name,
			                   it->second );
		}
		return true;
	}
	/// Resolves a non-generic function's parameter types and declared
	/// result type
	void checker::prepare_signature( ASTNodeStatementFunctionUser &f ) {
		auto const here = impl::location_scope( f.line, f.file );
		fail_if( f.where and f.is_destructor, "A destructor cannot have a where" );
		if( f.takes_types( ) ) {
			// Its other types can depend on them, so only its copies made for
			// types have a signature
			auto names = f.type_params;
			bool const index_op =
			  f.owner and is_one_of( f.name, { "[]", "[]=", "as" } );
			fail_if(
			  index_op and not names.empty( ),
			  std::format( "operator {} cannot have types of its own, ( of {} )",
				             f.name,
			               names.empty( ) ? "" : names[0] ) );
			for( auto const &p : f.params ) {
				if( p->is_type ) {
					fail_if(
					  index_op or ( not f.owner and is_operator( f ) ),
					  std::format( "operator {} cannot have a Type parameter", f.name ) );
					names.push_back( p->name );
				}
			}
			check_type_names( std::format( "function {}", f.name ), names );
			for( auto const &n : names ) {
				for( auto const &[name, t] : f.type_bindings ) {
					fail_if(
					  n == name,
					  std::format( "{} is already the name of one of the class's types",
						             name ) );
				}
			}
			fail_if( f.is_destructor, "A destructor has no types of its own" );
			for( auto const &n : f.type_params ) {
				fail_if( not std::any_of( f.params.begin( ),
				                          f.params.end( ),
				                          [&]( auto const &p ) {
					                          return p->type and mentions( *p->type, n );
				                          } ),
				         std::format( "The type {0} of function {1} cannot be worked "
				                      "out from a call's arguments, as "
				                      "no parameter's type uses it.  To give it in the "
				                      "call, make it a parameter: {0} as "
				                      "Type const",
				                      n,
				                      f.name ) );
			}
			fail_if( not f.foreign_name.empty( ),
			         std::format( "declare function {} cannot have a Type parameter",
			                      f.name ) );
			return;
		}
		// The result's type can need what a WHERE asks for, as Sorted( of T )
		// can, so it is not worked out for a function that is not called
		bool const has_result = f.result_type and not f.is_generic( );
		bool const wait = has_result and f.where and not f.type_bindings.empty( );
		auto *saved = std::exchange( ctx, nullptr );
		auto const *saved_bindings =
		  std::exchange( outer_bindings, &f.type_bindings );
		auto const *saved_class = std::exchange( outer_class, f.owner );
		// A method's signature can use the class's CONSTs by name
		auto saved_owner = std::exchange(
		  const_owner, f.owner ? constants_of( *f.owner ) : const_owner );
		bool const callable = has_signature_names( f );
		for( auto &param : f.params ) {
			if( not param->type or not callable ) {
				// A generic parameter gets its type in each instance
				continue;
			}
			param->checked_type = resolve_type( *param->type );
			fail_if( param->is_mutable and param->default_value,
			         std::format( "The mutable parameter {} of {} cannot have a "
			                      "default value",
			                      param->name,
			                      f.name ) );
		}
		// A default value can call functions, whose bodies need every class's
		// signatures, so those found before then wait
		if( signatures_ready ) {
			check_default_values( f );
		} else {
			waiting_defaults.push_back( &f );
		}
		if( callable and has_result and
		    ( not wait or unmet_where( f, { } ).empty( ) ) ) {
			f.checked_result_type = resolve_type( *f.result_type );
			// Before any call of it is checked, or run at compile time
			check_view_signature( f );
		}
		const_owner = std::move( saved_owner );
		outer_bindings = saved_bindings;
		outer_class = saved_class;
		ctx = saved;
	}
	void checker::check_default_values( ASTNodeStatementFunctionUser &f ) {
		if( not has_signature_names( f ) ) {
			return;
		}
		auto const here = impl::location_scope( f.line, f.file );
		auto *saved = std::exchange( ctx, nullptr );
		auto const *saved_bindings =
		  std::exchange( outer_bindings, &f.type_bindings );
		auto const *saved_class = std::exchange( outer_class, f.owner );
		auto saved_owner = std::exchange(
		  const_owner, f.owner ? constants_of( *f.owner ) : const_owner );
		for( auto &param : f.params ) {
			if( param->checked_type and param->default_value ) {
				require_convertible(
				  check_expr( *param->default_value, param->checked_type ),
				  param->checked_type,
				  std::format( "The default value of {} in {}", param->name, f.name ) );
			}
		}
		const_owner = std::move( saved_owner );
		outer_bindings = saved_bindings;
		outer_class = saved_class;
		ctx = saved;
	}
	void checker::ensure_checked( ASTNodeStatementFunctionUser &f ) {
		if( unfilled_functions.contains( &f ) ) {
			return;
		}
		switch( states[&f] ) {
		case CheckState::Done:
			break;
		case CheckState::InProgress:
			// One that never returns a value has no result
			fail_if( not f.result_type and not f.checked_result_type and
			           leaves( f.body.get( ), true, true ),
			         std::format( "{} is called recursively before its result "
			                      "type is known; give it a result type "
			                      "with as",
			                      f.name ) );
			return;
		case CheckState::NotStarted:
			// An adapter's error is reworded by what made it, and that of an
			// intrinsic or C function belongs to its caller
			if( not recovers( ) or function_adapters.contains( &f ) or
			    not f.intrinsic.empty( ) or not f.foreign_name.empty( ) ) {
				check_function( f );
				return;
			}
			if( recover( [&] {
				    check_function( f );
			    } ) ) {
				return;
			}
			failed_functions.insert( &f );
			states[&f] = CheckState::Done;
			break;
		}
		// What calls one with an error can be checked when the type of its result
		// is known.  Otherwise it is left out
		if( failed_functions.contains( &f ) and not f.is_constructor and
		    not f.is_destructor and not f.result_type and
		    not f.checked_result_type and leaves( f.body.get( ), true, true ) ) {
			throw skipped_check{ };
		}
	}
	/// The math and vector intrinsics.  Their parameters are generic, so each
	/// instance is checked for the types it was called with, and the result
	/// is worked out from them.  Returns false for any other intrinsic
	bool checker::check_vector_intrinsic( ASTNodeStatementFunctionUser &f,
	                                      std::string const &describe ) {
		auto const &name = f.intrinsic;
		auto type_of = [&]( std::size_t n ) {
			return n < f.params.size( ) ? f.params[n]->checked_type : nullptr;
		};
		auto count = [&]( std::size_t n, std::string_view what ) {
			fail_if( f.params.size( ) != n,
			         std::format( "{} takes {}", describe, what ) );
		};
		auto numbers = [&]( TypePtr t ) {
			return t and
			       ( is_numeric( t ) or ( is_vector( t ) and not is_mask( t ) ) );
		};
		auto floats = [&]( TypePtr t ) {
			return numbers( t ) and lane_is_float( t );
		};
		auto give = [&]( TypePtr t ) {
			f.checked_result_type = t;
			return true;
		};
		auto const shown = [&]( std::size_t n ) {
			return type_name( type_of( n ) );
		};
		if( name == "lanes" ) {
			count( 1, "a vector" );
			fail_if( not is_vector( type_of( 0 ) ),
			         std::format( "Lanes needs a vector, not a {}", shown( 0 ) ) );
			return give( prog.types.get( "Int64" ) );
		}
		if( is_one_of(
		      name, { "reduce_add", "reduce_mul", "reduce_min", "reduce_max" } ) ) {
			count( 1, "a vector" );
			fail_if( not is_vector( type_of( 0 ) ) or is_mask( type_of( 0 ) ),
			         std::format( "{} needs a vector of numbers, not a {}",
			                      f.name,
			                      shown( 0 ) ) );
			return give( lane_type( type_of( 0 ) ) );
		}
		if( name == "min" or name == "max" ) {
			count( 2, "two values" );
			fail_if( not numbers( type_of( 0 ) ) or type_of( 0 ) != type_of( 1 ),
			         std::format(
			           "{} needs two numbers or two vectors of the same type, not {} "
			           "and {}.  Use as to give them one type",
			           f.name,
			           shown( 0 ),
			           shown( 1 ) ) );
			return give( type_of( 0 ) );
		}
		if( name.ends_with( "_checked" ) or name.ends_with( "_wrapped" ) or
		    name.ends_with( "_saturated" ) ) {
			if( is_one_of( name.substr( 0, 4 ),
			               { "add_", "sub_", "mul_", "div_", "rem_" } ) ) {
				count( 2, "two values" );
				fail_if( not numbers( type_of( 0 ) ) or
				           not lane_is_integer( type_of( 0 ) ) or
				           type_of( 0 ) != type_of( 1 ),
				         std::format( "{} needs two integers or two vectors of them of "
				                      "the same type, not {} and {}",
				                      f.name,
				                      shown( 0 ),
				                      shown( 1 ) ) );
				return give( type_of( 0 ) );
			}
		}
		if( is_one_of( name,
		               { "count_ones",
		                 "count_leading_zeros",
		                 "count_trailing_zeros",
		                 "reverse_bits",
		                 "swap_bytes",
		                 "as_unsigned",
		                 "as_signed" } ) ) {
			count( 1, "an integer" );
			auto const t = type_of( 0 );
			fail_if( not numbers( t ) or not lane_is_integer( t ),
			         std::format( "{} needs an integer or a vector of them, not a {}",
			                      f.name,
			                      shown( 0 ) ) );
			if( name.starts_with( "count_" ) ) {
				return give( is_vector( t ) ? t : prog.types.get( "Int64" ) );
			}
			if( name.starts_with( "as_" ) ) {
				auto const lane = std::format( "{}Int{}",
				                               name == "as_unsigned" ? "U" : "",
				                               get_type_info( lane_type( t ) ).bits );
				return give(
				  is_vector( t )
				    ? find_type(
				        std::format( "std.simd.{}x{}", lane, get_type_info( t ).lanes ),
				        0 )
				    : prog.types.get( lane ) );
			}
			return give( t );
		}
		if( is_one_of(
		      name,
		      { "rotate_left", "rotate_right", "shl_wrapped", "shr_wrapped" } ) ) {
			count( 2, "an integer and an Int64" );
			auto const t = type_of( 0 );
			fail_if( not numbers( t ) or not lane_is_integer( t ) or
			           not( type_of( 1 ) == prog.types.get( "Int64" ) or
			                ( is_vector( t ) and type_of( 1 ) == t ) ),
			         std::format( "{} needs an integer or a vector of them, and an "
			                      "Int64 or a vector of the same type, "
			                      "not {} and {}",
			                      f.name,
			                      shown( 0 ),
			                      shown( 1 ) ) );
			return give( type_of( 0 ) );
		}
		if( name == "keep_bits" ) {
			count( 2, "an integer and a mutable one" );
			auto const whole = [&]( TypePtr t ) {
				return numbers( t ) and lane_is_integer( t );
			};
			fail_if(
			  not whole( type_of( 0 ) ) or not whole( type_of( 1 ) ) or
			    not f.params[1]->is_mutable or
			    lanes_of( type_of( 0 ) ) != lanes_of( type_of( 1 ) ),
			  std::format( "{} needs an integer and a mutable one, not {} and {}",
				             f.name,
			               shown( 0 ),
			               shown( 1 ) ) );
			return give( nullptr );
		}
		if( name == "abs" ) {
			count( 1, "a value" );
			fail_if(
			  not numbers( type_of( 0 ) ) or
			    lane_kind( type_of( 0 ) ) == TypeKind::UnsignedInteger,
			  std::format(
			    "{} needs a signed integer or floating point number, or a vector "
			    "of them, not a {}",
			    f.name,
			    shown( 0 ) ) );
			return give( type_of( 0 ) );
		}
		if( name == "reciprocal_sqrt_estimate" ) {
			count( 1, "a value" );
			fail_if( not floats( type_of( 0 ) ) or
			           lane_type( type_of( 0 ) ) != prog.types.get( "Float32" ),
			         std::format( "{} needs a Float32 or a vector of them, not a {}",
			                      f.name,
			                      shown( 0 ) ) );
			return give( type_of( 0 ) );
		}
		if( is_one_of( name, { "sqrt", "floor", "ceil", "round" } ) ) {
			count( 1, "a value" );
			fail_if(
			  not floats( type_of( 0 ) ),
			  std::format(
			    "{} needs a floating point number or a vector of them, not a {}",
			    f.name,
			    shown( 0 ) ) );
			return give( type_of( 0 ) );
		}
		if( name.starts_with( "algebraic_" ) ) {
			count( 2, "two values" );
			fail_if( not floats( type_of( 0 ) ) or type_of( 1 ) != type_of( 0 ),
			         std::format( "{} needs two floating point numbers or vectors of "
			                      "the same type, not {} and {}",
			                      f.name,
			                      shown( 0 ),
			                      shown( 1 ) ) );
			return give( type_of( 0 ) );
		}
		if( name == "multiply_add" ) {
			count( 3, "three values" );
			fail_if( not floats( type_of( 0 ) ) or type_of( 1 ) != type_of( 0 ) or
			           type_of( 2 ) != type_of( 0 ),
			         std::format(
			           "{} needs three floating point numbers or vectors of the same "
			           "type, not {}, {} and {}",
			           f.name,
			           shown( 0 ),
			           shown( 1 ),
			           shown( 2 ) ) );
			return give( type_of( 0 ) );
		}
		if( name == "select" ) {
			count( 3, "a mask and two values" );
			auto const choice = type_of( 0 );
			auto const value = type_of( 1 );
			bool const lanes_match =
			  is_mask( choice ) and value and is_vector( value ) and
			  get_type_info( value ).lanes == get_type_info( choice ).lanes;
			bool const single = choice == prog.types.get( "Boolean" ) and value and
			                    not is_vector( value );
			fail_if(
			  not( lanes_match or single ) or type_of( 2 ) != value,
			  std::format(
			    "{} needs a mask and two vectors of the same type with as many "
			    "lanes, or a Boolean and two values of the same type, not {}, {} "
			    "and {}",
			    f.name,
			    shown( 0 ),
			    shown( 1 ),
			    shown( 2 ) ) );
			fail_if( is_object( value ),
			         std::format( "{} chooses between numbers and vectors, not "
			                      "{} values",
			                      f.name,
			                      shown( 1 ) ) );
			return give( value );
		}
		if( is_one_of( name, { "any", "all", "bits" } ) ) {
			count( 1, "a mask" );
			fail_if(
			  not is_mask( type_of( 0 ) ),
			  std::format(
			    "{} needs a mask, such as the result of comparing vectors, not a {}",
			    f.name,
			    shown( 0 ) ) );
			return give( prog.types.get( name == "bits" ? "UInt64" : "Boolean" ) );
		}
		if( name == "swizzle" ) {
			count( 2, "a byte vector and an index vector" );
			auto const table = type_of( 0 );
			auto const indices = type_of( 1 );
			auto const u8 = prog.types.get( "UInt8" );
			auto const i8 = prog.types.get( "Int8" );
			bool const table_ok =
			  table and is_vector( table ) and not is_mask( table ) and
			  ( lane_type( table ) == u8 or lane_type( table ) == i8 );
			bool const indices_ok =
			  indices and is_vector( indices ) and not is_mask( indices ) and
			  lane_type( indices ) == u8 and table_ok and
			  get_type_info( indices ).lanes == get_type_info( table ).lanes;
			fail_if(
			  not( table_ok and indices_ok ),
			  std::format(
			    "{} needs a UInt8 or Int8 vector and a UInt8 vector with as many "
			    "lanes, not a {} and a {}",
			    f.name,
			    shown( 0 ),
			    shown( 1 ) ) );
			return give( table );
		}
		if( name == "lookup16" ) {
			count( 2, "a 16-byte table vector and an index vector" );
			auto const table = type_of( 0 );
			auto const indices = type_of( 1 );
			auto const u8 = prog.types.get( "UInt8" );
			auto const i8 = prog.types.get( "Int8" );
			bool const table_ok =
			  table and is_vector( table ) and not is_mask( table ) and
			  ( lane_type( table ) == u8 or lane_type( table ) == i8 ) and
			  get_type_info( table ).lanes == 16U;
			bool const indices_ok = indices and is_vector( indices ) and
			                        not is_mask( indices ) and
			                        lane_type( indices ) == u8 and
			                        ( get_type_info( indices ).lanes == 16U or
			                          get_type_info( indices ).lanes == 32U or
			                          get_type_info( indices ).lanes == 64U );
			fail_if(
			  not( table_ok and indices_ok ),
			  std::format(
			    "{} needs a 16-byte UInt8/Int8 table and a UInt8x16, UInt8x32 or "
			    "UInt8x64 index vector, not a {} and a {}",
			    f.name,
			    shown( 0 ),
			    shown( 1 ) ) );
			auto const out_lanes = get_type_info( indices ).lanes;
			auto const out_name =
			  std::format( "std.simd.{}x{}",
			               lane_type( table ) == u8 ? "UInt8" : "Int8",
			               out_lanes );
			return give( prog.types.get( out_name ) );
		}
		if( name == "is_zero" ) {
			count( 1, "an integer vector" );
			auto const v = type_of( 0 );
			fail_if( not v or not is_vector( v ) or is_mask( v ) or
			           not lane_is_integer( v ),
			         std::format(
			           "{} needs an integer vector, not a {}", f.name, shown( 0 ) ) );
			return give( prog.types.get( "Boolean" ) );
		}
		if( name == "from_bits" ) {
			count( 1, "a UInt64 bitmask" );
			auto const mask = f.checked_result_type;
			fail_if( not mask or not is_mask( mask ),
			         std::format( "{} needs a mask vector type, not {}",
			                      f.name,
			                      type_name( mask ) ) );
			fail_if(
			  type_of( 0 ) != prog.types.get( "UInt64" ),
			  std::format( "{} needs a UInt64, not a {}", f.name, shown( 0 ) ) );
			return give( mask );
		}
		if( name == "pack_bits" ) {
			auto const n = f.params.size( );
			fail_if( n != 2 and n != 4,
			         std::format( "{} needs 2 or 4 masks", f.name ) );
			unsigned const expected_lanes = n == 2 ? 32U : 16U;
			for( std::size_t i = 0; i < n; ++i ) {
				auto const m = type_of( i );
				fail_if(
				  not m or not is_mask( m ) or
				    get_type_info( m ).lanes != expected_lanes,
				  std::format( "{} with {} arguments needs Booleanx{} masks, not a {}",
				               f.name,
				               n,
				               expected_lanes,
				               shown( i ) ) );
			}
			return give( prog.types.get( "UInt64" ) );
		}
		if( name == "mul_high" ) {
			count( 2, "two integer vectors" );
			auto const a = type_of( 0 );
			auto const b = type_of( 1 );
			fail_if( not a or a != b or not is_vector( a ) or is_mask( a ) or
			           not lane_is_integer( a ) or
			           get_type_info( lane_type( a ) ).bits > 32U,
			         std::format( "{} needs two integer vectors of the same type "
			                      "with 8-, 16- or 32-bit "
			                      "lanes, not a {} and a {}",
			                      f.name,
			                      shown( 0 ),
			                      shown( 1 ) ) );
			return give( a );
		}
		if( name == "mul_add_pairs" ) {
			count( 2, "two 128-bit integer vectors" );
			auto const v = type_of( 0 );
			auto const w = type_of( 1 );
			fail_if(
			  not v or v != w,
			  std::format( "{} needs two vectors of the same type, not a {} and a {}",
			               f.name,
			               shown( 0 ),
			               shown( 1 ) ) );
			if( v == prog.types.get( "std.simd.UInt8x16" ) ) {
				return give( prog.types.get( "std.simd.UInt16x8" ) );
			}
			if( v == prog.types.get( "std.simd.UInt16x8" ) ) {
				return give( prog.types.get( "std.simd.UInt32x4" ) );
			}
			if( v == prog.types.get( "std.simd.Int16x8" ) ) {
				return give( prog.types.get( "std.simd.Int32x4" ) );
			}
			fail( std::format( "{} supports UInt8x16, UInt16x8 and Int16x8, not {}",
			                   f.name,
			                   shown( 0 ) ) );
		}
		if( name == "pack_saturated" ) {
			count( 2, "two 128-bit integer vectors" );
			auto const a = type_of( 0 );
			auto const b = type_of( 1 );
			fail_if(
			  not a or a != b,
			  std::format( "{} needs two vectors of the same type, not a {} and a {}",
			               f.name,
			               shown( 0 ),
			               shown( 1 ) ) );
			if( a == prog.types.get( "std.simd.UInt32x4" ) ) {
				return give( prog.types.get( "std.simd.UInt16x8" ) );
			}
			if( a == prog.types.get( "std.simd.UInt16x8" ) ) {
				return give( prog.types.get( "std.simd.UInt8x16" ) );
			}
			if( a == prog.types.get( "std.simd.Int32x4" ) ) {
				return give( prog.types.get( "std.simd.Int16x8" ) );
			}
			if( a == prog.types.get( "std.simd.Int16x8" ) ) {
				return give( prog.types.get( "std.simd.Int8x16" ) );
			}
			fail( std::format(
			  "{} supports UInt32x4, UInt16x8, Int32x4 and Int16x8, not {}",
			  f.name,
			  shown( 0 ) ) );
		}
		if( name == "store" ) {
			count( 3, "a vector, an array or MutableView, and an index" );
			auto const value = type_of( 0 );
			auto const into = type_of( 1 );
			auto const elem = lane_source_element( into, true );
			auto const lane =
			  value and is_vector( value ) ? lane_type( value ) : nullptr;
			bool const bytes = lane == prog.types.get( "UInt8" );
			bool const holds_bytes =
			  elem and ( get_type_info( elem ).kind == TypeKind::Char8 or
			             get_type_info( elem ).kind == TypeKind::Byte );
			auto const *ci = class_of( into );
			bool const is_mv = ci and ci->is_mutable_view and ci->is_contiguous_view;
			fail_if( not value or not is_vector( value ) or is_mask( value ) or
			           not elem or
			           ( elem != lane and not( bytes and holds_bytes ) ) or
			           ( not is_mv and not f.params[1]->is_mutable ),
			         std::format( "{} needs a vector of numbers and a mutable array "
			                      "or MutableView of its "
			                      "lanes' type{}, not a {} and a {}",
			                      f.name,
			                      bytes ? " (or Char8/Byte)" : "",
			                      shown( 0 ),
			                      shown( 1 ) ) );
			fail_if( type_of( 2 ) != prog.types.get( "Int64" ),
			         std::format( "The index of {} needs an Int64, not a {}",
			                      f.name,
			                      shown( 2 ) ) );
			return give( nullptr );
		}
		if( name == "load_partial" ) {
			count( 3, "a source, an index and a count" );
			auto const vec = f.checked_result_type;
			fail_if( not vec or not is_vector( vec ) or is_mask( vec ),
			         std::format( "{} needs a numeric vector type, not {}",
			                      f.name,
			                      type_name( vec ) ) );
			auto const src = type_of( 0 );
			auto const elem = lane_source_element( src, false );
			auto const lane = lane_type( vec );
			bool const bytes = lane == prog.types.get( "UInt8" );
			bool const holds_bytes =
			  elem and ( get_type_info( elem ).kind == TypeKind::Char8 or
			             get_type_info( elem ).kind == TypeKind::Byte );
			fail_if( not elem or ( elem != lane and not( bytes and holds_bytes ) ),
			         std::format(
			           "{} needs a 1-D array or contiguous view of {}{}, not a {}",
			           f.name,
			           type_name( lane ),
			           bytes ? ", Char8 or Byte" : "",
			           shown( 0 ) ) );
			fail_if( type_of( 1 ) != prog.types.get( "Int64" ) or
			           type_of( 2 ) != prog.types.get( "Int64" ),
			         std::format( "{} needs Int64 index and count", f.name ) );
			return give( vec );
		}
		if( name == "load_low" ) {
			count( 2, "a source and an index" );
			auto const vec = f.checked_result_type;
			fail_if( not vec or not is_vector( vec ) or is_mask( vec ),
			         std::format( "{} needs a 128-bit numeric vector type, not {}",
			                      f.name,
			                      type_name( vec ) ) );
			auto const info = get_type_info( vec );
			auto const lane_bits = get_type_info( lane_type( vec ) ).bits;
			fail_if( info.lanes * lane_bits != 128U or info.lanes < 2U,
			         std::format(
			           "{} needs a 128-bit vector type with at least 2 lanes, not {}",
			           f.name,
			           type_name( vec ) ) );
			auto const src = type_of( 0 );
			auto const elem = lane_source_element( src, false );
			auto const lane = lane_type( vec );
			bool const bytes = lane == prog.types.get( "UInt8" );
			bool const holds_bytes =
			  elem and ( get_type_info( elem ).kind == TypeKind::Char8 or
			             get_type_info( elem ).kind == TypeKind::Byte );
			fail_if( not elem or ( elem != lane and not( bytes and holds_bytes ) ),
			         std::format(
			           "{} needs a 1-D array or contiguous view of {}{}, not a {}",
			           f.name,
			           type_name( lane ),
			           bytes ? ", Char8 or Byte" : "",
			           shown( 0 ) ) );
			fail_if( type_of( 1 ) != prog.types.get( "Int64" ),
			         std::format( "The index of {} needs an Int64, not a {}",
			                      f.name,
			                      shown( 1 ) ) );
			return give( vec );
		}
		return false;
	}
	/// The intrinsics the compiler provides, and their signatures
	void checker::check_intrinsic( ASTNodeStatementFunctionUser &f ) {
		auto const &name = f.intrinsic;
		auto const describe = std::format( "intrinsic \"{}\" of {}", name, f.name );
		if( name == "trap_index" or name == "trap_start" ) {
			auto const int64 = prog.types.get( "Int64" );
			fail_if( f.params.size( ) != 2 or f.params[0]->checked_type != int64 or
			           f.params[1]->checked_type != int64 or
			           f.params[0]->is_mutable or f.params[1]->is_mutable or
			           f.checked_result_type,
			         describe + " takes two Int64s and has no result" );
			return;
		}
		if( name == "trap" ) {
			bool const has_message = f.params.size( ) == 1 and
			                         f.params[0]->checked_type == prog.string_type and
			                         not f.params[0]->is_mutable;
			fail_if( not( f.params.empty( ) or has_message ) or f.checked_result_type,
			         describe +
			           " takes nothing or a message, a String, and has no result" );
			return;
		}
		if( name == "assert" or name == "ensure" ) {
			auto const boolean = prog.types.get( "Boolean" );
			bool const one = f.params.size( ) == 1 and
			                 f.params[0]->checked_type == boolean and
			                 not f.params[0]->is_mutable;
			bool const two = f.params.size( ) == 2 and
			                 f.params[0]->checked_type == boolean and
			                 not f.params[0]->is_mutable and
			                 f.params[1]->checked_type == prog.string_type and
			                 not f.params[1]->is_mutable;
			fail_if( not( one or two ) or f.checked_result_type,
			         describe +
			           " takes a Boolean and an optional String message, and has no "
			           "result" );
			return;
		}
		if( name == "copy_from_handle" ) {
			fail_if(
			  f.params.size( ) != 3 or not is_handle( f.params[0]->checked_type ) or
			    f.params[1]->checked_type != prog.types.get( "Int64" ) or
			    not f.params[2]->is_mutable or
			    not is_array( f.params[2]->checked_type ) or
			    not is_c_value(
			      prog.types.element_of( f.params[2]->checked_type ) ) or
			    f.checked_result_type,
			  std::format(
			    "{} takes a Handle, an Int64 and a mutable array of numbers, "
			    "Booleans, Char8s, Bytes, Handles or layout c classes, and has no "
			    "result.  It was given a {}",
			    describe,
			    type_name( f.params[2]->checked_type ) ) );
			return;
		}
		if( name == "copy_to_handle" ) {
			auto const t =
			  f.params.size( ) == 2 ? f.params[0]->checked_type : nullptr;
			fail_if( not t or not( is_array( t ) or is_fixed_array( t ) ) or
			           not is_c_value( prog.types.element_of( t ) ) or
			           not is_handle( f.params[1]->checked_type ) or
			           f.checked_result_type,
			         std::format(
			           "{} takes an array of numbers, Booleans, Char8s, Bytes, "
			           "Handles or layout c "
			           "classes and a Handle, and has no result.  It was given a {}",
			           describe,
			           type_name( t ) ) );
			return;
		}
		if( name == "bit_cast" or name == "read_as" or name == "write_as" ) {
			auto const need_plain = [&]( TypePtr t ) {
				fail_if( not t, describe + " needs a type" );
				auto const why = not_plain( t );
				fail_if(
				  not why.empty( ),
				  std::format( "{} needs types that are only their bits, not {}, as {}",
				               f.name,
				               type_name( t ),
				               why ) );
			};
			auto const is_bytes = [&]( std::size_t n ) {
				auto const t =
				  n < f.params.size( ) ? f.params[n]->checked_type : nullptr;
				return t and is_array( t ) and t->rank == 1 and
				       get_type_info( prog.types.element_of( t ) ).kind ==
				         TypeKind::Byte;
			};
			auto const int64 = prog.types.get( "Int64" );
			bool const fits =
			  name == "bit_cast" ? f.params.size( ) == 1 and f.checked_result_type
			  : name == "read_as"
			    ? f.params.size( ) == 2 and is_bytes( 0 ) and
			        f.params[1]->checked_type == int64 and f.checked_result_type
			    : f.params.size( ) == 3 and is_bytes( 1 ) and
			        f.params[1]->is_mutable and f.params[2]->checked_type == int64 and
			        not f.checked_result_type;
			fail_if( not fits, describe + " has another signature in the prelude" );
			if( name != "read_as" ) {
				need_plain( f.params[0]->checked_type );
			}
			if( name != "write_as" ) {
				need_plain( f.checked_result_type );
			}
			return;
		}
		if( name == "handle_store" ) {
			auto const t =
			  f.params.size( ) == 2 ? f.params[1]->checked_type : nullptr;
			fail_if(
			  not t or
			    not( is_c_value( t ) or ( is_vector( t ) and not is_mask( t ) ) ) or
			    not is_handle( f.params[0]->checked_type ) or f.checked_result_type,
			  std::format(
			    "{} takes a Handle, and a number, Boolean, Char8, Byte, Handle, "
			    "numeric "
			    "vector or layout c object, and has no result.  It was given a {}",
			    describe,
			    type_name( t ) ) );
			return;
		}
		if( name == "array_handle" ) {
			auto const t =
			  f.params.size( ) == 1 ? f.params[0]->checked_type : nullptr;
			fail_if( not t or not( is_array( t ) or is_fixed_array( t ) ) or
			           not is_c_value( prog.types.element_of( t ) ) or
			           not is_handle( f.checked_result_type ),
			         std::format( "{} takes an array of numbers, Booleans, Char8s, "
			                      "Bytes, Handles or layout c "
			                      "classes, and gives a Handle.  It was given a {}",
			                      describe,
			                      type_name( t ) ) );
			return;
		}
		if( name == "array_buffer_alignment" ) {
			fail_if( not ast::is_system( f.file ) or f.params.size( ) != 1 or
			           not is_array( f.params[0]->checked_type ) or
			           f.checked_result_type != prog.types.get( "Int64" ),
			         "Buffer alignment requires a dynamic array and is only "
			         "supported by std.refl.alignof" );
			return;
		}
		if( name == "borrow_units" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for the prelude" );
			return;
		}
		if( name == "handle_offset" ) {
			fail_if( f.params.size( ) != 2 or
			           not is_handle( f.params[0]->checked_type ) or
			           f.params[1]->checked_type != prog.types.get( "Int64" ) or
			           not is_handle( f.checked_result_type ),
			         describe + " takes a Handle and an Int64, and gives a Handle" );
			return;
		}
		if( name == "likely" or name == "unlikely" ) {
			auto const boolean = prog.types.get( "Boolean" );
			fail_if( not ast::is_system( f.file ) or f.params.size( ) != 1 or
			           f.params[0]->checked_type != boolean or
			           f.checked_result_type != boolean,
			         describe + " takes a Boolean and gives a Boolean" );
			return;
		}
		if( name == "failed_invariant" or name == "invariant_check" or
		    name == "invariant_message" or name == "invariant_argument" ) {
			fail_if( not ast::is_system( f.file ) or f.params.empty( ),
			         describe + " is for std.refl.check_class_invariants" );
			return;
		}
		if( name == "do_not_optimize" ) {
			fail_if( not ast::is_system( f.file ) or f.params.size( ) != 1 or
			           f.checked_result_type,
			         describe + " takes one value and has no result" );
			return;
		}
		if( name == "is_null" ) {
			fail_if( f.params.size( ) != 1 or
			           not is_handle( f.params[0]->checked_type ) or
			           f.checked_result_type != prog.types.get( "Boolean" ),
			         describe + " takes a Handle and gives a Boolean" );
			return;
		}
		auto const int64 = prog.types.get( "Int64" );
		if( name == "syscall" ) {
			fail_if( f.params.size( ) != 7 or
			           not std::all_of( f.params.begin( ),
			                            f.params.end( ),
			                            [&]( auto const &p ) {
				                            return p->checked_type == int64 and
				                                   not p->is_mutable;
			                            } ) or
			           f.checked_result_type != int64,
			         describe + " takes seven Int64s and gives an Int64" );
			return;
		}
		if( name == "will_write_promise" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for the prelude" );
			auto const t = f.params[0]->checked_type;
			auto const element = is_array( t ) ? prog.types.element_of( t ) : nullptr;
			fail_if( not element or t->rank != 1 or
			           not( is_numeric( element ) or is_boolean( element ) or
			                element == prog.types.get( "Byte" ) or
			                element == prog.types.get( "Char8" ) ),
			         "std.optimization.will_write_promise needs a one-dimensional "
			         "array of numbers, Booleans, Bytes or Char8s" );
			return;
		}
		if( name == "array_address" ) {
			fail_if(
			  f.params.size( ) != 1 or not f.params[0]->is_mutable or
			    not is_array( f.params[0]->checked_type ) or
			    not is_c_value(
			      prog.types.element_of( f.params[0]->checked_type ) ) or
			    f.checked_result_type != int64,
			  std::format(
			    "{} takes a mutable array of numbers, Booleans, Char8s, Bytes, "
			    "Handles or layout c classes, and gives an Int64.  It was given "
			    "a {}",
			    describe,
			    type_name( f.params[0]->checked_type ) ) );
			return;
		}
		if( name == "asm" ) {
			// An ASM statement's operands go in registers
			for( auto const &p : f.params ) {
				auto const t = p->checked_type;
				fail_if(
				  not t or not is_c_value( t ) or class_of( t ) or is_array( t ) or
				    is_fixed_array( t ),
				  std::format( "An asm operand is a number, Boolean, Char8, Byte or "
					             "Handle, not a {}",
				               type_name( t ) ) );
			}
			return;
		}
		if( name == "is_program" ) {
			fail_if( not f.params.empty( ) or
			           f.checked_result_type != prog.types.get( "Boolean" ),
			         describe + " takes nothing and gives a Boolean" );
			return;
		}
		if( name == "call_task_entry" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			fail_if( f.params.size( ) != 3 or
			           not is_handle( f.params[0]->checked_type ) or
			           not is_handle( f.params[1]->checked_type ) or
			           f.params[2]->checked_type != prog.types.get( "Int32" ) or
			           f.checked_result_type,
			         describe + " takes two Handles and an Int32" );
			return;
		}
		if( name == "handle_address" ) {
			fail_if( f.params.size( ) != 1 or
			           not is_handle( f.params[0]->checked_type ) or
			           f.checked_result_type != int64,
			         describe + " takes a Handle and gives an Int64" );
			return;
		}
		if( name == "address_handle" ) {
			fail_if( f.params.size( ) != 1 or f.params[0]->checked_type != int64 or
			           not is_handle( f.checked_result_type ),
			         describe + " takes an Int64 and gives a Handle" );
			return;
		}
		if( name == "take_value" ) {
			auto const *ci =
			  f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not ci or not ci->maybe or not f.params[0]->is_mutable or
			           f.checked_result_type,
			         describe +
			           " takes a mutable __Maybe, and its result is the value" );
			f.checked_result_type = ci->maybe->checked_type;
			return;
		}
		if( name == "has_boxed" ) {
			auto const *ci =
			  f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not ci or not ci->is_boxed or
			           f.checked_result_type != prog.types.get( "Boolean" ),
			         describe + " takes a __Boxed, and gives a Boolean" );
			return;
		}
		if( name == "view_at" ) {
			auto const *ci =
			  f.params.size( ) == 2 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not ci or not ci->is_view or
			           f.params[1]->checked_type != int64 or f.checked_result_type,
			         describe + " takes a View and an Int64" );
			f.checked_result_type = ci->view_element_type;
			return;
		}
		if( name == "view_set" ) {
			auto const *ci =
			  f.params.size( ) == 3 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not ci or not ci->is_mutable_view or
			           f.params[1]->checked_type != int64 or
			           f.params[2]->checked_type != ci->view_element_type or
			           f.checked_result_type,
			         describe + " takes a MutableView, an Int64, and an element" );
			return;
		}
		if( name == "array_own_handle" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			auto const t =
			  f.params.size( ) == 1 ? f.params[0]->checked_type : nullptr;
			fail_if( not t or not is_array( t ) or not f.params[0]->is_mutable or
			           not is_handle( f.checked_result_type ),
			         describe + " takes a mutable array and gives a Handle" );
			return;
		}
		if( name == "make_mutable_view" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			auto const *vci = class_of( f.checked_result_type );
			fail_if( not vci or not vci->is_mutable_view or
			           not vci->is_contiguous_view or f.params.size( ) != 3 or
			           not is_handle( f.params[0]->checked_type ) or
			           f.params[1]->checked_type != int64 or
			           f.params[2]->checked_type != int64,
			         describe +
			           " takes a Handle and two Int64s, and gives a contiguous "
			           "std.MutableView" );
			return;
		}
		if( name == "sys_mutable_view" or name == "sys_readonly_view" ) {
			auto const *vci = class_of( f.checked_result_type );
			bool const want_mutable = name == "sys_mutable_view";
			fail_if(
			  not vci or not vci->is_view or not vci->is_contiguous_view or
			    vci->is_mutable_view != want_mutable or f.params.size( ) != 2 or
			    not is_handle( f.params[0]->checked_type ) or
			    f.params[1]->checked_type != int64,
			  describe +
			    " takes a type, a Handle and an Int64, and gives a contiguous " +
			    ( want_mutable ? "std.MutableView" : "std.View" ) );
			auto const elem_t = vci->view_element_type;
			// The standard library's __BorrowAt reads a value of any type that it
			// put there, see __MoveToHandle
			auto const borrows = not want_mutable and f.name == "__BorrowAt" and
			                     ast::is_system( f.file );
			fail_if( not elem_t or
			           not( borrows or is_c_value( elem_t ) or is_numeric( elem_t ) or
			                ( is_vector( elem_t ) and not is_mask( elem_t ) ) ),
			         std::format( "{} needs a plain element type, not {}",
			                      describe,
			                      type_name( elem_t ) ) );
			return;
		}
		if( name == "view_advance" ) {
			auto const *ci =
			  f.params.size( ) == 2 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not ci or not ci->is_view or not f.params[0]->is_mutable or
			           f.params[1]->checked_type != int64 or f.checked_result_type,
			         describe + " takes a mutable View and an Int64" );
			return;
		}
		if( name == "task_layout" or name == "task_move_in" ) {
			bool const lays_out = name == "task_layout";
			auto const *held_class =
			  not f.params.empty( ) ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not held_class or not held_class->maybe or
			           not f.params[0]->is_mutable,
			         describe + " needs a mutable __Maybe that has a callable" );
			if( lays_out ) {
				fail_if( f.params.size( ) != 3 or not f.params[1]->is_mutable or
				           f.params[1]->checked_type != int64 or
				           not f.params[2]->is_mutable or
				           f.params[2]->checked_type != int64 or
				           not is_handle( f.checked_result_type ),
				         describe +
				           " takes a mutable __Maybe and two mutable Int64s, and gives "
				           "a Handle" );
			} else {
				fail_if( f.params.size( ) != 2 or
				           not is_handle( f.params[1]->checked_type ) or
				           f.checked_result_type,
				         describe + " takes a mutable __Maybe and a Handle" );
			}
			auto const *adapter = task_adapter( held_class->maybe->checked_type );
			fail_if( not adapter->checked_result_type,
			         describe + " needs a callable with a result" );
			f.params[0]->callback_adapter = adapter;
			return;
		}
		if( name.starts_with( "channel_" ) ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			auto const is_layout = name == "channel_layout";
			fail_if( not is_layout and name != "channel_offer" and
			           name != "channel_offered" and name != "channel_slot" and
			           name != "channel_received",
			         describe + " is not an intrinsic" );
			auto const *held_class =
			  not f.params.empty( ) ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not held_class or not held_class->maybe or
			           not f.params[0]->is_mutable,
			         describe + " needs a mutable __Maybe" );
			auto const mutable_handle = [&]( std::size_t n ) {
				return f.params.size( ) > n and f.params[n]->is_mutable and
				       is_handle( f.params[n]->checked_type );
			};
			if( is_layout ) {
				fail_if( f.params.size( ) != 3 or not f.params[1]->is_mutable or
				           f.params[1]->checked_type != int64 or
				           not f.params[2]->is_mutable or
				           f.params[2]->checked_type != int64 or f.checked_result_type,
				         describe + " takes a mutable __Maybe and two mutable Int64s" );
			} else if( name == "channel_offer" or name == "channel_slot" ) {
				fail_if( f.params.size( ) != 2 or not mutable_handle( 1 ) or
				           not is_handle( f.checked_result_type ),
				         describe +
				           " takes a mutable __Maybe and a mutable Handle, and gives a "
				           "Handle" );
			} else {
				fail_if( f.params.size( ) != 3 or not mutable_handle( 1 ) or
				           f.params[2]->checked_type != prog.types.get( "Boolean" ) or
				           f.checked_result_type,
				         describe +
				           " takes a mutable __Maybe, a mutable Handle and a Boolean" );
			}
			return;
		}
		if( name.starts_with( "isolated_" ) ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is for the std libraries" );
			if( name == "isolated_run" ) {
				fail_if( f.params.size( ) != 1 or f.params[0]->checked_type != int64 or
				           f.checked_result_type,
				         describe + " takes an Int64" );
				return;
			}
			fail_if( f.params.empty( ) or not class_of( f.params[0]->checked_type ),
			         describe + " needs a function" );
			if( name == "isolated_target" ) {
				check_isolated_target( f.params[0]->checked_type );
				return;
			}
			auto const *adapter = task_adapter( f.params[0]->checked_type );
			f.params[0]->callback_adapter = adapter;
			if( std::none_of(
			      prog.isolated.begin( ), prog.isolated.end( ), [&]( auto const &e ) {
				      return e.adapter == adapter;
			      } ) ) {
				prog.isolated.push_back( { adapter, { } } );
			}
			if( not prog.isolated_start ) {
				auto &start = library_function( "std.process.__StartIsolated" );
				ensure_checked( start );
				prog.isolated_start = &start;
			}
			return;
		}
		if( name == "task_take" ) {
			auto const *task =
			  f.params.size( ) == 2 ? class_of( f.params[0]->checked_type ) : nullptr;
			fail_if( not task or task->decl->type_bindings.size( ) != 1 or
			           not f.params[0]->is_mutable or
			           not is_handle( f.params[1]->checked_type ) or
			           f.checked_result_type,
			         describe +
			           " takes a mutable Task and the block of its finished task, "
			           "and its result is the task's" );
			f.checked_result_type = task->decl->type_bindings[0].second;
			return;
		}
		if( name == "swap" ) {
			fail_if(
			  f.params.size( ) != 2 or not f.params[0]->is_mutable or
			    not f.params[1]->is_mutable or
			    f.params[0]->checked_type != f.params[1]->checked_type or
			    f.checked_result_type,
			  describe +
			    " takes two mutable values of the same type and has no result" );
			return;
		}
		if( name == "negate" ) {
			fail_if( f.params.size( ) != 1 or not f.params[0]->is_mutable or
			           not( is_integer( f.params[0]->checked_type ) or
			                is_float( f.params[0]->checked_type ) ) or
			           f.checked_result_type,
			         std::format(
			           "{} takes one mutable integer or float and has no result.  It "
			           "was given a {}",
			           describe,
			           type_name( f.params[0]->checked_type ) ) );
			return;
		}
		if( is_one_of( name,
		               { "add_overflows",
		                 "sub_overflows",
		                 "mul_overflows",
		                 "div_overflows" } ) ) {
			fail_if( f.params.size( ) != 2 or
			           f.params[0]->checked_type != f.params[1]->checked_type or
			           not is_integer( f.params[0]->checked_type ) or
			           f.checked_result_type != prog.types.get( "Boolean" ),
			         describe +
			           " takes two integers of the same type and gives a "
			           "Boolean" );
			return;
		}
		// The utf8proc functions and output, for the prelude
		auto const signature = [&]( std::vector<std::string_view> const &params,
		                            std::string_view result ) {
			auto matches = f.params.size( ) == params.size( );
			for( std::size_t n = 0; matches and n < params.size( ); ++n ) {
				auto const &p = *f.params[n];
				auto const mutable_param = params[n].ends_with( " mutable" );
				auto type = params[n].substr( 0, params[n].find( ' ' ) );
				auto const rank = type.ends_with( "[]" ) ? 1U : 0U;
				type = type.substr( 0, type.size( ) - 2U * rank );
				if( type == "String" ) {
					type = "std.String";
				}
				matches = p.checked_type == prog.types.get( type, rank ) and
				          p.is_mutable == mutable_param;
			}
			auto const want =
			  result.empty( ) ? nullptr
			  : result.ends_with( "[]" )
			    ? prog.types.get( result.substr( 0, result.size( ) - 2 ), 1 )
			    : prog.types.get( result );
			auto text = std::string( "( " );
			for( std::size_t n = 0; n < params.size( ); ++n ) {
				text += ( n ? ", " : "" ) + std::string( params[n] );
			}
			text += " )";
			if( not result.empty( ) ) {
				text += " as " + std::string( result );
			}
			fail_if( not matches or f.checked_result_type != want,
			         std::format( "{} has the signature {}", describe, text ) );
		};
		if( name == "utf8proc_iterate" ) {
			return signature( { "Char8[]", "Int64", "CodePoint mutable" }, "Int64" );
		}
		if( name == "utf8proc_grapheme_break_stateful" ) {
			return signature( { "CodePoint", "CodePoint", "Int32 mutable" },
			                  "Boolean" );
		}
		if( name == "write_line" or name == "write_units" ) {
			return signature( { "Int32", "Char8[]" }, "Boolean" );
		}
		if( name == "compile_error" ) {
			return signature( { "String" }, "" );
		}
		if( name == "utf8proc_NFC" ) {
			return signature( { "Char8[]" }, "Char8[]" );
		}
		if( name == "utf8proc_encode_char" ) {
			return signature( { "CodePoint", "Char8[] mutable" }, "" );
		}
		if( name.starts_with( "llvm." ) ) {
			// LLVM checks the name and signature when it is called
			auto allowed = [&]( TypePtr t ) {
				return t and ( is_numeric( t ) or is_boolean( t ) or is_handle( t ) or
				               is_vector( t ) );
			};
			for( auto const &param : f.params ) {
				fail_if( param->is_mutable or not allowed( param->checked_type ),
				         std::format(
				           "{}: the parameter {} is a {}{}.  An LLVM intrinsic takes "
				           "numbers, Booleans, vectors and Handles",
				           describe,
				           param->name,
				           param->is_mutable ? "mutable " : "",
				           type_name( param->checked_type ) ) );
			}
			fail_if(
			  f.checked_result_type and not allowed( f.checked_result_type ),
			  std::format(
			    "{} gives a {}.  An LLVM intrinsic gives a number, a Boolean, a "
			    "vector or a Handle",
			    describe,
			    type_name( f.checked_result_type ) ) );
			return;
		}
		if( name == "move_to_handle" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			fail_if( f.params.size( ) != 2 or
			           not is_handle( f.params[0]->checked_type ) or
			           f.params[1]->is_mutable or f.checked_result_type,
			         describe + " takes a Handle and a value" );
			return;
		}
		if( name == "move_from_handle" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			fail_if( f.params.size( ) != 1 or
			           not is_handle( f.params[0]->checked_type ) or
			           not f.checked_result_type,
			         describe +
			           " takes a type and a Handle, and gives a value of the type" );
			return;
		}
		if( name == "global_slot" or name == "tls_slot" ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			fail_if( not f.params.empty( ) or not f.checked_result_type or
			           not is_handle( f.checked_result_type ),
			         describe + " takes nothing and gives a Handle" );
			return;
		}
		if( name.starts_with( "atomic_" ) ) {
			fail_if( not ast::is_system( f.file ),
			         describe + " is only for standard libraries" );
			// The value's type is that of what is stored, or of the variable
			auto const at = name.ends_with( "_at" );
			auto const op =
			  std::string_view( name ).substr( 7, name.size( ) - 7 - ( at ? 3 : 0 ) );
			auto const is_load = op == "load";
			auto const is_exchange = op.starts_with( "compare_exchange" );
			auto const is_fetch = op.starts_with( "fetch_" );
			fail_if( not is_load and not is_exchange and not is_fetch and
			           op != "store" and op != "exchange",
			         describe + " is not an intrinsic" );
			auto const count = is_load ? 2UL : is_exchange ? 5UL : 3UL;
			fail_if( f.params.size( ) != count or
			           ( at and not is_handle( f.params[0]->checked_type ) ) or
			           ( not at and not f.params[0]->is_mutable ),
			         describe + " has another signature in the prelude" );
			auto const value =
			  is_load ? ( at ? f.checked_result_type : f.params[0]->checked_type )
			          : f.params[1]->checked_type;
			auto const is_word =
			  value and
			  ( is_handle( value ) or
			    ( is_integer( value ) and get_type_info( value ).bits <= 64U ) );
			fail_if( not is_word or ( is_fetch and is_handle( value ) ),
			         std::format( "{} needs an integer of up to 64 bits{}, not a {}",
			                      describe,
			                      is_fetch ? "" : " or a Handle",
			                      type_name( value ) ) );
			fail_if( ( not at and f.params[0]->checked_type != value ) or
			           ( is_exchange and ( not f.params[1]->is_mutable or
			                               f.params[2]->checked_type != value ) ),
			         std::format( "{} needs values of one type", describe ) );
			// Code generation reads an order by its place in its ENUM
			auto const is_order = [&]( std::size_t n, std::string_view wanted ) {
				return type_name( f.params[n]->checked_type ) == wanted;
			};
			auto const orders_fit =
			  is_exchange
			    ? is_order( 3, "__MemoryOrder" ) and is_order( 4, "__LoadOrder" )
			    : is_order( count - 1,
			                is_load         ? "__LoadOrder"
			                : op == "store" ? "__StoreOrder"
			                                : "__MemoryOrder" );
			fail_if( not orders_fit,
			         describe + " has another signature in the prelude" );
			if( is_exchange ) {
				fail_if( f.checked_result_type != prog.types.get( "Boolean" ),
				         describe + " gives a Boolean" );
			} else if( op == "store" ) {
				fail_if( f.checked_result_type, describe + " has no result" );
			} else {
				f.checked_result_type = value;
			}
			return;
		}
		if( name == "target_has" ) {
			// Calls are worked out when compiling
			return;
		}
		if( name == "shuffle" ) {
			// Calls are checked and made by check_shuffle, as the lanes are
			// constants
			return;
		}
		if( name == "compile_read_file" ) {
			// Calls are checked and made by check_compile_read_file
			return;
		}
		if( check_vector_intrinsic( f, describe ) ) {
			return;
		}
		fail( std::format( "Unknown {}", describe ) );
	}
	/// The types that are the same in C, and that any value C gives is valid
	/// for.  A CodePoint or an ENUM is not, as not every number is one
	bool checker::is_foreign_value( TypePtr t ) {
		auto const info = get_type_info( t );
		switch( info.kind ) {
		case TypeKind::Boolean:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Char8:
			return true;
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
			return info.bits <= 64U;
		case TypeKind::Handle:
			return true;
		case TypeKind::CodePoint:
		case TypeKind::Enum:
		case TypeKind::Array:
		case TypeKind::FixedArray:
		case TypeKind::Class:
		case TypeKind::Any:
		// C's rules for vectors, such as __m128, differ by target
		case TypeKind::Vector:
			return false;
		}
		return false;
	}
	/// A value that is the same in C: a foreign value, or a class with
	/// LAYOUT C, which has the same memory as a C struct
	bool checker::is_c_value( TypePtr t ) {
		if( is_foreign_value( t ) ) {
			return true;
		}
		if( is_fixed_array( t ) ) {
			// A C array, such as the int v[4] of a struct
			return is_c_value( prog.types.element_of( t ) );
		}
		auto const *ci = class_of( t );
		return ci and ( ci->decl->layout == ClassLayout::C or
		                ci->decl->layout == ClassLayout::Union );
	}
	/// The function a C function pointer for a CFUNCTION parameter points
	/// to: a C function that makes the callable, which holds nothing, and
	/// calls it
	ASTNodeStatementFunctionUser *
	checker::callback_adapter( ASTNodeStatementFunctionUser const &f,
	                           ASTNodeStatementFunctionParam const &p ) {
		auto const *signature =
		  ast::dyn_cast<ASTNodeStatementFunctionUser>( p.callback.get( ) );
		fail_if( not signature, "Unexpected cfunction" );
		auto const t = p.checked_type;
		auto const *ci = class_of( t );
		fail_if(
		  not ci or not has_call_operator( *ci ),
		  std::format(
		    "declare function {}: the cfunction parameter {} needs a callable: a "
		    "function's name, a lambda, or an object of a class with operator (), "
		    "not "
		    "a {}",
		    f.name,
		    p.name,
		    type_name( t ) ) );
		auto const what =
		  not ci->captures.empty( )  ? std::string( "captures variables" )
		  : not ci->members.empty( ) ? std::string( "has member variables" )
		  : ci->destructor           ? std::string( "has a destructor" )
		                             : std::string( );
		fail_if( not what.empty( ),
		         std::format( "declare function {}: the {} given for {} {}, so it "
		                      "cannot be a C function "
		                      "pointer.  Only a callable that holds nothing can "
		                      "be, such as a lambda that "
		                      "captures nothing or a function's name",
		                      f.name,
		                      type_name( t ),
		                      p.name,
		                      what ) );
		auto key = type_name( t ) + "(";
		auto separator = std::string_view( );
		for( auto const &sp : signature->params ) {
			fail_if( not sp->type or sp->is_mutable or sp->is_pack or
			           sp->default_value,
			         std::format( "declare function {}: each parameter of the "
			                      "cfunction {} needs a type, and "
			                      "cannot be mutable, a pack or have a default value",
			                      f.name,
			                      p.name ) );
			auto const st = resolve_type( *sp->type );
			fail_if(
			  not is_foreign_value( st ),
			  std::format(
			    "declare function {}: C cannot pass a {} to the cfunction {}; its "
			    "parameters can be numbers, Boolean, Byte, Char8 and Handle",
			    f.name,
			    type_name( st ),
			    p.name ) );
			key += std::string( separator ) + type_name( st );
			separator = ",";
		}
		key += ")";
		if( signature->result_type ) {
			auto const rt = resolve_type( *signature->result_type );
			fail_if( not is_foreign_value( rt ) and not is_enum( rt ),
			         std::format( "declare function {}: the cfunction {} cannot give "
			                      "C a {}; it can give "
			                      "numbers, Boolean, Byte, Char8 and Handle",
			                      f.name,
			                      p.name,
			                      type_name( rt ) ) );
			key += " as " + type_name( rt );
		}
		if( auto it = callback_adapters.find( key );
		    it != callback_adapters.end( ) ) {
			return it->second;
		}
		// FUNCTION ( params ) {AS Type}
		//   VAR $callable AS T
		//   {RETURN} $callable( params )
		auto adapter = daw::make_unique<ASTNodeStatementFunctionUser>(
		  "cfunction for " + type_name( t ) );
		auto const line =
		  impl::error_location.line != 0 ? impl::error_location.line : f.line;
		adapter->line = line;
		adapter->file = f.file;
		// It is called by C, which is unsafe, and can be given Handles
		adapter->is_unsafe = true;
		for( auto const &sp : signature->params ) {
			adapter->params.push_back( clone_node( sp ) );
		}
		adapter->result_type = clone_node( signature->result_type );
		adapter->body = daw::make_unique<ASTNodeBlock>( );
		auto locate = [&]( auto &node ) {
			node->line = line;
			node->file = f.file;
		};
		auto object_name = daw::make_unique<ASTNodeIdentifier>( "$callable" );
		locate( object_name );
		auto object = daw::make_unique<ASTNodeStatementVar>(
		  std::move( object_name ),
		  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, t->rank ) );
		locate( object );
		adapter->body->append( std::move( object ) );
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		for( auto const &sp : signature->params ) {
			auto arg = daw::make_unique<ASTNodeIdentifier>( sp->name );
			locate( arg );
			args.push_back( std::move( arg ) );
		}
		auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  "$callable", std::move( args ) );
		locate( call );
		if( signature->result_type ) {
			auto ret = daw::make_unique<ASTNodeStatementReturn>( std::move( call ) );
			locate( ret );
			adapter->body->append( std::move( ret ) );
		} else {
			adapter->body->append( std::move( call ) );
		}
		auto *result = adapter.get( );
		prog.instances.push_back( std::move( adapter ) );
		callback_adapters[key] = result;
		prepare_signature( *result );
		ensure_checked( *result );
		return result;
	}
	/// The function a task of the callable t runs, which calls it:
	/// FUNCTION ( $callable AS T )
	///   RETURN $callable( )
	ASTNodeStatementFunctionUser *checker::task_adapter( TypePtr t ) {
		if( auto it = task_adapters.find( t ); it != task_adapters.end( ) ) {
			return it->second;
		}
		auto adapter = daw::make_unique<ASTNodeStatementFunctionUser>(
		  "task of " + type_name( t ) );
		auto locate = [&]( auto &node ) {
			node->line = impl::error_location.line;
			node->file = impl::error_location.file;
		};
		locate( adapter );
		auto param = daw::make_unique<ASTNodeStatementFunctionParam>( "$callable" );
		param->type =
		  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, t->rank );
		locate( param );
		adapter->params.push_back( std::move( param ) );
		auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  "$callable", daw::vector<ASTNodeExpressionPtr>( ) );
		locate( call );
		auto ret = daw::make_unique<ASTNodeStatementReturn>( std::move( call ) );
		locate( ret );
		adapter->body = daw::make_unique<ASTNodeBlock>( );
		adapter->body->append( std::move( ret ) );
		auto *result = adapter.get( );
		prog.instances.push_back( std::move( adapter ) );
		task_adapters[t] = result;
		prepare_signature( *result );
		ensure_checked( *result );
		return result;
	}
	ASTNodeStatementFunctionUser &
	checker::library_function( std::string const &name ) const {
		for( auto const &c : callables ) {
			if( c.name == name and not c.is_operator and
			    ast::is_system( c.function->file ) ) {
				return *c.function;
			}
		}
		fail( "There is no library function " + name );
	}

	/// std.process.isolate runs the function in a program started again, which
	/// has none of the caller's variables and cannot change them
	void checker::check_isolated_target( TypePtr t ) {
		auto &ci = prog.classes.at( t );
		fail_if( not ci.captures.empty( ),
		         std::format( "std.process.isolate needs a function, or a lambda "
		                      "with no captures, and the {} has one",
		                      type_name( t ) ) );
		auto refuse = [&]( ASTNodeStatementFunctionUser &called ) {
			if( not called.is_generic( ) ) {
				ensure_checked( called );
				fail_if( not called.checked_result_type,
				         std::format( "std.process.isolate needs a function with a "
				                      "result, and the {} has none",
				                      type_name( t ) ) );
			}
			for( auto const &p : called.params ) {
				fail_if( p->is_mutable,
				         std::format( "std.process.isolate cannot call a function "
				                      "with a mutable parameter, and {} of the {} "
				                      "is one",
				                      p->name,
				                      type_name( t ) ) );
			}
		};
		for( auto const *called : class_functions( ci ) ) {
			refuse( const_cast<ASTNodeStatementFunctionUser &>( *called ) );
		}
		// A function's name used as a value calls whichever has the name
		for( auto const &[name, type] : function_objects ) {
			if( type != t ) {
				continue;
			}
			for( auto const &c : callables ) {
				if( not c.is_operator and c.name == name ) {
					refuse( *c.function );
				}
			}
		}
	}

	bool checker::add_isolated_errors( ) {
		bool made = false;
		// Making a function can check code with another isolate
		for( std::size_t n = 0; n < prog.isolated.size( ); ++n ) {
			auto const *adapter = prog.isolated[n].adapter;
			auto const it = prog.throws.find( adapter );
			if( it == prog.throws.end( ) ) {
				continue;
			}
			auto const thrown =
			  std::vector<TypePtr>( it->second.begin( ), it->second.end( ) );
			for( auto const t : thrown ) {
				auto const &known = prog.isolated[n].errors;
				if( std::any_of( known.begin( ), known.end( ), [&]( auto const &e ) {
					    return e.type == t;
				    } ) ) {
					continue;
				}
				auto &send = library_function( "std.process.__SendError" );
				auto &rethrow = library_function( "std.process.__Rethrow" );
				auto const here = impl::location_scope( adapter->line, adapter->file );
				auto const *sends = instantiate( send, { t } );
				auto const *rethrows = instantiate( rethrow,
				                                    { prog.types.array_of( t ),
				                                      prog.types.find( "UInt64", 0 ),
				                                      prog.types.find( "Byte", 1 ) } );
				prog.isolated[n].errors.push_back( { t, sends, rethrows } );
				made = true;
			}
		}
		return made;
	}

	void checker::check_foreign( ASTNodeStatementFunctionUser &f ) {
		for( auto const &p : f.params ) {
			if( p->callback ) {
				continue;
			}
			auto const t = p->checked_type;
			auto const element =
			  is_array( t ) or is_fixed_array( t ) ? prog.types.element_of( t ) : t;
			auto const *ci = class_of( element );
			auto const hint =
			  t == prog.string_type ? std::string( ".  Use std.CString" )
				: ci                  ? std::format(
			                            ".  class {} needs layout c to have "
			                            "the memory of a C struct",
                                 ci->decl->name )
			                  : is_enum( element )
			                    ? std::string(
			                        ", which could give it a number that is "
			                        "not one of its values.  Use the integer "
			                        "type that holds it" )
			                    : std::string( );
			// C only reads one that is not MUTABLE
			bool const read_enum = is_enum( element ) and not p->is_mutable;
			bool const c_string_view = t->identifier == "std.CStringView" and
			                           not p->is_mutable and not p->by_value;
			fail_if( not p->is_c_string and not c_string_view and
			           not is_c_value( element ) and not read_enum,
			         std::format(
			           "declare function {}: the parameter {} is a {}, which cannot "
			           "be passed to a lib function{}",
			           f.name,
			           p->name,
			           type_name( t ),
			           hint ) );
			fail_if( p->by_value and not ci,
			         std::format(
			           "declare function {}: byvalue applies to a layout c class, "
			           "not the {} {}",
			           f.name,
			           type_name( t ),
			           p->name ) );
			fail_if( p->by_value and has_float_union( t ),
			         std::format( "declare function {}: {} is a {}, and passing a "
			                      "layout union that has a "
			                      "Float by value is not supported yet",
			                      f.name,
			                      p->name,
			                      type_name( t ) ) );
		}
		auto const result = f.checked_result_type;
		for( auto const &p : f.params ) {
			if( p->callback ) {
				auto const where = foreign_call.contains( &f ) ? foreign_call.at( &f )
				                                               : impl::error_location;
				auto const here = impl::location_scope( where.line, where.file );
				p->callback_adapter = callback_adapter( f, *p );
			}
		}
		auto const *origin =
		  foreign_origin.contains( &f ) ? foreign_origin.at( &f ) : &f;
		auto &extra = declared_extras.at( origin );
		auto const &length = extra.result_length;
		auto const &free_name = extra.free_function;
		auto find_param =
		  [&]( std::string_view name ) -> ASTNodeStatementFunctionParam * {
			for( auto const &p : f.params ) {
				if( p->name == name ) {
					return p.get( );
				}
			}
			return nullptr;
		};
		f.foreign_lengths.clear( );
		for( auto &hidden : extra.lengths ) {
			auto const t = resolve_type( *hidden.type );
			fail_if(
			  not is_integer( t ),
			  std::format( "declare function {}: the length parameter {} must be an "
				             "integer",
			               f.name,
			               hidden.name ) );
			auto const *of = find_param( hidden.of );
			fail_if(
			  not of,
			  std::format( "declare function {}: {} is the length of {}, which "
				             "is itself a length",
				             f.name,
			               hidden.name,
			               hidden.of ) );
			f.foreign_lengths.push_back( { hidden.position, of, t } );
		}
		for( auto const &[name, capacity_name] : extra.capacities ) {
			auto *p = find_param( name );
			auto const *capacity = find_param( capacity_name );
			fail_if(
			  not capacity or not is_integer( capacity->checked_type ) or
			    capacity->is_mutable,
			  std::format( "declare function {}: capacity {} must name a read-only "
				             "integer parameter",
			               f.name,
			               capacity_name ) );
			p->capacity = capacity;
		}
		auto find_free = [&] {
			for( auto const &c : callables ) {
				if( c.name == free_name and not c.is_operator ) {
					f.foreign_free = c.function;
				}
			}
			auto const *freer = f.foreign_free;
			fail_if( not freer or freer->foreign_name.empty( ) or
			           freer->params.size( ) != 1 or
			           not is_handle( freer->params[0]->checked_type ) or
			           freer->params[0]->is_mutable,
			         std::format(
			           "declare function {}: free {} must name a lib function that "
			           "takes one Handle",
			           f.name,
			           free_name ) );
		};
		if( f.foreign_c_string_result ) {
			if( not free_name.empty( ) ) {
				find_free( );
			}
			return;
		}
		if( result and is_array( result ) ) {
			// C gives a pointer to the elements, which are copied into an array
			fail_if(
			  result->rank > 1,
			  std::format(
			    "declare function {}: a lib function cannot give a {}, as C gives no "
			    "size for each dimension",
			    f.name,
			    type_name( result ) ) );
			fail_if(
			  not is_c_value( prog.types.element_of( result ) ),
			  std::format( "declare function {}: a lib function cannot give a {}",
				             f.name,
			               type_name( result ) ) );
			for( auto const &p : f.params ) {
				if( p->name == length ) {
					f.foreign_result_length = p.get( );
				}
			}
			fail_if(
			  not f.foreign_result_length or
			    not is_integer( f.foreign_result_length->checked_type ),
			  std::format( "declare function {}: length {} must name an integer "
				             "parameter",
			               f.name,
			               length ) );
			if( not free_name.empty( ) ) {
				find_free( );
			}
			return;
		}
		// A LAYOUT C class is given by value, as a C struct.  C cannot give
		// an array
		fail_if(
		  result and not is_enum( result ) and
		    ( not is_c_value( result ) or is_fixed_array( result ) ),
		  std::format( "declare function {}: a lib function cannot give a {}",
			             f.name,
		               type_name( result ) ) );
		fail_if( result and has_float_union( result ),
		         std::format( "declare function {}: it gives a {}, and a layout "
		                      "union that has a Float as "
		                      "a result is not supported yet",
		                      f.name,
		                      type_name( result ) ) );
	}
	void checker::check_exports( ASTNodeBlock &root ) {
		auto exported_type_set = std::set<TypePtr>( );
		auto add_exported_type = [&]( auto &self, TypePtr t ) -> void {
			if( not t ) {
				return;
			}
			if( is_fixed_array( t ) ) {
				self( self, prog.types.element_of( t ) );
				return;
			}
			if( is_enum( t ) ) {
				if( exported_type_set.insert( t ).second ) {
					prog.exported_types.push_back( t );
				}
				return;
			}
			if( auto const *ci = class_of( t );
			    ci and ( ci->decl->layout == ClassLayout::C or
			             ci->decl->layout == ClassLayout::Union ) ) {
				if( exported_type_set.contains( t ) ) {
					return;
				}
				// Dependencies first so C header definitions are in valid order
				for( auto const *m : ci->members ) {
					self( self, m->checked_type );
				}
				if( exported_type_set.insert( t ).second ) {
					prog.exported_types.push_back( t );
				}
			}
		};
		auto is_valid_c_ident = []( std::string_view s ) {
			if( s.empty( ) ) {
				return false;
			}
			auto const first = static_cast<unsigned char>( s[0] );
			if( not std::isalpha( first ) and first != '_' ) {
				return false;
			}
			for( std::size_t i = 1; i < s.size( ); ++i ) {
				auto const ch = static_cast<unsigned char>( s[i] );
				if( not std::isalnum( ch ) and ch != '_' ) {
					return false;
				}
			}
			return true;
		};
		auto seen_symbols =
		  std::map<std::string, ASTNodeStatementFunctionUser const *>( );
		for( auto &item : root.body ) {
			if( auto *c = ast::dyn_cast<ASTNodeStatementClass>( item.get( ) );
			    c and c->is_exported ) {
				if( options->files->is_library( c->file ) or
				    ast::is_system( c->file ) ) {
					continue;
				}
				auto const here = impl::location_scope( c->line, c->file );
				fail_if( not c->type_params.empty( ),
				         std::format( "export class {} cannot be generic", c->name ) );
				fail_if(
				  c->layout != ClassLayout::C and c->layout != ClassLayout::Union,
				  std::format( "export class {} must have layout c or layout union",
					             c->name ) );
				add_exported_type( add_exported_type, prog.types.find( c->name, 0 ) );
			} else if( auto *e = ast::dyn_cast<ASTNodeStatementEnum>( item.get( ) );
			           e and e->is_exported ) {
				if( options->files->is_library( e->file ) or
				    ast::is_system( e->file ) ) {
					continue;
				}
				auto const here = impl::location_scope( e->line, e->file );
				auto const t = prog.types.find( e->name, 0 );
				fail_if( get_type_info( t ).bits > 64U,
				         std::format( "export enum {}: underlying type {} is wider "
				                      "than 64 bits and cannot be exported to C",
				                      e->name,
				                      e->underlying ) );
				add_exported_type( add_exported_type, t );
			} else if( auto *k = ast::dyn_cast<ASTNodeStatementConst>( item.get( ) );
			           k and k->is_exported ) {
				if( options->files->is_library( k->file ) or
				    ast::is_system( k->file ) ) {
					continue;
				}
				auto const here = impl::location_scope( k->line, k->file );
				auto const t = k->value ? k->value->checked_type : nullptr;
				bool const ok_scalar =
				  t and ( ( is_foreign_value( t ) and not is_handle( t ) ) or
				          ( is_enum( t ) and get_type_info( t ).bits <= 64U ) );
				fail_if( not ok_scalar,
				         std::format( "export const {}: only numbers (up to 64 bits), "
				                      "Booleans, Char8s, Bytes "
				                      "and ENUMs can be exported to C, not {}",
				                      k->name,
				                      t ? type_name( t ) : std::string( "unknown" ) ) );
				if( is_enum( t ) ) {
					add_exported_type( add_exported_type, t );
				}
				prog.exported_constants.push_back( k );
			} else if( auto *f =
			             ast::dyn_cast<ASTNodeStatementFunctionUser>( item.get( ) );
			           f and f->is_exported ) {
				if( options->files->is_library( f->file ) or
				    ast::is_system( f->file ) ) {
					continue;
				}
				auto const here = impl::location_scope( f->line, f->file );
				fail_if(
				  f->is_generic( ) or f->takes_types( ),
				  std::format( "export function {} cannot be generic", f->name ) );
				fail_if( f->name == "Main", "Main cannot be EXPORTed" );
				fail_if( prog.throws.contains( f ) and not prog.throws.at( f ).empty( ),
				         std::format( "export function {} can throw, and an error "
				                      "cannot pass through C.  "
				                      "Catch its errors in the function",
				                      f->name ) );
				if( f->export_name.empty( ) ) {
					f->export_name = f->name;
					std::replace(
					  f->export_name.begin( ), f->export_name.end( ), '.', '_' );
				}
				fail_if(
				  not is_valid_c_ident( f->export_name ),
				  std::format( "export function {}: \"{}\" is not a valid C identifier",
					             f->name,
				               f->export_name ) );
				fail_if( f->export_name == "main",
				         std::format(
				           "export function {}: cannot export the C symbol \"main\"",
				           f->name ) );
				if( auto const it = seen_symbols.find( f->export_name );
				    it != seen_symbols.end( ) ) {
					fail( std::format(
					  "export function {} and export function {} both export the C "
					  "symbol "
					  "\"{}\".  Give one of them a different C name with alias \"...\"",
					  it->second->name,
					  f->name,
					  f->export_name ) );
				}
				seen_symbols[f->export_name] = f;
				for( auto const &p : f->params ) {
					auto const t = p->checked_type;
					fail_if( not t or p->is_pack or p->is_const or p->is_type,
					         std::format( "export function {}: parameter {} must have a "
					                      "concrete C-compatible type",
					                      f->name,
					                      p->name ) );
					if( t->identifier == "std.CStringView" ) {
						fail_if( p->is_mutable or p->by_value,
						  std::format( "export function {}: std.CStringView parameter "
							             "{} cannot be mutable or byvalue",
							             f->name,
						                      p->name ) );
						continue;
					}
					if( auto const *vci = class_of( t );
					    vci and vci->is_view and vci->is_contiguous_view and
					    vci->viewed_type and is_array( vci->viewed_type ) and
					    vci->viewed_type->rank == 1 ) {
						fail_if( p->is_mutable or p->by_value,
						         std::format( "export function {}: view parameter {} "
						                      "cannot be mutable or byvalue",
						                      f->name,
						                      p->name ) );
						auto const elem = vci->view_element_type;
						bool const valid_enum =
						  is_enum( elem ) and get_type_info( elem ).bits <= 64U;
						fail_if( not is_c_value( elem ) and not valid_enum,
						         std::format( "export function {}: parameter {} views {}, "
						                      "which cannot be passed across the C ABI",
						                      f->name,
						                      p->name,
						                      type_name( elem ) ) );
						add_exported_type( add_exported_type, elem );
						continue;
					}
					fail_if( is_array( t ),
					         std::format( "export function {}: parameter {} is a dynamic "
					                      "array ({}), which cannot "
					                      "be passed across the C ABI directly.  Use "
					                      "View( of {} ) or MutableView( of {} )",
					                      f->name,
					                      p->name,
					                      type_name( t ),
					                      type_name( t ),
					                      type_name( t ) ) );
					auto const element =
					  is_fixed_array( t ) ? prog.types.element_of( t ) : t;
					auto const *ci = class_of( element );
					bool const valid_enum =
					  is_enum( element ) and get_type_info( element ).bits <= 64U;
					auto const hint =
					  ci ? std::format( ".  class {} needs layout c or layout union",
						                  ci->decl->name )
					     : std::string( );
					fail_if(
					  not is_c_value( element ) and not valid_enum,
					  std::format(
					    "export function {}: parameter {} has type {}, which cannot be "
					    "passed across the C ABI{}",
					    f->name,
					    p->name,
					    type_name( t ),
					    hint ) );
					fail_if( p->by_value and not is_class( t ),
					         std::format( "export function {}: byvalue applies to a "
					                      "layout c or layout union class, "
					                      "not the {} {}",
					                      f->name,
					                      type_name( t ),
					                      p->name ) );
					fail_if( p->by_value and has_float_union( t ),
					         std::format( "export function {}: {} is a {}, and passing a "
					                      "layout union that has a "
					                      "Float by value is not supported yet",
					                      f->name,
					                      p->name,
					                      type_name( t ) ) );
					fail_if( p->by_value and ci and not ci->copyable,
					         std::format( "export function {}: {} is a non-copyable "
					                      "class ({}) and cannot be "
					                      "passed byvalue.  Pass it by pointer instead",
					                      f->name,
					                      p->name,
					                      type_name( t ) ) );
					fail_if(
					  not p->is_mutable and p->is_owned and ci and not ci->copyable,
					  std::format( "export function {}: parameter {} is mutated or moved "
						             "by the function, "
					               "but {} cannot be copied from C's const pointer",
					               f->name,
					               p->name,
					               type_name( t ) ) );
					add_exported_type( add_exported_type, element );
				}
				if( auto const result = f->checked_result_type; result ) {
					fail_if(
					  is_array( result ) or is_fixed_array( result ),
					  std::format( "export function {}: cannot return an array ({}) to C",
						             f->name,
					               type_name( result ) ) );
					auto const *ci = class_of( result );
					bool const valid_enum =
					  is_enum( result ) and get_type_info( result ).bits <= 64U;
					auto const hint =
					  ci ? std::format( ".  class {} needs layout c or layout union",
						                  ci->decl->name )
					     : std::string( );
					fail_if( not is_c_value( result ) and not valid_enum,
					         std::format( "export function {}: cannot return {} to C{}",
					                      f->name,
					                      type_name( result ),
					                      hint ) );
					fail_if( has_float_union( result ),
					         std::format( "export function {}: returning a layout union "
					                      "that has a Float by "
					                      "value is not supported yet",
					                      f->name ) );
					add_exported_type( add_exported_type, result );
				}
				prog.exported_functions.push_back( f );
			}
		}
	}
	// Collects parameter references from any contract expression and enforces
	// constructor-Pre self rules and direct no-mutation rules.
	void checker::collect_contract_expr(
	  std::vector<ASTNodeStatementFunctionParam const *> &parameters,
	  ASTNodeExpression const &e, ASTNodeStatementFunctionUser const *scope_fn,
	  bool allow_self,
	  std::vector<ASTNodeExpressionFunctionCall const *> *old_exprs,
	  ASTNodeStatementFunctionParam const *result_param, bool inside_old ) {
		if( ast::dyn_cast<ASTNodeExpressionValue>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionValueEnum>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionConstantObject>( &e ) ) {
			return;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e ); r ) {
			if( r->value ) {
				collect_contract_expr( parameters,
				                       *r->value,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ) ) {
			if( inside_old and result_param and id->declaration == result_param ) {
				fail( "old( ) cannot read Result" );
			}
			if( auto const *p =
			      ast::dyn_cast<ASTNodeStatementFunctionParam>( id->declaration ) ) {
				if( not inside_old ) {
					parameters.push_back( p );
				}
				return;
			}
			if( id->declaration == scope_fn or
			    prog.member_of.contains( id->declaration ) ) {
				fail_if(
				  not allow_self,
				  inside_old
				    ? "old( ) in a constructor's post cannot read self or its members"
						: "A constructor's pre cannot read self or its members" );
			}
			return;
		}
		if( ast::dyn_cast<ASTNodeExpressionOperatorBuiltinAssignment>( &e ) ) {
			fail( "pre and post cannot mutate variables or parameters" );
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ) ) {
			collect_contract_expr( parameters,
			                       *b->expression,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			return;
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e ) ) {
			if( op->left ) {
				collect_contract_expr( parameters,
				                       *op->left,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			collect_contract_expr( parameters,
			                       *op->right,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionConvert>( &e ) ) {
			collect_contract_expr( parameters,
			                       *c->expression,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e ) ) {
			collect_contract_expr( parameters,
			                       *m->object,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			return;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e ) ) {
			if( m->object_call ) {
				collect_contract_expr( parameters,
				                       *m->object_call,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
				return;
			}
			fail_if( m->array_method != ArrayMethod::None and
			           changes_array( m->array_method ),
			         "pre and post cannot mutate variables or parameters" );
			collect_contract_expr( parameters,
			                       *m->object,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			for( auto const &arg : m->params ) {
				collect_contract_expr( parameters,
				                       *arg,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e ) ) {
			if( fc->is_contract_old ) {
				if( old_exprs ) {
					old_exprs->push_back( fc );
				}
				bool const old_allow_self =
				  allow_self and not( scope_fn and scope_fn->is_constructor );
				collect_contract_expr( parameters,
				                       *fc->params[0],
				                       scope_fn,
				                       old_allow_self,
				                       nullptr,
				                       result_param,
				                       true );
				return;
			}
			if( fc->object_call ) {
				collect_contract_expr( parameters,
				                       *fc->object_call,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
				return;
			}
			if( fc->target and fc->target->owner and not fc->constructs ) {
				fail_if(
				  not allow_self,
				  inside_old
				    ? "old( ) in a constructor's post cannot read self or its members"
						: "A constructor's pre cannot read self or its members" );
			}
			for( auto const &arg : fc->params ) {
				collect_contract_expr( parameters,
				                       *arg,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( &e ) ) {
			if( c->object_call ) {
				collect_contract_expr( parameters,
				                       *c->object_call,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
				return;
			}
			collect_contract_expr( parameters,
			                       *c->callee,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			for( auto const &arg : c->params ) {
				collect_contract_expr( parameters,
				                       *arg,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *i = ast::dyn_cast<ASTNodeExpressionIndex>( &e ) ) {
			collect_contract_expr( parameters,
			                       *i->target,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			for( auto const &index : i->indices ) {
				collect_contract_expr( parameters,
				                       *index,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( &e ) ) {
			for( auto const &elem : a->elements ) {
				collect_contract_expr( parameters,
				                       *elem,
				                       scope_fn,
				                       allow_self,
				                       old_exprs,
				                       result_param,
				                       inside_old );
			}
			return;
		}
		if( auto const *t = ast::dyn_cast<ASTNodeExpressionIsType>( &e ) ) {
			collect_contract_expr( parameters,
			                       *t->expression,
			                       scope_fn,
			                       allow_self,
			                       old_exprs,
			                       result_param,
			                       inside_old );
			return;
		}
		if( auto const *l = ast::dyn_cast<ASTNodeExpressionLambda>( &e ) ) {
			if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
				for( auto const &cap : lc->captures ) {
					if( cap.source ) {
						collect_contract_expr( parameters,
						                       *cap.source,
						                       scope_fn,
						                       allow_self,
						                       old_exprs,
						                       result_param,
						                       inside_old );
					}
				}
			}
			return;
		}
	}
	// Checks whether a function or member method is a read-only single-return
	// helper safe to inline-expand on both sides of a Pre/Post contract.
	bool checker::check_contract_getter(
	  ASTNodeStatementFunctionUser const &target, bool &uses_string_size,
	  std::vector<ASTNodeStatementFunctionUser const *> &visiting ) {
		if( target.is_unsafe or target.is_constructor or target.is_destructor or
		    lambda_class_of( target ) or not target.foreign_name.empty( ) or
		    not target.intrinsic.empty( ) or
		    std::ranges::find( visiting, &target ) != visiting.end( ) ) {
			return false;
		}
		auto &method = const_cast<ASTNodeStatementFunctionUser &>( target );
		if( states[&method] == CheckState::NotStarted ) {
			check_function( method );
		}
		if( states[&method] != CheckState::Done or not method.contracts.empty( ) or
		    not method.checked_result_type or not method.body or
		    method.body->body.size( ) != 1U ) {
			return false;
		}
		if( std::ranges::any_of( method.params, []( auto const &p ) {
			    return p->is_mutable;
		    } ) ) {
			return false;
		}
		auto const *ret =
		  ast::dyn_cast<ASTNodeStatementReturn>( method.body->body[0].get( ) );
		if( not ret or not ret->expression or ret->gives_nothing ) {
			return false;
		}
		visiting.push_back( &method );
		bool inner_string_size = false;
		bool const ok = is_assumable_contract_expr(
		  *ret->expression, inner_string_size, &method, visiting );
		visiting.pop_back( );
		if( not ok ) {
			return false;
		}
		uses_string_size = uses_string_size or inner_string_size;
		method.is_contract_getter = true;
		return true;
	}
	// Whether e is a Tier-1 contract expression that can be safely emitted on
	// both the check side and the optimizer-assumption side of a call.
	bool checker::is_assumable_contract_expr(
	  ASTNodeExpression const &e, bool &uses_string_size,
	  ASTNodeStatementFunctionUser const *scope_fn,
	  std::vector<ASTNodeStatementFunctionUser const *> &visiting ) {
		if( ast::dyn_cast<ASTNodeExpressionValue>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionValueEnum>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionConstantObject>( &e ) ) {
			return true;
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e );
		    r and r->value ) {
			return is_assumable_contract_expr(
			  *r->value, uses_string_size, scope_fn, visiting );
		}
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ) ) {
			return ast::dyn_cast<ASTNodeStatementFunctionParam>( id->declaration ) != nullptr or
			       ast::dyn_cast<ASTNodeStatementConst>( id->declaration ) !=
			         nullptr or
			       id->declaration == scope_fn or
			       prog.member_of.contains( id->declaration );
		}
		if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		    op and not op->target ) {
			if( op->left and not is_assumable_contract_expr(
			                   *op->left, uses_string_size, scope_fn, visiting ) ) {
				return false;
			}
			return is_assumable_contract_expr(
			  *op->right, uses_string_size, scope_fn, visiting );
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ) ) {
			return is_assumable_contract_expr(
			  *b->expression, uses_string_size, scope_fn, visiting );
		}
		if( auto const *c = ast::dyn_cast<ASTNodeExpressionConvert>( &e );
		    c and not c->target and not c->constructor and not c->function and
		    is_numeric( c->checked_type ) and
		    is_numeric( c->expression->checked_type ) ) {
			return is_assumable_contract_expr(
			  *c->expression, uses_string_size, scope_fn, visiting );
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e ) ) {
			return is_assumable_contract_expr(
			  *m->object, uses_string_size, scope_fn, visiting );
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e );
		    m and ( m->array_method == ArrayMethod::Size or
		            ( ( m->array_method == ArrayMethod::IsEmpty or
		                m->array_method == ArrayMethod::Rank ) and
		              m->params.empty( ) ) ) ) {
			if( not is_assumable_contract_expr(
			      *m->object, uses_string_size, scope_fn, visiting ) ) {
				return false;
			}
			for( auto const &arg : m->params ) {
				if( not is_assumable_contract_expr(
				      *arg, uses_string_size, scope_fn, visiting ) ) {
					return false;
				}
			}
			return true;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e );
		    m and m->object and m->object->checked_type == prog.string_type and
		    m->method == "size" and m->params.empty( ) ) {
			uses_string_size = true;
			return is_assumable_contract_expr(
			  *m->object, uses_string_size, scope_fn, visiting );
		}
		if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    fc and fc->target and fc->target->owner and
		    fc->target->name == "size" and fc->params.empty( ) and
		    fc->target->owner == class_of( prog.string_type )->decl ) {
			uses_string_size = true;
			return true;
		}
		if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    fc and fc->is_contract_old and fc->params.size( ) == 1U ) {
			if( is_object( fc->checked_type ) ) {
				return false;
			}
			bool old_string_size = false;
			bool const ok = is_assumable_contract_expr(
			  *fc->params[0], old_string_size, scope_fn, visiting );
			return ok and not old_string_size;
		}
		if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    fc and not fc->object_call and fc->target and
		    fc->target->intrinsic == "has_boxed" and fc->params.size( ) == 1U ) {
			return is_assumable_contract_expr(
			  *fc->params[0], uses_string_size, scope_fn, visiting );
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e );
		    m and not m->object_call and m->target and
		    check_contract_getter( *m->target, uses_string_size, visiting ) ) {
			if( not is_assumable_contract_expr(
			      *m->object, uses_string_size, scope_fn, visiting ) ) {
				return false;
			}
			for( auto const &arg : m->params ) {
				if( not is_assumable_contract_expr(
				      *arg, uses_string_size, scope_fn, visiting ) ) {
					return false;
				}
			}
			for( std::size_t n = m->params.size( ); n < m->target->params.size( );
			     ++n ) {
				if( m->target->params[n]->default_value and
				    not is_assumable_contract_expr(
				      *m->target->params[n]->default_value,
				      uses_string_size,
				      m->target,
				      visiting ) ) {
					return false;
				}
			}
			return true;
		}
		if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    fc and not fc->object_call and not fc->constructs and fc->target and
		    check_contract_getter( *fc->target, uses_string_size, visiting ) ) {
			for( auto const &arg : fc->params ) {
				if( not is_assumable_contract_expr(
				      *arg, uses_string_size, scope_fn, visiting ) ) {
					return false;
				}
			}
			for( std::size_t n = fc->params.size( ); n < fc->target->params.size( );
			     ++n ) {
				if( fc->target->params[n]->default_value and
				    not is_assumable_contract_expr(
				      *fc->target->params[n]->default_value,
				      uses_string_size,
				      fc->target,
				      visiting ) ) {
					return false;
				}
			}
			return true;
		}
		if( auto const *i = ast::dyn_cast<ASTNodeExpressionIndex>( &e );
		    i and not i->getter and not i->created_element ) {
			if( not is_assumable_contract_expr(
			      *i->target, uses_string_size, scope_fn, visiting ) ) {
				return false;
			}
			for( auto const &index : i->indices ) {
				if( not is_assumable_contract_expr(
				      *index, uses_string_size, scope_fn, visiting ) ) {
					return false;
				}
			}
			return true;
		}
		return false;
	}
	void checker::check_contracts( ASTNodeStatementFunctionUser &f, bool post,
	                               bool is_invariant ) {
		for( auto &c : f.contracts ) {
			if( c.post != post ) {
				continue;
			}
			auto const here =
			  impl::location_scope( c.condition->line, c.condition->file );
			fail_if(
			  not is_invariant and
			    ( f.is_destructor or ( lambda_class_of( f ) and not f.is_macro ) ),
			  "Contracts require a named function, method, constructor, operator or "
			  "macro" );
			ctx->scopes.emplace_back( );
			// Constant specializations rename the argument and put a CONST
			// in the body. Contracts still refer to the actual argument.
			for( auto const &p : f.params ) {
				constexpr auto prefix = std::string_view( "$const." );
				if( p->name.starts_with( prefix ) ) {
					declare( p->name.substr( prefix.size( ) ), p.get( ) );
				}
			}
			if( post and not is_invariant and f.checked_result_type ) {
				if( not f.contract_result ) {
					f.contract_result =
					  daw::make_unique<ASTNodeStatementFunctionParam>( "Result" );
					f.contract_result->checked_type = f.checked_result_type;
				}
				declare( f.contract_result->name, f.contract_result.get( ) );
			}
			bool const allow_self =
			  is_invariant or not( f.is_constructor and not post );
			auto const boolean = prog.types.get( "Boolean" );
			bool const saved_clause = std::exchange( in_contract_clause, true );
			bool const saved_post =
			  std::exchange( in_contract_post, post and not is_invariant );
			bool const saved_old = std::exchange( in_contract_old, false );
			fail_if( check_expr( *c.condition, boolean ) != boolean,
			         is_invariant ? "invariant requires a Boolean"
			                      : "pre and post require a Boolean" );
			collect_contract_expr( c.parameters,
			                       *c.condition,
			                       &f,
			                       allow_self,
			                       &c.old_exprs,
			                       f.contract_result.get( ) );
			std::vector<ASTNodeStatementFunctionUser const *> visiting{ &f };
			bool uses_string_size = false;
			c.assumable = is_assumable_contract_expr(
			  *c.condition, uses_string_size, &f, visiting );
			c.uses_string_size = c.assumable and uses_string_size;
			if( c.message ) {
				auto *literal =
				  ast::dyn_cast<ASTNodeExpressionValueString>( c.message.get( ) );
				fail_if( not literal, "pre and post message must be a string literal" );
				fail_if( c.message_args.size( ) > 3U,
				         "pre and post message supports at most 3 integer arguments" );
				auto const units =
				  literal->escaped ? literal_units( literal->value ) : literal->value;
				std::size_t placeholders = 0;
				std::string format;
				for( std::size_t i = 0; i < units.size( ); ++i ) {
					if( i + 1 < units.size( ) and units[i] == '{' and
					    units[i + 1] == '}' ) {
						++placeholders;
						format += "%lld";
						++i;
					} else if( units[i] == '%' and not c.message_args.empty( ) ) {
						format += "%%";
					} else {
						format.push_back( units[i] );
					}
				}
				fail_if( placeholders != c.message_args.size( ),
				         std::format(
				           "pre and post message has {} placeholders for {} arguments",
				           placeholders,
				           c.message_args.size( ) ) );
				c.format = c.message_args.empty( ) ? units : std::move( format );
				for( auto const &arg : c.message_args ) {
					check_int64( *arg, "contract message argument" );
					collect_contract_expr( c.message_parameters,
					                       *arg,
					                       &f,
					                       allow_self,
					                       &c.message_old_exprs,
					                       f.contract_result.get( ) );
				}
			}
			in_contract_clause = saved_clause;
			in_contract_post = saved_post;
			in_contract_old = saved_old;
			ctx->scopes.pop_back( );
		}
	}
	void checker::check_all_invariants( ) {
		for( auto &[t, ci] : prog.classes ) {
			if( not ci.decl->invariant_fn or invariant_checked.contains( ci.decl ) or
			    prog.incomplete.contains( t ) ) {
				continue;
			}
			auto &inv = *ci.decl->invariant_fn;
			inv.owner = ci.decl;
			invariant_checked.insert( ci.decl );
			auto context = function_context{ &inv, false };
			auto *saved = std::exchange( ctx, &context );
			ctx->scopes.emplace_back( );
			check_contracts( inv, true, true );
			ctx->scopes.pop_back( );
			ctx = saved;
		}
	}
	void checker::check_function( ASTNodeStatementFunctionUser &f ) {
		auto const here = impl::location_scope( f.line, f.file );
		if( not f.foreign_name.empty( ) ) {
			check_foreign( f );
			states[&f] = CheckState::Done;
			prog.functions.push_back( &f );
			return;
		}
		if( not f.intrinsic.empty( ) ) {
			check_intrinsic( f );
			states[&f] = CheckState::Done;
			prog.functions.push_back( &f );
			return;
		}
		states[&f] = CheckState::InProgress;
		// A body sees every CONST, also when it is checked for one of them
		auto const saved_limit =
		  std::exchange( early_limit, top_constants.size( ) );
		// Only the first time, as checking it again finds it already changed
		if( not unchecked_functions.contains( &f ) and
		    std::ranges::any_of( f.params, []( auto const &p ) {
			    return p->is_const;
		    } ) ) {
			unchecked_functions.emplace( &f, f.clone( ) );
		}
		auto context = function_context{
		  &f, not f.result_type and not f.is_constructor and not f.is_destructor };
		auto *saved = std::exchange( ctx, &context );
		bool const saved_clause = std::exchange( in_contract_clause, false );
		bool const saved_post = std::exchange( in_contract_post, false );
		bool const saved_old = std::exchange( in_contract_old, false );
		ctx->scopes.emplace_back( );
		if( auto const *lc = lambda_class_of( f ); lc ) {
			// The variables it captures, which its body uses by name
			for( auto const &c : lc->captures ) {
				declare( c.decl->name, c.decl.get( ) );
			}
			for( auto const *constant : lc->constants ) {
				declare( constant->name, constant );
			}
		}
		for( auto const &param : f.params ) {
			declare( param->name, param.get( ) );
		}
		check_contracts( f, false );
		check_stmt( *f.body );
		check_contracts( f, true );
		in_contract_clause = saved_clause;
		in_contract_post = saved_post;
		in_contract_old = saved_old;
		ctx = saved;
		early_limit = saved_limit;
		states[&f] = CheckState::Done;
		prog.functions.push_back( &f );
	}
} // namespace daw::basically::check::detail
