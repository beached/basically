// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"
#include "daw/basically/unicode_text.h"

#include <filesystem>
#include <fstream>
#include <system_error>

namespace daw::basically::check::detail {
	// ************************************************************
	// Expressions
	// ************************************************************
	/// Checks both operands of a binary operator.  A literal operand takes
	/// its type from the other operand
	std::pair<TypePtr, TypePtr> checker::check_operands( ASTNodeExpression &left,
	                                                     ASTNodeExpression &right,
	                                                     TypePtr hint ) {
		bool const left_literal = is_untyped_literal( left );
		bool const right_literal = is_untyped_literal( right );
		if( left_literal and not right_literal ) {
			auto r = check_expr( right, nullptr );
			return { check_expr( left, r ), r };
		}
		if( right_literal and not left_literal ) {
			auto l = check_expr( left, nullptr );
			return { l, check_expr( right, l ) };
		}
		return { check_expr( left, left_literal ? hint : nullptr ),
		         check_expr( right, right_literal ? hint : nullptr ) };
	}
	TypePtr checker::check_operator( ASTNodeExpressionOperatorCall &op,
	                                 TypePtr hint ) {
		auto const &name = op.identifier;
		auto const boolean = prog.types.get( "Boolean" );
		if( op.left ) {
			if( is_one_of( name, { "AND", "OR", "XOR", "AND_NSS", "OR_NSS" } ) ) {
				auto l = check_expr( *op.left, boolean );
				if( is_mask( l ) ) {
					// Lane by lane, and both operands always run
					auto r = check_expr( *op.right, l );
					fail_if(
					  r != l,
					  std::format( "{} needs two masks of the same type, not {} and {}",
					               name,
					               type_name( l ),
					               type_name( r ) ) );
					return l;
				}
				auto const left_known = known_from_types( *op.left );
				bool const is_and = name == "AND" or name == "AND_NSS";
				bool const is_or = name == "OR" or name == "OR_NSS";
				if( left_known and ( ( name == "AND" and not *left_known ) or
				                     ( name == "OR" and *left_known ) ) ) {
					// Short circuiting never reaches the right operand, so it is
					// not checked: x IS Float64 AND x < 0.5 is valid for any x
					op.static_value = *left_known;
					return boolean;
				}
				auto r = check_expr( *op.right, boolean );
				fail_if( l != boolean or r != boolean,
				         std::format( "{} needs Boolean operands, not {} and {}",
				                      name,
				                      type_name( l ),
				                      type_name( r ) ) );
				auto const right_known = known_from_types( *op.right );
				if( is_and and ( left_known == false or right_known == false ) ) {
					op.static_value = false;
				} else if( is_or and ( left_known == true or right_known == true ) ) {
					op.static_value = true;
				} else if( left_known and right_known ) {
					op.static_value = is_and  ? ( *left_known and *right_known )
					                  : is_or ? ( *left_known or *right_known )
					                          : ( *left_known != *right_known );
				}
				return boolean;
			}
			bool const arithmetic = is_one_of( name, { "+", "-", "*", "/", "%" } );
			bool const bitwise = is_one_of( name, { "&", "^", "|" } );
			bool const shift = is_one_of( name, { "<<", ">>" } );
			bool const comparison =
			  is_one_of( name, { "=", "<>", "<", "<=", ">", ">=" } );
			if( arithmetic or bitwise or shift or comparison ) {
				auto [l, r] = check_operands(
				  *op.left, *op.right, ( arithmetic or bitwise ) ? hint : nullptr );
				fail_if( not l or not r,
				         std::format( "The operands of {} need values", name ) );
				if( is_vector( l ) or is_vector( r ) ) {
					return check_vector_operator(
					  name, l, r, bitwise, shift, comparison );
				}
				if( is_text_unit( l ) or is_text_unit( r ) ) {
					// Char8 and CodePoint compare with their own type, and have no
					// arithmetic
					auto const describe =
					  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
					fail_if( not comparison,
					         std::format( "{} has no arithmetic: {}.  Convert it with AS",
					                      type_name( is_text_unit( l ) ? l : r ),
					                      describe ) );
					fail_if(
					  l != r,
					  std::format( "Cannot compare {}.  Convert with AS", describe ) );
					return boolean;
				}
				if( ( is_enum( l ) and not class_of( r ) ) or
				    ( is_enum( r ) and not class_of( l ) ) ) {
					// An ENUM compares with its own type, by number
					auto const describe =
					  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
					fail_if(
					  not comparison,
					  std::format(
					    "{} is an ENUM, which has no arithmetic: {}.  Convert it with AS",
					    type_name( is_enum( l ) ? l : r ),
					    describe ) );
					fail_if(
					  l != r,
					  std::format( "Cannot compare {}.  Convert with AS", describe ) );
					return boolean;
				}
				bool const builtin_types = ( is_numeric( l ) or is_boolean( l ) ) and
				                           ( is_numeric( r ) or is_boolean( r ) );
				if( builtin_types ) {
					auto describe =
					  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
					if( shift ) {
						fail_if( not is_integer( l ) or not is_integer( r ),
						         "Shifts need integer operands: " + describe );
						return l;
					}
					auto common = common_type( l, r );
					fail_if( not common and ( is_boolean( l ) or is_boolean( r ) ),
					         std::format( "Cannot combine {}.  A Boolean only combines "
					                      "with another Boolean",
					                      describe ) );
					fail_if( not common,
					         std::format( "Cannot combine {}.  There are no implicit "
					                      "sign changes or conversions between "
					                      "integers and floating point; use AS",
					                      describe ) );
					if( comparison ) {
						fail_if( is_boolean( common ) and name != "=" and name != "<>",
						         "Booleans can only be compared with = and <>" );
						return boolean;
					}
					fail_if( is_boolean( common ),
					         "Arithmetic and bitwise operators need numbers: " +
					           describe );
					fail_if( bitwise and not is_integer( common ),
					         "Bitwise operators need integers: " + describe );
					return common;
				}
			}
			op.target = resolve_call(
			  name, true, { op.left.get( ), op.right.get( ) }, nullptr );
			if( op.target->params.size( ) >= 2 ) {
				if( op.target->params[0]->type and
				    not op.target->params[0]->is_mutable ) {
					(void)apply_implicit_conversion(
					  op.left, op.target->params[0]->checked_type, true );
				}
				if( op.target->params[1]->type and
				    not op.target->params[1]->is_mutable ) {
					(void)apply_implicit_conversion(
					  op.right, op.target->params[1]->checked_type, true );
				}
			}
			return op.target->checked_result_type;
		}
		if( name == "NOT" ) {
			auto r = check_expr( *op.right, boolean );
			if( is_mask( r ) ) {
				return r;
			}
			fail_if(
			  r != boolean,
			  std::format( "NOT needs a Boolean operand, not {}", type_name( r ) ) );
			if( auto const k = known_from_types( *op.right ); k ) {
				op.static_value = not *k;
			}
			return boolean;
		}
		if( name == "-" or name == "+" ) {
			// A minus applied to a literal is a negative literal, so that
			// the minimum value of a signed type can be written
			if( auto const *literal =
			      dynamic_cast<ASTNodeExpressionValueInteger const *>(
			        op.right.get( ) );
			    literal and name == "-" ) {
				hint = lane_type( hint );
				auto const magnitude = literal->raw_value( );
				auto t = TypePtr( );
				if( auto const suffix_name = suffix_type_name( literal->suffix );
				    not suffix_name.empty( ) ) {
					t = prog.types.get( std::string( suffix_name ) );
				} else if( literal->suffix == NumericSuffix::U ) {
					if( hint and is_integer( hint ) and
					    get_type_info( hint ).kind == TypeKind::UnsignedInteger ) {
						t = hint;
					} else if( magnitude <= std::numeric_limits<std::uint64_t>::max( ) ) {
						t = prog.types.get( "UInt64" );
					} else {
						t = prog.types.get( "UInt128" );
					}
				} else if( hint and is_integer( hint ) ) {
					t = hint;
				} else if( magnitude <= ( daw::uint128_t{ 1 } << 63U ) ) {
					t = prog.types.get( "Int64" );
				} else {
					t = prog.types.get( "Int128" );
				}
				auto const info = get_type_info( t );
				fail_if(
				  info.kind == TypeKind::UnsignedInteger and magnitude != 0,
				  std::format( "A negative literal cannot be a {}", type_name( t ) ) );
				fail_if(
				  info.kind == TypeKind::SignedInteger and
				    magnitude > ( daw::uint128_t{ 1 } << ( info.bits - 1U ) ),
				  std::format( "The literal does not fit in {}", type_name( t ) ) );
				op.right->checked_type = t;
				return t;
			}
			auto r = check_expr( *op.right, hint );
			if( r and
			    ( is_numeric( r ) or ( is_vector( r ) and not is_mask( r ) ) ) ) {
				return r;
			}
		}
		if( name == "!" ) {
			auto r = check_expr( *op.right, hint );
			if( class_of( r ) and not is_array( r ) ) {
				op.target = resolve_call( name, true, { op.right.get( ) }, hint );
				if( not op.target->params.empty( ) and op.target->params[0]->type and
				    not op.target->params[0]->is_mutable ) {
					(void)apply_implicit_conversion(
					  op.right, op.target->params[0]->checked_type, true );
				}
				return op.target->checked_result_type;
			}
			fail_if(
			  not r or
			    not( is_integer( r ) or ( is_vector( r ) and lane_is_integer( r ) ) ),
			  std::format( "! needs an integer operand, not {}", type_name( r ) ) );
			return r;
		}
		op.target = resolve_call( name, true, { op.right.get( ) }, hint );
		if( not op.target->params.empty( ) and op.target->params[0]->type and
		    not op.target->params[0]->is_mutable ) {
			(void)apply_implicit_conversion(
			  op.right, op.target->params[0]->checked_type, true );
		}
		return op.target->checked_result_type;
	}
	TypePtr checker::check_call( ASTNodeExpressionFunctionCall &call,
	                             TypePtr hint ) {
		fail_if(
		  early_constant and not signatures_ready,
		  std::format( "CONST {} is used by an ALIAS or a signature, so its value "
		               "cannot call anything",
		               early_constant ? early_constant->name : std::string( ) ) );
		if( call.object_call ) {
			return check_expr( *call.object_call, hint );
		}
		if( in_contract_clause and not call.constructed and
		    is_old( call.identifier ) ) {
			fail_if( not in_contract_post, "old( ) can only be used in Post" );
			fail_if( in_contract_old, "old( ) cannot be nested" );
			fail_if( call.params.size( ) != 1U, "old( ) takes one expression" );
			bool const prev_old = std::exchange( in_contract_old, true );
			auto const t = check_expr( *call.params[0], hint );
			in_contract_old = prev_old;
			fail_if( not t, "old( ) needs an expression with a value" );
			call.is_contract_old = true;
			return t;
		}
		if( call.variant_index ) {
			auto const vt = resolve_type( *call.constructed );
			auto *vci = vt ? class_of( vt ) : nullptr;
			fail_if(
			  not vci or not vci->decl or vci->decl->layout != ClassLayout::Variant,
			  std::format( "Expected a VARIANT type, not {}", type_name( vt ) ) );
			if( not call.variant_owner.empty( ) and
			    call.variant_owner != vt->identifier ) {
				auto const owner_t = find_type( call.variant_owner, 0 );
				fail( std::format(
				  "std.refl.make_alternative: {}.{} is not an alternative of {}",
				  owner_t ? type_name( owner_t ) : call.variant_owner,
				  call.identifier,
				  type_name( vt ) ) );
			}
			ensure_members( *vci );
			auto const idx = *call.variant_index;
			fail_if( idx >= vci->alternatives.size( ),
			         "Invalid variant alternative index" );
			auto const *alt = vci->alternatives[idx];
			if( alt->is_unit_alternative ) {
				fail_if( not call.params.empty( ),
				         std::format( "{}.{} has no payload and takes no arguments",
				                      vci->decl->name,
				                      alt->identifier->identifier_name ) );
			} else {
				fail_if( call.params.size( ) != 1U,
				         std::format( "{}.{}() takes 1 argument, not {}",
				                      vci->decl->name,
				                      alt->identifier->identifier_name,
				                      call.params.size( ) ) );
				auto const mt = alt->checked_type;
				auto const given = check_expr( *call.params[0], mt );
				if( not implicitly_convertible( given, mt ) and
				    not views_as( given, mt ) and
				    not can_user_implicitly_convert( given, mt ) ) {
					require_convertible(
					  given,
					  mt,
					  std::format( "The payload of {}.{}",
					               vci->decl->name,
					               alt->identifier->identifier_name ) );
				}
				(void)apply_implicit_conversion( call.params[0], mt, false );
			}
			call.constructs = true;
			ensure_lifetime( *vci, false );
			return vci->type;
		}
		if( auto const dot = call.identifier.rfind( '.' );
		    dot != std::string::npos ) {
			if( auto const vt = find_type( call.identifier.substr( 0, dot ), 0 );
			    vt ) {
				if( auto *vci = class_of( vt );
				    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
					auto const alt_name = call.identifier.substr( dot + 1 );
					if( auto const idx = find_alternative( *vci, alt_name ); idx ) {
						call.constructed = daw::make_unique<ASTNodeExpressionTypeName>(
						  call.identifier.substr( 0, dot ) );
						call.variant_index = *idx;
						return check_call( call, hint );
					}
				}
			}
		}
		if( auto const dot = call.identifier.rfind( '.' );
		    dot != std::string::npos and
		    is_integer_type_function(
		      std::string_view( call.identifier ).substr( dot + 1 ) ) ) {
			// T.try_from( n ), of a type that T stands for (integer or enum)
			auto const fn_name =
			  std::string_view( call.identifier ).substr( dot + 1 );
			if( auto const type = find_type( call.identifier.substr( 0, dot ), 0 );
			    has_integer_functions( type ) ) {
				call.object_call =
				  integer_type_call( type, std::string( fn_name ), call.params, call );
				return check_expr( *call.object_call, hint );
			} else if( fn_name == "try_from" and type and is_enum( type ) and
			           not is_array( type ) and not is_fixed_array( type ) ) {
				call.object_call = enum_try_from_call( type, call.params, call );
				return check_expr( *call.object_call, hint );
			}
		}
		auto made = TypePtr( );
		if( call.constructed and call.constructed->outer ) {
			// Type.Name( ... ), whose name can be anything's
			made = resolve_type( *call.constructed );
		} else if( call.constructed ) {
			// A generic class for types, which then has the whole as its name
			fail_if(
			  not generic_classes.contains( call.constructed->identifier ) and
			    ( is_function_name(
			        function_alias( call.constructed->identifier ) ) or
			      ( current_class( ) and
			        has_method( *current_class( ), call.constructed->identifier ) ) ),
			  std::format( "The types of FUNCTION {} are worked out from its "
			               "arguments, so they are not given: "
			               "{}( ... )",
			               call.constructed->identifier,
			               call.constructed->identifier ) );
			bool const is_alias =
			  generic_aliases.contains( call.constructed->identifier );
			auto const type = resolve_type( *call.constructed );
			if( is_alias ) {
				// It can stand for any type, such as an array
				made = type;
			}
			call.identifier = type->identifier;
		}
		if( auto const t = find_type( call.identifier, 0 );
		    t and function_values.contains( t ) ) {
			// std.Function( of Signature )( callable ), or with nothing, an empty one
			fail_if(
			  call.params.size( ) > 1U,
			  std::format( "{} takes a callable, or nothing", type_name( t ) ) );
			if( call.params.empty( ) ) {
				call.constructed =
				  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier );
				call.variant_index = 0;
				return check_call( call, hint );
			}
			auto const from = check_expr( *call.params[0], t );
			if( from != t ) {
				fail_if(
				  not is_function_conversion( from, t ),
				  std::format(
				    "{} cannot hold a {}, which cannot be called with its parameters",
				    type_name( t ),
				    type_name( from ) ) );
				make_function_value( call.params[0], t );
			}
			call.object_call = std::move( call.params[0] );
			call.params.clear( );
			return t;
		}
		if( not made and names_a_value( call.identifier ) ) {
			// A variable whose class has an OPERATOR () is called
			auto id = daw::make_unique<ASTNodeIdentifier>( call.identifier );
			id->line = call.line;
			id->file = call.file;
			auto const t = check_expr( *id, nullptr );
			if( auto *ci = t ? class_of( t ) : nullptr;
			    ci and has_call_operator( *ci ) ) {
				fail_if(
				  is_function_name( call.identifier ),
				  std::format( "{} is both a variable and a FUNCTION; rename one",
				               call.identifier ) );
				call.object_call = object_call( std::move( id ), call.params, call );
				return check_expr( *call.object_call, hint );
			}
			fail_if( not is_function_name( call.identifier ) and t,
			         std::format( "{} has type {}, which cannot be called: it is not "
			                      "a FUNCTION, and not a "
			                      "CLASS with OPERATOR ()",
			                      call.identifier,
			                      type_name( t ) ) );
		}
		if( call.identifier == "std.as_bytes" ) {
			fail_if( call.params.size( ) != 1, "std.as_bytes takes one value" );
			auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
			  std::move( call.params[0] ),
			  "__as_bytes",
			  daw::vector<ASTNodeExpressionPtr>( ) );
			mc->line = call.line;
			mc->file = call.file;
			call.params.clear( );
			call.object_call = std::move( mc );
			return check_expr( *call.object_call, hint );
		}
		if( auto t = made ? made : find_type( call.identifier, 0 ); t ) {
			if( auto *ci = class_of( t ); ci ) {
				if( ci->decl->name == "std.CStringView" and
				    ast::is_system( ci->decl->file ) and call.params.size( ) == 1 ) {
					auto const first_t = check_expr( *call.params[0], nullptr );
					if( first_t == prog.string_type or
					    first_t == find_type( "std.CString", 0 ) ) {
						auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
						  std::move( call.params[0] ),
						  "c_string_view",
						  daw::vector<ASTNodeExpressionPtr>( ) );
						mc->line = call.line;
						mc->file = call.file;
						call.object_call = std::move( mc );
						return check_expr( *call.object_call, hint );
					}
				}
				if( ci->decl->name == "std.Char8View" and
				    ast::is_system( ci->decl->file ) and not call.params.empty( ) and
				    call.params.size( ) <= 3 ) {
					auto const first_t = check_expr( *call.params[0], nullptr );
					auto const char8 = prog.types.get( "Char8" );
					auto const byte = prog.types.get( "Byte" );
					auto const is_unit = [&]( TypePtr element ) {
						return element == char8 or element == byte;
					};
					auto *first_ci = first_t ? class_of( first_t ) : nullptr;
					bool const is_char8_view_src = first_ci and first_ci->is_view and
					                               first_ci->is_contiguous_view and
					                               is_unit( first_ci->view_element_type );
					bool const is_char8_1d =
					  first_t and
					  ( ( is_array( first_t ) and first_t->rank == 1 and
						    is_unit( prog.types.element_of( first_t ) ) ) or
						  ( is_fixed_array( first_t ) and first_t->extents.size( ) == 1 and
						    is_unit( prog.types.element_of( first_t ) ) ) );
					bool const is_string_src = first_t == prog.string_type;
					if( is_char8_view_src or is_char8_1d or is_string_src ) {
						auto rest = daw::vector<ASTNodeExpressionPtr>( );
						for( std::size_t i = 1; i < call.params.size( ); ++i ) {
							rest.push_back( std::move( call.params[i] ) );
						}
						auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
						  std::move( call.params[0] ), "char8_view", std::move( rest ) );
						mc->line = call.line;
						mc->file = call.file;
						call.params.clear( );
						call.object_call = std::move( mc );
						return check_expr( *call.object_call, hint );
					}
				}
				if( ( ci->decl->name == "std.BitView" or
				      ci->decl->name == "std.MutableBitView" ) and
				    ast::is_system( ci->decl->file ) and not call.params.empty( ) and
				    call.params.size( ) <= 3 ) {
					bool const is_mut_req = ci->decl->name == "std.MutableBitView";
					auto const first_t = check_expr( *call.params[0], nullptr );
					if( first_t and not is_handle( first_t ) ) {
						auto const is_bit_elem = [&]( TypePtr et ) {
							return et and
							       ( is_integer( et ) or et == prog.types.get( "Byte" ) or
							         et == prog.types.get( "Char8" ) );
						};
						auto *first_ci = class_of( first_t );
						bool const is_already_bit_view =
						  first_ci and ast::is_system( first_ci->decl->file ) and
						  ( first_ci->decl->name == "std.BitView" or
						    first_ci->decl->name == "std.MutableBitView" );
						bool const is_dynamic_bitset =
						  first_ci and ast::is_system( first_ci->decl->file ) and
						  first_ci->decl->name == "std.DynamicBitset";
						bool const is_fixed_bitset =
						  first_ci and ast::is_system( first_ci->decl->file ) and
						  first_ci->decl->name.starts_with( "std.Bitset(" );
						bool const is_contiguous_view_src =
						  first_ci and first_ci->is_view and
						  first_ci->is_contiguous_view and
						  is_bit_elem( first_ci->view_element_type );
						bool const is_1d_array_src =
						  ( is_array( first_t ) and first_t->rank == 1 and
						    is_bit_elem( prog.types.element_of( first_t ) ) ) or
						  ( is_fixed_array( first_t ) and first_t->extents.size( ) == 1 and
						    is_bit_elem( prog.types.element_of( first_t ) ) );
						bool const is_scalar_src = is_bit_elem( first_t );
						if( not( is_already_bit_view or is_dynamic_bitset or
						         is_fixed_bitset or is_contiguous_view_src or
						         is_1d_array_src or is_scalar_src ) ) {
							fail( std::format( "{} cannot view a value of type {}",
							                   ci->decl->name,
							                   type_name( first_t ) ) );
						}
						auto const int64 = prog.types.get( "Int64" );
						for( std::size_t i = 1; i < call.params.size( ); ++i ) {
							require_convertible(
							  check_expr( *call.params[i], int64 ), int64, ci->decl->name );
						}
						if( is_already_bit_view or is_contiguous_view_src ) {
							fail_if( is_mut_req and not first_ci->is_mutable_view,
							         "Cannot make a MutableBitView from a read-only view" );
						} else {
							fail_if( not is_lasting( call.params[0].get( ) ),
							         std::format( "Cannot make a {} of a temporary value; "
							                      "store it in a VAR first",
							                      ci->decl->name ) );
							if( is_mut_req ) {
								auto const *root = lvalue_root( *call.params[0] );
								fail_if(
								  not root or
								    dynamic_cast<ASTNodeStatementConst const *>( root ) or
								    constant_root( *call.params[0] ),
								  "Cannot make a MutableBitView of a CONST value" );
								if( auto const *param =
								      dynamic_cast<ASTNodeStatementFunctionParam const *>(
								        root );
								    param and not param->is_mutable ) {
									fail( std::format(
									  "Cannot make a MutableBitView of read-only parameter {}",
									  param->name ) );
								}
								fail_if( view_call( call.params[0].get( ) ),
								         "Cannot make a MutableBitView of std.sys.view" );
							}
							auto const *cur = strip_brackets( call.params[0].get( ) );
							while( cur ) {
								if( auto const *id =
								      dynamic_cast<ASTNodeIdentifier const *>( cur );
								    id ) {
									if( auto const *vd =
									      dynamic_cast<ASTNodeStatementVar const *>(
									        id->declaration );
									    vd and vd->is_cache ) {
										fail( std::format( "Cannot make a {} of a CACHE VAR",
										                   ci->decl->name ) );
									}
									break;
								}
								if( auto const *ma =
								      dynamic_cast<ASTNodeExpressionMemberAccess const *>(
								        cur );
								    ma ) {
									if( ma->declaration and ma->declaration->is_cache ) {
										fail( std::format( "Cannot make a {} of a CACHE VAR",
										                   ci->decl->name ) );
									}
									cur = strip_brackets( ma->object.get( ) );
								} else if( auto const *ix =
								             dynamic_cast<ASTNodeExpressionIndex const *>(
								               cur );
								           ix ) {
									cur = strip_brackets( ix->target.get( ) );
								} else {
									break;
								}
							}
						}
						auto rest = daw::vector<ASTNodeExpressionPtr>( );
						for( std::size_t i = 1; i < call.params.size( ); ++i ) {
							rest.push_back( std::move( call.params[i] ) );
						}
						auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
						  std::move( call.params[0] ),
						  is_mut_req ? "__mutable_bit_view" : "__bit_view",
						  std::move( rest ) );
						mc->line = call.line;
						mc->file = call.file;
						mc->is_view_create = true;
						mc->is_mutable_view_create = is_mut_req;
						mc->checked_type = t;
						call.params.clear( );
						call.object_call = std::move( mc );
						return t;
					}
				}
				return check_construct( call, *ci );
			}
			if( is_vector( t ) ) {
				return check_vector_construct( call, t );
			}
			// A type name: construction, Type() or Type( value )
			fail_if(
			  call.params.size( ) > 1,
			  std::format( "{}() takes at most one argument", type_name( t ) ) );
			if( call.params.size( ) == 1 and t == prog.types.get( "CodePoint" ) and
			    check_expr( *call.params[0], t ) == prog.string_type ) {
				// CodePoint( "a" ): the only code point of a string
				call.target = resolve_call(
				  "__CodePointOf", false, { call.params[0].get( ) }, nullptr );
				return t;
			}
			if( call.params.size( ) == 1 ) {
				require_convertible( check_expr( *call.params[0], t ),
				                     t,
				                     std::format( "{}()", type_name( t ) ) );
			} else if( auto *ci = is_fixed_array( t )
			                        ? class_of( prog.types.in_place( t ) )
			                        : nullptr;
			           ci ) {
				ensure_members_for_construction( *ci );
				fail_if( not ci->has_default_constructor,
				         std::format( "{}() makes its elements, and CLASS {} has no "
				                      "constructor that takes no "
				                      "arguments",
				                      type_name( t ),
				                      ci->decl->name ) );
				ensure_lifetime( *ci, true );
			}
			return t;
		}
		if( function_alias( call.identifier ) == "std.simd.shuffle" ) {
			return check_shuffle( call );
		}
		if( function_alias( call.identifier ) == "std.compile.read_file" ) {
			return check_compile_read_file( call );
		}
		if( function_alias( call.identifier ) == "std.make_dispatch_table" ) {
			return check_make_dispatch_table( call, false );
		}
		if( function_alias( call.identifier ) ==
		    "std.make_dispatch_table_with_default" ) {
			return check_make_dispatch_table( call, true );
		}
		if( function_alias( call.identifier ) == "std.target.has" ) {
			auto const *feature = call.params.size( ) == 1
			                        ? dynamic_cast<ASTNodeExpressionValueString *>(
			                            call.params[0].get( ) )
			                        : nullptr;
			fail_if( not feature,
			         "std.target.has needs a feature's name, as a string literal" );
			(void)check_expr( *call.params[0], nullptr );
			auto const has = options and options->has_feature
			                   ? options->has_feature( feature->value )
			                   : std::optional<bool>( );
			fail_if( not has,
			         std::format( "\"{}\" is not a feature of any CPU LLVM knows",
			                      feature->value ) );
			call.constant_result = *has;
			return prog.types.get( "Boolean" );
		}
		take_type_args( call.params, call.type_args );
		auto args = std::vector<ASTNodeExpression *>( );
		for( auto &p : call.params ) {
			args.push_back( p.get( ) );
		}
		(void)hint;
		// Inside a member function, a member function's name calls it on self
		auto const found = lookup( call.identifier, NameUse::Call );
		if( found.kind == found_name::Kind::Method ) {
			call.target =
			  resolve_method( *found.cls, call.identifier, args, call.type_args );
			return call.target->checked_result_type;
		}
		// In a lambda, on the self it captured
		{
			if( found.kind == found_name::Kind::CapturedMethod ) {
				auto me = daw::make_unique<ASTNodeIdentifier>( "self" );
				me->line = call.line;
				me->file = call.file;
				auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
				  std::move( me ), call.identifier, std::move( call.params ) );
				call.params = daw::vector<ASTNodeExpressionPtr>( );
				mc->type_args = std::move( call.type_args );
				call.type_args = daw::vector<ast::TypeArgument>( );
				mc->line = call.line;
				mc->file = call.file;
				call.object_call = std::move( mc );
				return check_expr( *call.object_call, hint );
			}
		}
		auto *target =
		  resolve_call( call.identifier, false, args, nullptr, call.type_args );
		apply_implicit_conversions( call.params, *target );
		args.clear( );
		for( auto &p : call.params ) {
			args.push_back( p.get( ) );
		}
		if( auto const known = predicate_result( *target ); known ) {
			call.constant_result = known;
			call.known_from_types = true;
		}
		call.target = specialize( *target, args );
		fail_if(
		  call.target->intrinsic == "will_write_promise" and
		    statement_expression != &call,
		  "std.optimization.will_write_promise must be a standalone statement" );
		return call.target->checked_result_type;
	}
	// ************************************************************
	// Arrays
	// ************************************************************
	/// The type of each lane of a vector, or the type itself for any other
	TypePtr checker::lane_type( TypePtr t ) {
		return t and is_vector( t ) ? prog.types.get( vector_element_name( t ) )
		                            : t;
	}
	/// The mask a comparison of vectors of t's lanes gives
	TypePtr checker::mask_type( TypePtr t ) {
		return prog.types.get( std::format(
		  "{}Booleanx{}", vector_namespace, get_type_info( t ).lanes ) );
	}
	bool checker::is_mask( TypePtr t ) {
		return t and is_vector( t ) and lane_kind( t ) == TypeKind::Boolean;
	}
	/// Type( ... ) for a vector type: every lane zero, one value for every
	/// lane, a value for each lane, or Type( values, index ), the lanes from
	/// values[index] on
	/// Whether lanes can be loaded from and stored to t: an array or a fixed
	/// array with one size
	bool checker::holds_lanes( TypePtr t ) {
		return ( is_array( t ) and t->rank == 1 ) or
		       ( is_fixed_array( t ) and t->extents.size( ) == 1 );
	}
	TypePtr checker::lane_source_element( TypePtr t, bool for_store ) {
		if( not t ) {
			return nullptr;
		}
		if( holds_lanes( t ) ) {
			return prog.types.element_of( t );
		}
		if( auto const *ci = class_of( t );
		    ci and ci->is_view and ci->is_contiguous_view ) {
			if( for_store and not ci->is_mutable_view ) {
				return nullptr;
			}
			return ci->view_element_type;
		}
		return nullptr;
	}
	TypePtr checker::check_vector_construct( ASTNodeExpressionFunctionCall &call,
	                                         TypePtr t ) {
		auto const lanes = get_type_info( t ).lanes;
		auto const lane = lane_type( t );
		auto const name = type_name( t );
		if( call.params.empty( ) ) {
			return t;
		}
		if( call.params.size( ) == 2 ) {
			if( auto from = check_expr( *call.params[0], nullptr ); from ) {
				auto const *ci = class_of( from );
				bool const is_container =
				  is_array( from ) or is_fixed_array( from ) or ( ci and ci->is_view );
				if( is_container ) {
					auto const elem = lane_source_element( from, false );
					// Text and bytes load as the numbers they hold
					bool const bytes = lane == prog.types.get( "UInt8" );
					bool const holds_bytes =
					  elem and ( get_type_info( elem ).kind == TypeKind::Char8 or
					             get_type_info( elem ).kind == TypeKind::Byte );
					fail_if( not elem or
					           ( elem != lane and not( bytes and holds_bytes ) ),
					         std::format( "{}( values, index ) needs a 1-D array or "
					                      "contiguous view of {}{}, not a {}",
					                      name,
					                      type_name( lane ),
					                      bytes ? ", Char8 or Byte" : "",
					                      type_name( from ) ) );
					check_int64( *call.params[1], "The index" );
					return t;
				}
			}
		}
		if( call.params.size( ) == 1 ) {
			auto value = check_expr( *call.params[0], lane );
			require_convertible(
			  value, t, std::format( "The value of {}( )", name ) );
			return t;
		}
		fail_if( call.params.size( ) != lanes,
		         std::format(
		           "{}( ) takes a value for each of its {} lanes, one value for "
		           "all of them, or an array and an index; it was given {} values",
		           name,
		           lanes,
		           call.params.size( ) ) );
		for( std::size_t n = 0; n < lanes; ++n ) {
			require_convertible( check_expr( *call.params[n], lane ),
			                     lane,
			                     std::format( "Lane {} of {}( )", n, name ) );
		}
		return t;
	}
	/// std.simd.shuffle( v, lanes... ) or shuffle( a, b, lanes... ): a vector of
	/// the given lanes, which are constants
	TypePtr checker::check_shuffle( ASTNodeExpressionFunctionCall &call ) {
		fail_if( call.params.size( ) < 2,
		         "std.simd.shuffle needs a vector, or two of the same type, and "
		         "the lanes to take" );
		auto const first = check_expr( *call.params[0], nullptr );
		fail_if( not first or not is_vector( first ),
		         std::format( "std.simd.shuffle needs a vector, not a {}",
		                      type_name( first ) ) );
		auto const lanes = get_type_info( first ).lanes;
		auto start = std::size_t{ 1 };
		if( auto const second = check_expr( *call.params[1], nullptr );
		    second and is_vector( second ) ) {
			fail_if(
			  second != first,
			  std::format(
			    "std.simd.shuffle takes two vectors of the same type, not {} and {}",
			    type_name( first ),
			    type_name( second ) ) );
			call.shuffles_two = true;
			start = 2;
		}
		auto const available = call.shuffles_two ? lanes * 2U : lanes;
		call.lane_order.clear( );
		for( auto n = start; n < call.params.size( ); ++n ) {
			check_int64( *call.params[n], "A lane of std.simd.shuffle" );
			auto const k = constant_value( *call.params[n] );
			fail_if( not k or not std::holds_alternative<__int128>( *k ),
			         "The lanes of std.simd.shuffle must be constants" );
			auto const lane = std::get<__int128>( *k );
			fail_if( lane < 0 or lane >= static_cast<__int128>( available ),
			         std::format( "Lane {} is out of range: std.simd.shuffle of {} "
			                      "{} has lanes 0 to {}",
			                      static_cast<long long>( lane ),
			                      call.shuffles_two ? "two" : "a",
			                      type_name( first ),
			                      available - 1U ) );
			call.lane_order.push_back( static_cast<int>( lane ) );
		}
		auto const name = std::format( "{}{}x{}",
		                               vector_namespace,
		                               vector_element_name( first ),
		                               call.lane_order.size( ) );
		auto info = type_info{ TypeKind::Boolean, 0 };
		fail_if(
		  call.lane_order.empty( ) or not builtin_type_info( name, info ),
		  std::format(
		    "std.simd.shuffle gives a vector, so it takes a power of two lanes, at "
		    "least 2 and at most 512 bits; {} lanes of {} is not one",
		    call.lane_order.size( ),
		    vector_element_name( first ) ) );
		return prog.types.get( name );
	}
	bool checker::is_embedded_file( ASTNodeExpression const &e ) {
		auto const *inner = &e;
		while( auto const *b =
		         dynamic_cast<ASTNodeExpressionBracketed const *>( inner ) ) {
			inner = b->expression.get( );
		}
		auto const *call =
		  dynamic_cast<ASTNodeExpressionFunctionCall const *>( inner );
		return call and call->embedded_file.has_value( );
	}
	/// std.compile.read_file( T, path {, endian} ): embeds a file's contents at
	/// compile time into read-only data
	TypePtr
	checker::check_compile_read_file( ASTNodeExpressionFunctionCall &call ) {
		take_type_args( call.params, call.type_args );
		auto const target_type = type_at( call.type_args, 0 );
		fail_if( not target_type or call.type_args.size( ) != 1,
		         "std.compile.read_file needs a type as its first argument, such "
		         "as Byte[], Char8[], "
		         "String, or Int64[]" );
		bool const is_string = target_type == prog.string_type;
		bool is_utf8 = is_string;
		std::size_t elem_bytes = 1U;
		bool needs_endian = false;
		if( not is_string ) {
			fail_if(
			  not is_array( target_type ) or target_type->rank != 1,
			  std::format(
			    "std.compile.read_file does not support {}.  Use String, Char8[], "
			    "Byte[], or a 1-D array of integers or floats",
			    type_name( target_type ) ) );
			auto const elem = prog.types.element_of( target_type );
			auto const info = get_type_info( elem );
			switch( info.kind ) {
			case TypeKind::Byte:
				elem_bytes = 1U;
				break;
			case TypeKind::Char8:
				elem_bytes = 1U;
				is_utf8 = true;
				break;
			case TypeKind::SignedInteger:
			case TypeKind::UnsignedInteger:
				elem_bytes = info.bits / 8U;
				needs_endian = elem_bytes > 1U;
				break;
			case TypeKind::Float:
				elem_bytes = info.bits / 8U;
				needs_endian = true;
				break;
			default:
				fail( std::format(
				  "std.compile.read_file does not support {}.  Use String, Char8[], "
				  "Byte[], or a 1-D array of integers or floats",
				  type_name( target_type ) ) );
			}
		}
		if( needs_endian ) {
			fail_if(
			  call.params.size( ) != 2,
			  std::format(
			    "std.compile.read_file for {} needs a path and a std.Endian byte "
			    "order, "
			    "e.g. std.compile.read_file( {}, \"file.bin\", std.Endian.little )",
			    type_name( target_type ),
			    type_name( target_type ) ) );
		} else {
			fail_if( call.params.size( ) != 1,
			         std::format(
			           "std.compile.read_file for {} takes a path and no byte order",
			           type_name( target_type ) ) );
		}
		auto const path_type = check_expr( *call.params[0], prog.string_type );
		fail_if( path_type != prog.string_type,
		         std::format( "std.compile.read_file needs a String path, not a {}",
		                      type_name( path_type ) ) );
		auto const path_opt = constant_text( *call.params[0] );
		fail_if( not path_opt,
		         "The path given to std.compile.read_file must be a compile-time "
		         "String constant" );
		fail_if( path_opt->empty( ),
		         "std.compile.read_file needs a non-empty path" );
		std::int64_t endian = 0;
		if( needs_endian ) {
			auto const endian_type = prog.types.find( "std.Endian", 0 );
			auto const actual_type = check_expr( *call.params[1], endian_type );
			fail_if(
			  actual_type != endian_type,
			  std::format(
			    "std.compile.read_file needs a std.Endian byte order, not a {}",
			    type_name( actual_type ) ) );
			auto const endian_val = constant_value( *call.params[1] );
			fail_if( not endian_val or
			           not std::holds_alternative<__int128>( *endian_val ),
			         "The std.Endian argument of std.compile.read_file must be a "
			         "compile-time constant" );
			endian = static_cast<std::int64_t>( std::get<__int128>( *endian_val ) );
			fail_if( endian < 0 or endian > 2,
			         "Invalid std.Endian value in std.compile.read_file" );
		}
		auto const requested = std::filesystem::path( *path_opt );
		auto resolved = std::filesystem::path( );
		auto ec = std::error_code( );
		if( requested.is_absolute( ) ) {
			fail_if(
			  options and options->embed_no_absolute,
			  std::format(
			    "std.compile.read_file: absolute path \"{}\" is not allowed with "
			    "--embed-no-absolute",
			    *path_opt ) );
			if( std::filesystem::is_regular_file( requested, ec ) and not ec ) {
				resolved = requested;
			}
		} else {
			if( options and options->files and not ast::is_system( call.file ) ) {
				auto const &src_path = options->files->file( call.file ).path;
				if( not src_path.empty( ) ) {
					auto const beside =
					  std::filesystem::path( src_path ).parent_path( ) / requested;
					ec.clear( );
					if( std::filesystem::is_regular_file( beside, ec ) and not ec ) {
						resolved = beside;
					}
				}
			}
			if( resolved.empty( ) and options ) {
				for( auto const &dir : options->embed_dirs ) {
					auto const candidate = std::filesystem::path( dir ) / requested;
					ec.clear( );
					if( std::filesystem::is_regular_file( candidate, ec ) and not ec ) {
						resolved = candidate;
						break;
					}
				}
			}
		}
		fail_if(
		  resolved.empty( ),
		  std::format( "std.compile.read_file cannot find \"{}\"", *path_opt ) );
		auto in = std::ifstream( resolved, std::ios::binary | std::ios::ate );
		fail_if(
		  not in,
		  std::format( "std.compile.read_file cannot open \"{}\"", *path_opt ) );
		auto const end_pos = in.tellg( );
		fail_if(
		  end_pos < 0,
		  std::format( "std.compile.read_file cannot read \"{}\"", *path_opt ) );
		auto bytes = std::string( static_cast<std::size_t>( end_pos ), '\0' );
		if( not bytes.empty( ) ) {
			in.seekg( 0 );
			in.read( bytes.data( ), static_cast<std::streamsize>( bytes.size( ) ) );
			fail_if(
			  not in,
			  std::format( "std.compile.read_file cannot read \"{}\"", *path_opt ) );
		}
		if( is_utf8 ) {
			for( std::size_t off = 0; off < bytes.size( ); ) {
				auto const cp =
				  unicode::first_code_point( std::string_view( bytes ).substr( off ) );
				fail_if(
				  cp.length == 0,
				  std::format(
				    "std.compile.read_file: \"{}\" is not valid UTF-8 at byte {} "
				    "(use Byte[] for binary data)",
				    *path_opt,
				    off ) );
				off += cp.length;
			}
		}
		bool is_ascii = false;
		if( is_string ) {
			is_ascii = bytes.find( "\r\n" ) == std::string::npos;
			for( char const c : bytes ) {
				is_ascii = is_ascii and static_cast<unsigned char>( c ) < 0x80U;
			}
		}
		if( elem_bytes > 1U ) {
			fail_if(
			  bytes.size( ) % elem_bytes != 0,
			  std::format(
			    "std.compile.read_file: \"{}\" is {} bytes, which is not a multiple "
			    "of {} ({} bytes)",
			    *path_opt,
			    bytes.size( ),
			    type_name( prog.types.element_of( target_type ) ),
			    elem_bytes ) );
		}
		call.embedded_file = prog.embedded_files.size( );
		prog.embedded_files.push_back( embedded_file{
		  resolved.string( ), std::move( bytes ), target_type, endian, is_ascii } );
		if( is_array( target_type ) ) {
			prog.borrowed_arrays.insert( target_type );
		}
		return target_type;
	}
	/// An operator with a vector operand: each lane is combined with the
	/// same lane of the other operand, or with the other operand when it is
	/// a number
	TypePtr checker::check_vector_operator( std::string const &name, TypePtr l,
	                                        TypePtr r, bool bitwise, bool shift,
	                                        bool comparison ) {
		auto const describe =
		  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
		if( shift ) {
			fail_if( not is_vector( l ) or not lane_is_integer( l ) or
			           not( r == l or ( not is_vector( r ) and is_integer( r ) ) ),
			         "A vector shift needs integer lanes, shifted by an integer or a "
			         "vector of "
			         "the same type: " +
			           describe );
			return l;
		}
		auto common = common_type( l, r );
		fail_if( not common,
		         std::format(
		           "Cannot combine {}.  A number combines with each lane of a "
		           "vector its type widens to, and vectors combine with their own "
		           "type; use AS",
		           describe ) );
		if( is_mask( common ) ) {
			fail_if(
			  not comparison or ( name != "=" and name != "<>" ),
			  "Masks combine with AND, OR, XOR and NOT, and compare with = and <>: " +
			    describe );
			return common;
		}
		if( comparison ) {
			return mask_type( common );
		}
		fail_if( bitwise and not lane_is_integer( common ),
		         "Bitwise operators need integers: " + describe );
		return common;
	}
	/// An index, count or size: an Int64
	void checker::check_int64( ASTNodeExpression &e, std::string_view what ) {
		auto const int64 = prog.types.get( "Int64" );
		require_convertible( check_expr( e, int64 ), int64, what );
	}
	std::uint64_t checker::check_alignment( ASTNodeExpression &e,
	                                        std::string_view what ) {
		check_int64( e, what );
		auto const alignment = constant_extent( e );
		if( not alignment or *alignment <= 0 or
		    ( *alignment & ( *alignment - 1 ) ) != 0 ) {
			fail(
			  std::format( "{} must be a positive constant power of two", what ) );
		}
		return static_cast<std::uint64_t>( *alignment );
	}
	std::optional<std::uint64_t>
	checker::array_alignment_request( ASTNodeExpression const &e ) {
		auto const *arg = strip_brackets( &e );
		if( auto const *call = dynamic_cast<ASTNodeExpressionCall const *>( arg );
		    call and not call->object_call ) {
			arg = call->callee.get( );
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( arg );
		    ix and ix->created_element ) {
			return ix->requested_alignment;
		}
		if( dynamic_cast<ASTNodeExpressionArrayLiteral const *>( arg ) ) {
			return 0;
		}
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( arg );
		auto const *var =
		  id ? dynamic_cast<ASTNodeStatementVar const *>( id->declaration )
		     : nullptr;
		if( var and not prog.member_of.contains( var ) ) {
			return var->rhs ? array_alignment_request( *var->rhs )
			                : std::optional<std::uint64_t>( 0 );
		}
		return std::nullopt;
	}
	void checker::check_array_assignment_alignment(
	  TypePtr t, ASTNodeExpression const &left, ASTNodeExpression const &right ) {
		if( not options->malloc_alignment ) {
			return;
		}
		auto const to = array_alignment_request( left );
		auto const from = array_alignment_request( right );
		if( to and from and *to != *from ) {
			auto const ordinary =
			  std::max( *options->malloc_alignment,
			            type_alignment( prog.types.element_of( t ) ) );
			auto const destination = std::max( ordinary, *to );
			auto const source = std::max( ordinary, *from );
			fail_if( destination != source,
			         std::format( "Cannot assign a {}-byte-aligned array buffer to a "
			                      "{}-byte-aligned array buffer",
			                      source,
			                      destination ) );
		}
	}
	/// Whether a name refers to a variable, parameter, CONST or member, which
	/// hides a type of the same name
	/// Whether a class's objects can be called: it has an OPERATOR () or is a
	/// dispatch table
	bool checker::has_call_operator( class_info const &ci ) {
		return ci.is_dispatch_table or std::any_of( ci.methods.begin( ),
		                                            ci.methods.end( ),
		                                            []( auto const *f ) {
			                                            return f->name == "()";
		                                            } );
	}
	/// std.make_dispatch_table( h0, h1, ... ) /
	/// std.make_dispatch_table_with_default( fallback, h0, h1, ... ): creates a
	/// non-escaping local dispatch table of macro lambdas
	TypePtr
	checker::check_make_dispatch_table( ASTNodeExpressionFunctionCall &call,
	                                    bool with_default ) {
		auto const *fn_name = with_default ? "std.make_dispatch_table_with_default"
		                                   : "std.make_dispatch_table";
		fail_if( not ctx,
		         std::format( "{} can only be used inside a function", fn_name ) );
		fail_if( with_default ? call.params.size( ) < 2U : call.params.empty( ),
		         with_default
		           ? "std.make_dispatch_table_with_default needs a default MACRO "
		             "handler and at least one positional MACRO handler"
		           : "std.make_dispatch_table needs at least one MACRO handler" );
		auto handler_types = std::vector<TypePtr>( );
		handler_types.reserve( call.params.size( ) );
		for( std::size_t i = 0; i < call.params.size( ); ++i ) {
			auto const t = check_expr( *call.params[i], nullptr );
			auto const *hci = t ? class_of( t ) : nullptr;
			fail_if( not hci or not hci->is_lambda or hci->methods.empty( ) or
			           not hci->methods.front( )->is_macro,
			         std::format( "{} handler {} must be a MACRO lambda, not {}",
			                      fn_name,
			                      i,
			                      t ? type_name( t ) : std::string( "void" ) ) );
			handler_types.push_back( t );
		}
		auto const loc_line = call.line ? call.line : impl::error_location.line;
		auto const loc_file = call.line ? call.file : impl::error_location.file;
		auto name = ast::is_prelude( loc_file )
		              ? std::format( "dispatch table at prelude line {}", loc_line )
		            : ast::is_system( loc_file )
		              ? std::format( "dispatch table at {} line {}",
		                             options->files->unit_of( loc_file ).name,
		                             loc_line )
		              : "dispatch table at " + line_name( loc_line, loc_file );
		auto const count = ++lambdas_on_line[name];
		if( count > 1 ) {
			name += std::format( " #{}", count );
		}
		auto c = daw::make_unique<ASTNodeStatementClass>( name );
		c->line = call.line;
		c->file = call.file;
		c->enclosing = class_around( );
		for( std::size_t i = 0; i < handler_types.size( ); ++i ) {
			auto m = daw::make_unique<ASTNodeStatementVar>(
			  daw::make_unique<ASTNodeIdentifier>( std::format( "_h{}", i ) ),
			  ASTNodeExpressionTypeNamePtr( ) );
			m->line = call.line;
			m->file = call.file;
			m->checked_type = handler_types[i];
			c->append_variable( std::move( m ) );
		}
		auto &decl = *c;
		prog.function_classes.push_back( std::move( c ) );
		register_class( decl );
		auto const t = find_type( decl.name, 0 );
		auto &ci = prog.classes.at( t );
		ci.is_dispatch_table = true;
		ci.has_dispatch_default = with_default;
		collect_class( ci );
		member_states[&ci] = CheckState::Done;
		for( std::size_t i = 0; i < ci.members.size( ); ++i ) {
			ci.members[i]->checked_type = handler_types[i];
			ensure_lifetime( *class_of( handler_types[i] ), false );
		}
		ci.has_default_constructor = false;
		(void)compute_needs_destroy( ci );
		ci.copyable = false;
		ci.not_copyable_reason = "a dispatch table cannot be copied";
		call.is_dispatch_table_create = true;
		return t;
	}
	/// The lambda class a function belongs to, or null
	class_info const *
	checker::lambda_class_of( ASTNodeStatementFunctionUser const &f ) const {
		if( not f.owner ) {
			return nullptr;
		}
		auto const t = prog.types.find( f.owner->name, 0 );
		auto const it = t ? prog.classes.find( t ) : prog.classes.end( );
		return it != prog.classes.end( ) and it->second.is_lambda ? &it->second
		                                                          : nullptr;
	}
	/// The lambda class of a type, or null
	class_info const *checker::lambda_class_of( TypePtr t ) const {
		auto const it = t ? prog.classes.find( t ) : prog.classes.end( );
		return it != prog.classes.end( ) and it->second.is_lambda ? &it->second
		                                                          : nullptr;
	}
	/// Whether a value of the type refers to variables: a lambda that
	/// captures some, or an array of them.  Such a value is copied, never
	/// moved, so that only the lambda made where the variables are refers
	/// to them, and every copy has its own
	bool checker::holds_captures( TypePtr t ) const {
		if( not t ) {
			return false;
		}
		if( is_array( t ) or is_fixed_array( t ) ) {
			return holds_captures( prog.types.element_of( t ) );
		}
		auto const *lc = lambda_class_of( t );
		return lc and not lc->captures.empty( );
	}
	/// FUNCTION( params ) ...: an object of a class of its own, with the
	/// function as its OPERATOR ().  It refers to each variable of the
	/// function it is in that its body names, so that it and the function
	/// use the same variable
	TypePtr checker::check_lambda( ASTNodeExpressionLambda &l ) {
		if( l.lambda_class ) {
			return find_type( l.lambda_class->name, 0 );
		}
		// The names its body uses and declares, found by copying it
		auto names = ast::name_collector( );
		{
			auto *saved = std::exchange( ast::collecting_names, &names );
			try {
				(void)l.function->body->clone( );
				for( auto const &c : l.function->contracts ) {
					if( c.condition ) {
						(void)c.condition->clone( );
					}
					for( auto const &a : c.message_args ) {
						if( a ) {
							(void)a->clone( );
						}
					}
				}
			} catch( ... ) {
				ast::collecting_names = saved;
				throw;
			}
			ast::collecting_names = saved;
		}
		for( auto const &param : l.function->params ) {
			names.declared.insert( param->name );
		}
		// A member function's name calls it on self, so self is captured
		{
			auto *sc = ctx ? self_class( ) : nullptr;
			auto used = std::vector<std::string>( );
			for( auto const &name : names.used ) {
				bool const method = sc and not names.declared.contains( name ) and
				                    not find_local( name ) and
				                    has_method( *sc, name ) and
				                    sees_member( *sc, name );
				used.push_back( method ? std::string( "self" ) : name );
			}
			names.used = std::move( used );
		}
		auto captures = std::vector<lambda_capture>( );
		auto constants = std::vector<ASTNodeStatementConst const *>( );
		auto seen = std::set<std::string>( );
		for( auto const &name : names.used ) {
			if( not ctx or names.declared.contains( name ) or
			    not seen.insert( name ).second ) {
				continue;
			}
			if( auto const *constant =
			      dynamic_cast<ASTNodeStatementConst const *>( find_local( name ) );
			    constant ) {
				constants.push_back( constant );
				continue;
			}
			auto *ci = current_class( );
			bool const captured =
			  is_me( name ) ? ci != nullptr or find_local( name ) != nullptr
			                : find_local( name ) != nullptr or
				                  ( ci and find_member( *ci, name ) != nullptr and
				                    sees_member( *ci, name ) );
			if( not captured ) {
				continue;
			}
			auto source = daw::make_unique<ASTNodeIdentifier>( name );
			source->line = l.line;
			source->file = l.file;
			auto const t = check_expr( *source, nullptr );
			fail_if( not t,
			         std::format( "The lambda cannot capture {}, which has no value",
			                      name ) );
			auto decl = daw::make_unique<ASTNodeStatementFunctionParam>( name );
			decl->is_mutable = true;
			decl->checked_type = t;
			decl->line = l.line;
			decl->file = l.file;
			++captured_variables[source->declaration];
			captures.push_back(
			  lambda_capture{ std::move( decl ), std::move( source ) } );
		}
		auto name = ast::is_prelude( l.file )
		              ? std::format( "lambda at prelude line {}", l.line )
		            : ast::is_system( l.file )
		              ? std::format( "lambda at {} line {}",
		                             options->files->unit_of( l.file ).name,
		                             l.line )
		              : "lambda at " + line_name( l.line, l.file );
		auto const count = ++lambdas_on_line[name];
		if( count > 1 ) {
			name += std::format( " #{}", count );
		}
		// It can name the types that what it is in was made for
		if( ctx ) {
			l.function->type_bindings = ctx->function->type_bindings;
		} else if( outer_bindings ) {
			l.function->type_bindings = *outer_bindings;
		}
		auto c = daw::make_unique<ASTNodeStatementClass>( name );
		c->line = l.line;
		c->file = l.file;
		c->enclosing = class_around( );
		c->append_operator( daw::make_unique<ASTNodeStatementOperator>(
		  clone_node( l.function ), 0U ) );
		auto &decl = *c;
		prog.function_classes.push_back( std::move( c ) );
		register_class( decl );
		auto const t = find_type( decl.name, 0 );
		auto &ci = prog.classes.at( t );
		ci.is_lambda = true;
		ci.captures = std::move( captures );
		ci.constants = std::move( constants );
		collect_class( ci );
		for( auto *f : class_functions( ci ) ) {
			prepare_signature( *f );
		}
		classify_constructors( ci );
		if( not ci.captures.empty( ) ) {
			// Only the lambda expression makes one
			ci.has_default_constructor = false;
		}
		ensure_members( ci );
		(void)compute_needs_destroy( ci );
		(void)compute_copyable( ci );
		lambda_made_in[&decl] = ctx ? ctx->function : nullptr;
		l.lambda_class = &decl;
		// A function whose parameters all have types is checked here, where
		// its errors belong
		if( auto *op = ci.methods.front( ); not op->is_generic( ) ) {
			ensure_checked( *op );
		}
		return t;
	}
	/// Whether a lambda's function, or any typed copy of it, changes the
	/// variable it captures as capture
	bool checker::lambda_changes(
	  class_info const &lc, ASTNodeStatementFunctionParam const *capture ) const {
		if( auto it = capture_changes.find( capture );
		    it != capture_changes.end( ) ) {
			return it->second;
		}
		if( not capture_changes_in_progress.insert( capture ).second ) {
			// A lambda used in its own function
			return false;
		}
		bool result = false;
		for( auto const *f : prog.functions ) {
			if( f->owner == lc.decl and changes( f->body.get( ), capture, *f ) ) {
				result = true;
				break;
			}
		}
		capture_changes_in_progress.erase( capture );
		capture_changes[capture] = result;
		return result;
	}
	/// A FUNCTION's name used as a value: an object of a CLASS with no
	/// members, whose OPERATOR ()( ...args ) calls the function.  The call's
	/// arguments choose among its overloads, as a call by name does
	TypePtr checker::function_object( std::string const &name,
	                                  ASTNode const &where ) {
		if( auto it = function_objects.find( name );
		    it != function_objects.end( ) ) {
			return it->second;
		}
		// Its nodes are at the name's line, or the statement's when the name
		// has none, so that the debugger has a line for its calls
		auto const line = where.line != 0 ? where.line : impl::error_location.line;
		auto const file = where.line != 0 ? where.file : impl::error_location.file;
		auto locate_here = [&]( ASTNode &n ) {
			n.line = line;
			n.file = file;
		};
		auto c = daw::make_unique<ASTNodeStatementClass>( "function " + name );
		auto f = daw::make_unique<ASTNodeStatementFunctionUser>( "()" );
		auto param = daw::make_unique<ASTNodeStatementFunctionParam>( "args" );
		param->is_pack = true;
		locate_here( *param );
		f->params.push_back( std::move( param ) );
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back( daw::make_unique<ASTNodeExpressionPackForward>( "args" ) );
		locate_here( *args.back( ) );
		auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  name, std::move( args ) );
		locate_here( *call );
		auto ret = daw::make_unique<ASTNodeStatementReturn>( std::move( call ) );
		locate_here( *ret );
		f->body = daw::make_unique<ASTNodeBlock>( );
		f->body->append( std::move( ret ) );
		locate_here( *f );
		f->end_line = line;
		c->append_operator(
		  daw::make_unique<ASTNodeStatementOperator>( std::move( f ), 0U ) );
		locate_here( *c );
		auto &decl = *c;
		prog.function_classes.push_back( std::move( c ) );
		register_class( decl );
		auto const t = find_type( decl.name, 0 );
		auto &ci = prog.classes.at( t );
		collect_class( ci );
		for( auto *member : class_functions( ci ) ) {
			prepare_signature( *member );
		}
		classify_constructors( ci );
		ensure_members( ci );
		(void)compute_needs_destroy( ci );
		(void)compute_copyable( ci );
		function_objects[name] = t;
		return t;
	}
	/// Whether a FUNCTION, or a DECLAREd one, has the name
	bool checker::is_function_name( std::string_view name ) const {
		return std::any_of(
		  callables.begin( ), callables.end( ), [&]( callable const &c ) {
			  return not c.is_operator and c.name == name and
			         not is_hidden( *c.function );
		  } );
	}
	/// object( args ) as the method call object.()( args ), which takes the
	/// arguments
	ASTNodeExpressionPtr
	checker::object_call( ASTNodeExpressionPtr object,
	                      daw::vector<ASTNodeExpressionPtr> &args,
	                      ASTNode const &where ) {
		auto result = daw::make_unique<ASTNodeExpressionMethodCall>(
		  std::move( object ), "()", std::move( args ) );
		args = daw::vector<ASTNodeExpressionPtr>( );
		result->line = where.line;
		result->file = where.file;
		return result;
	}
	bool checker::names_a_value( std::string const &name ) {
		if( find_local( name ) or find_global( name ) ) {
			return true;
		}
		auto *ci = current_class( );
		return ci and find_member( *ci, name ) != nullptr and
		       sees_member( *ci, name );
	}
	/// The element of a class's pack member that an index is for, or nothing
	/// when the class has no such [].  It has to be a constant, as each element
	/// has its own type
	std::optional<__int128>
	checker::pack_index( class_info &ci,
	                     std::vector<ASTNodeExpression *> const &indices ) {
		if( ci.getters.empty( ) or ci.getters.front( )->pack_index < 0 or
		    indices.size( ) != 1 ) {
			return std::nullopt;
		}
		check_int64( *indices[0], "An index" );
		auto const k = constant_extent( *indices[0] );
		fail_if( not k,
		         std::format( "The index of an element of {} has to be a "
		                      "constant, as each has its own type",
		                      ci.decl->name ) );
		fail_if( *k < 0 or *k >= static_cast<__int128>( ci.getters.size( ) ),
		         std::format( "Index {} is out of range: {} has {} element{}",
		                      static_cast<long long>( *k ),
		                      ci.decl->name,
		                      ci.getters.size( ),
		                      ci.getters.size( ) == 1 ? "" : "s" ) );
		return *k;
	}
	/// The OPERATOR [] of a class that obj[indices] calls
	ASTNodeStatementFunctionUser *
	checker::resolve_getter( class_info &ci, ASTNodeExpressionIndex &ix ) {
		auto args = std::vector<ASTNodeExpression *>( );
		for( auto &i : ix.indices ) {
			args.push_back( i.get( ) );
		}
		auto const element = pack_index( ci, args );
		auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
		for( auto *f : ci.getters ) {
			if( accepts_count( *f, args.size( ) ) and
			    ( not element or f->pack_index == *element ) ) {
				candidates.push_back( f );
			}
		}
		fail_if( candidates.empty( ),
		         std::format( "CLASS {} has no OPERATOR [] taking {} index{}",
		                      ci.decl->name,
		                      args.size( ),
		                      args.size( ) == 1 ? "" : "es" ) );
		auto *target = resolve_among(
		  ci.decl->name + ".[]", "OPERATOR", candidates, args, nullptr );
		check_access(
		  target->access, ci, std::format( "OPERATOR [] of {}", ci.decl->name ) );
		return target;
	}
	/// The OPERATOR []= that writes back what getter gives: the one that
	/// takes the same index types and a value of the element type.  Null
	/// when there is none
	ASTNodeStatementFunctionUser const *
	checker::find_setter( class_info &ci,
	                      ASTNodeStatementFunctionUser const &getter ) {
		auto types = std::vector<TypePtr>( );
		for( auto const &param : getter.params ) {
			types.push_back( param->checked_type );
		}
		types.push_back( getter.checked_result_type );
		for( auto *f : ci.setters ) {
			if( f->params.size( ) != types.size( ) or
			    f->pack_index != getter.pack_index ) {
				continue;
			}
			bool matches = true;
			for( std::size_t n = 0; n < types.size( ) and matches; ++n ) {
				matches =
				  not f->params[n]->type or f->params[n]->checked_type == types[n];
			}
			if( not matches ) {
				continue;
			}
			if( f->is_generic( ) ) {
				return instantiate( *f, types );
			}
			ensure_checked( *f );
			return f;
		}
		return nullptr;
	}
	/// Whether an expression goes through an element of a class, which is a
	/// copy made by its OPERATOR []
	bool checker::through_class_element( ASTNodeExpression const &e ) {
		if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
		    b ) {
			return through_class_element( *b->expression );
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e );
		    m ) {
			return through_class_element( *m->object );
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
		    ix and not ix->created_element ) {
			return ix->getter or through_class_element( *ix->target );
		}
		if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
			if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>(
			      id->declaration );
			    fe ) {
				return fe->getter or ( fe->group_is_variable and
				                       through_class_element( *fe->group ) );
			}
		}
		return false;
	}
	/// Type[count] creates an array, otherwise array[index] is an element.
	/// with_args is set when the creation is followed by constructor
	/// arguments, Type[count]( args )
	TypePtr checker::check_index( ASTNodeExpressionIndex &ix, bool with_args ) {
		{
			if( auto element = named_type( *ix.target ); element ) {
				if( ix.alignment ) {
					ix.requested_alignment =
					  check_alignment( *ix.alignment, "Array alignment" );
				}
				for( auto &count : ix.indices ) {
					check_int64( *count, "The number of elements" );
				}
				if( auto *ci = class_of( prog.types.in_place( element ) );
				    ci and not with_args ) {
					ensure_members_for_construction( *ci );
					fail_if(
					  not ci->has_default_constructor,
					  std::format( "{}[] needs constructor arguments, as CLASS {} has "
					               "no constructor that takes no arguments",
					               ci->decl->name,
					               ci->decl->name ) );
					ensure_lifetime( *ci, true );
				}
				ix.created_element = element;
				if( dynamic_cast<ASTNodeExpressionTypeName const *>(
				      ix.target.get( ) ) ) {
					// A generic class for types, which has the whole as its name
					ix.target =
					  daw::make_unique<ASTNodeIdentifier>( element->display_name( ) );
				}
				return prog.types.get( element->display_name( ),
				                       static_cast<unsigned>( ix.indices.size( ) ) );
			}
		}
		fail_if( static_cast<bool>( ix.alignment ),
		         "ALIGN can only follow a dynamic array creation" );
		auto t = check_expr( *ix.target, nullptr );
		if( auto *ci = t ? class_of( t ) : nullptr; ci ) {
			ix.getter = resolve_getter( *ci, ix );
			auto element = ix.getter->checked_result_type;
			fail_if( not element,
			         std::format( "OPERATOR [] of CLASS {} needs a result",
			                      ci->decl->name ) );
			ix.setter = find_setter( *ci, *ix.getter );
			return element;
		}
		if( t and is_vector( t ) ) {
			// A lane
			auto const lanes = get_type_info( t ).lanes;
			fail_if( ix.indices.size( ) != 1,
			         std::format( "A {} takes 1 index, its lane", type_name( t ) ) );
			check_int64( *ix.indices[0], "A lane" );
			if( auto const k = constant_value( *ix.indices[0] );
			    k and std::holds_alternative<__int128>( *k ) ) {
				auto const lane = std::get<__int128>( *k );
				fail_if( lane < 0 or lane >= static_cast<__int128>( lanes ),
				         std::format( "Lane {} is out of range: a {} has lanes 0 to {}",
				                      static_cast<long long>( lane ),
				                      type_name( t ),
				                      lanes - 1U ) );
			}
			return lane_type( t );
		}
		if( t and is_fixed_array( t ) ) {
			// One index for each size, each checked when it is a constant
			auto const dims = t->extents.size( );
			fail_if( ix.indices.size( ) != dims,
			         std::format( "A {} takes {} index{}, one for each size",
			                      type_name( t ),
			                      dims,
			                      dims == 1 ? "" : "es" ) );
			for( std::size_t n = 0; n < dims; ++n ) {
				check_int64( *ix.indices[n], "An index" );
				if( auto const k = constant_extent( *ix.indices[n] ); k ) {
					fail_if( *k < 0 or *k >= t->extents[n],
					         std::format(
					           "Index {} is out of range: {} of a {} goes from 0 to {}",
					           static_cast<long long>( *k ),
					           dims == 1 ? std::string( "the index" )
					                     : std::format( "index {}", n + 1 ),
					           type_name( t ),
					           t->extents[n] - 1 ) );
				}
			}
			return prog.types.element_of( t );
		}
		fail_if(
		  not t or not is_array( t ),
		  std::format( "A {} cannot be indexed, as it is not an array and has no "
		               "OPERATOR []",
		               type_name( t ) ) );
		fail_if( ix.indices.size( ) != t->rank,
		         std::format( "A {} takes {} index{}",
		                      type_name( t ),
		                      t->rank,
		                      t->rank == 1 ? "" : "es, one for each dimension" ) );
		for( auto &index : ix.indices ) {
			check_int64( *index, "An index" );
		}
		auto element = prog.types.element_of( t );
		return element;
	}
	/// Whether callee( args ) is Type[count]( args ), which makes an array,
	/// rather than a call of an object
	bool checker::creates_array( ASTNodeExpressionCall const &c ) {
		auto const *ix =
		  dynamic_cast<ASTNodeExpressionIndex const *>( c.callee.get( ) );
		return ix and named_type( *ix->target );
	}
	/// Type[count]( args ): each element is made with args
	TypePtr checker::check_array_call( ASTNodeExpressionCall &c ) {
		auto *ix = dynamic_cast<ASTNodeExpressionIndex *>( c.callee.get( ) );
		fail_if( not ix,
		         "Only a FUNCTION, a type or an array creation can be called" );
		auto t = check_index( *ix, true );
		ix->checked_type = t;
		fail_if( not ix->created_element, "An array element cannot be called" );
		auto element = ix->created_element;
		auto args = std::vector<ASTNodeExpression *>( );
		for( auto &p : c.params ) {
			args.push_back( p.get( ) );
		}
		if( auto *ci = class_of( element ); ci ) {
			c.copies = resolve_constructor( *ci, args, c.constructor );
			return t;
		}
		fail_if(
		  args.size( ) > 1,
		  std::format( "{}() takes at most one argument", type_name( element ) ) );
		if( args.size( ) == 1 ) {
			auto const given = check_expr( *args[0], element );
			if( is_aggregate( element ) ) {
				// Each element is a copy of it
				fail_if( given != element,
				         std::format( "Each element is a {}, not a {}",
				                      type_name( element ),
				                      given ? type_name( given )
				                            : "value that is not there" ) );
				fail_if(
				  not type_copyable( element ),
				  std::format( "Each element is a copy, and a {} cannot be copied",
				               type_name( element ) ) );
				c.copies = true;
				return t;
			}
			require_convertible(
			  given, element, std::format( "{}()", type_name( element ) ) );
		}
		return t;
	}
	/// {element, element...}: the elements must have one type after
	/// widening.  A hint of an array type gives the element type
	TypePtr checker::check_array_literal( ASTNodeExpressionArrayLiteral &a,
	                                      TypePtr hint ) {
		if( hint and is_fixed_array( hint ) ) {
			return check_fixed_literal( a, hint );
		}
		a.shape.clear( );
		if( hint and is_array( hint ) and hint->rank > 1 ) {
			return check_shaped_literal( a, hint );
		}
		TypePtr const element_hint =
		  hint and is_array( hint ) ? prog.types.element_of( hint ) : nullptr;
		fail_if( a.elements.empty( ) and not element_hint,
		         "An empty array literal needs a type, e.g. {} AS Int32[]" );
		TypePtr common = element_hint;
		bool first = element_hint == nullptr;
		auto merge = [&]( TypePtr t ) {
			fail_if( not t, "An element of an array literal has no value" );
			if( first ) {
				common = t;
				first = false;
				return;
			}
			auto c = common_type( common, t );
			fail_if(
			  not c,
			  std::format( "The elements of an array literal must have one type "
			               "after widening, not {} and {}",
			               type_name( common ),
			               type_name( t ) ) );
			common = c;
		};
		// Elements that are not literals decide the type literals take, and the
		// type of an empty array literal
		auto takes_type = []( ASTNodeExpression const &e ) {
			auto const *array = dynamic_cast<ASTNodeExpressionArrayLiteral const *>(
			  strip_brackets( &e ) );
			return is_untyped_literal( e ) or ( array and array->elements.empty( ) );
		};
		for( auto &e : a.elements ) {
			if( not takes_type( *e ) ) {
				merge( element_hint ? check_function_value( e, element_hint )
				                    : check_expr( *e, nullptr ) );
			}
		}
		for( auto &e : a.elements ) {
			if( takes_type( *e ) ) {
				merge( check_expr( *e, first ? nullptr : common ) );
			}
		}
		auto const result = prog.types.array_of( common );
		// Constant elements can be in read-only data, which the array
		// borrows until it is changed
		auto const kind = get_type_info( common ).kind;
		bool const plain = is_numeric( common ) or kind == TypeKind::Boolean or
		                   kind == TypeKind::Char8 or kind == TypeKind::Byte or
		                   kind == TypeKind::Enum;
		if( plain and not a.elements.empty( ) and
		    std::all_of(
		      a.elements.begin( ), a.elements.end( ), [&]( auto const &e ) {
			      return constant_element( *e );
		      } ) ) {
			a.read_only = true;
			prog.borrowed_arrays.insert( result );
		}
		return result;
	}
	/// {{element, element...}, {element...}...} as a multidimensional array:
	/// a literal for each index of a dimension, all of the same size
	TypePtr checker::check_shaped_literal( ASTNodeExpressionArrayLiteral &a,
	                                       TypePtr t ) {
		auto const element = prog.types.element_of( t );
		auto const rank = static_cast<std::size_t>( t->rank );
		a.shape.assign( rank, 0 );
		auto seen = std::vector<bool>( rank, false );
		auto walk = [&]( auto const &self,
		                 ASTNodeExpressionArrayLiteral &part,
		                 std::size_t dimension ) -> void {
			auto const count = part.elements.size( );
			fail_if( seen[dimension] and a.shape[dimension] != count,
			         std::format( "Every row of a {} needs the same number of "
			                      "elements, not {} and {}.  An "
			                      "array of arrays can have rows of different sizes",
			                      type_name( t ),
			                      a.shape[dimension],
			                      count ) );
			seen[dimension] = true;
			a.shape[dimension] = count;
			for( auto &e : part.elements ) {
				if( dimension + 1 == rank ) {
					require_convertible( check_function_value( e, element ),
					                     element,
					                     "An element of the array literal" );
					continue;
				}
				auto *row = dynamic_cast<ASTNodeExpressionArrayLiteral *>( e.get( ) );
				fail_if(
				  not row,
				  std::format(
				    "A literal of a {} needs {} levels of braces, such as {}",
				    type_name( t ),
				    rank,
				    rank == 2 ? "{ { 1, 2 }, { 3, 4 } }" : "{ { { 1 }, { 2 } } }" ) );
				row->shape.clear( );
				row->read_only = false;
				row->checked_type = prog.types.get(
				  t->identifier, static_cast<unsigned>( rank - dimension - 1 ) );
				self( self, *row, dimension + 1 );
			}
		};
		walk( walk, a, 0 );
		auto const leaves = a.leaves( );
		a.read_only =
		  plain_element( element ) and not leaves.empty( ) and
		  std::all_of( leaves.begin( ), leaves.end( ), []( auto const *e ) {
			  return constant_element( *e );
		  } );
		if( a.read_only ) {
			prog.borrowed_arrays.insert( t );
		}
		return t;
	}
	/// {element, element...} as a fixed array: one element for each, in
	/// order with the last index changing fastest, each converted to the
	/// element type
	TypePtr checker::check_fixed_literal( ASTNodeExpressionArrayLiteral &a,
	                                      TypePtr t ) {
		auto const element = prog.types.element_of( t );
		auto const count = fixed_count( t );
		fail_if(
		  std::cmp_not_equal( a.elements.size( ), count ),
		  std::format( "A {} needs {} element{}, but the array literal has {}",
		               type_name( t ),
		               count,
		               count == 1 ? "" : "s",
		               a.elements.size( ) ) );
		for( auto &e : a.elements ) {
			require_convertible( check_function_value( e, element ),
			                     element,
			                     "An element of the array literal" );
		}
		auto const kind = get_type_info( element ).kind;
		bool const plain = is_numeric( element ) or kind == TypeKind::Boolean or
		                   kind == TypeKind::Char8 or kind == TypeKind::Byte or
		                   kind == TypeKind::Enum;
		a.read_only = plain and std::all_of( a.elements.begin( ),
		                                     a.elements.end( ),
		                                     [&]( auto const &e ) {
			                                     return constant_element( *e );
		                                     } );
		return t;
	}
} // namespace daw::basically::check::detail
