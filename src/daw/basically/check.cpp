// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/check.h"
#include "daw/basically/ast.h"

#include <cstddef>
#include <format>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace daw::basically::check {
	namespace {
		using namespace daw::basically::ast;

		/// A FUNCTION or OPERATOR that calls can resolve to
		struct callable {
			std::string name;
			bool is_operator;
			ASTNodeStatementFunctionUser *function;
		};

		/// The names declared in one block
		struct scope {
			std::vector<std::pair<std::string, ASTNode const *>> names{ };
			std::vector<std::pair<std::string, TypePtr>> aliases{ };

			[[nodiscard]] ASTNode const *find_name( std::string_view name ) const {
				for( auto const &[n, decl] : names ) {
					if( n == name ) {
						return decl;
					}
				}
				return nullptr;
			}

			[[nodiscard]] TypePtr find_alias( std::string_view name ) const {
				for( auto const &[n, t] : aliases ) {
					if( n == name ) {
						return t;
					}
				}
				return nullptr;
			}
		};

		enum class CheckState { NotStarted, InProgress, Done };

		/// The function whose body is being checked
		struct function_context {
			ASTNodeStatementFunctionUser *function;
			/// The result type was omitted and comes from the RETURN statements
			bool infer_result;
			bool saw_return_without_value = false;
			std::vector<scope> scopes{ };
		};

		[[nodiscard]] bool is_one_of( std::string_view name,
		                              std::initializer_list<std::string_view> names ) {
			for( auto n : names ) {
				if( n == name ) {
					return true;
				}
			}
			return false;
		}

		[[nodiscard]] bool is_untyped_literal( ASTNodeExpression const &e ) {
			if( dynamic_cast<ASTNodeExpressionValueInteger const *>( &e ) or
			    dynamic_cast<ASTNodeExpressionValueFloat const *>( &e ) ) {
				return true;
			}
			if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e );
			    b ) {
				return is_untyped_literal( *b->expression );
			}
			auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
			if( not op ) {
				return false;
			}
			if( not op->left ) {
				return ( op->identifier == "-" or op->identifier == "+" ) and
				       is_untyped_literal( *op->right );
			}
			// Arithmetic on literals only, e.g. 3 * 4, is like a single literal
			return is_one_of( op->identifier, { "+", "-", "*", "/", "%" } ) and
			       is_untyped_literal( *op->left ) and is_untyped_literal( *op->right );
		}

		/// Whether an integer literal's value fits in an integer type
		[[nodiscard]] bool literal_fits( daw::uint128_t value, TypePtr t ) {
			auto const info = get_type_info( t );
			auto const value_bits = info.kind == TypeKind::SignedInteger
			                          ? info.bits - 1U
			                          : info.bits;
			if( value_bits >= 128U ) {
				return true;
			}
			return value < ( daw::uint128_t{ 1 } << value_bits );
		}

		struct checker {
			program &prog;
			std::vector<callable> callables{ };
			/// Top level ALIAS and CONST
			scope globals{ };
			std::map<ASTNodeStatementFunctionUser const *, CheckState> states{ };
			std::map<std::string, ASTNodeStatementFunctionUser *> instance_cache{ };
			function_context *ctx = nullptr;

			// ************************************************************
			// Errors
			// ************************************************************
			[[noreturn]] void fail( std::string const &message ) const {
				if( ctx ) {
					impl::do_error( std::format( "In {} {}: {}",
					                             is_operator( *ctx->function )
					                               ? "OPERATOR"
					                               : "FUNCTION",
					                             ctx->function->name, message ) );
				}
				impl::do_error( message );
			}

			void fail_if( bool condition, std::string const &message ) const {
				if( condition ) {
					fail( message );
				}
			}

			[[nodiscard]] bool
			is_operator( ASTNodeStatementFunctionUser const &f ) const {
				for( auto const &c : callables ) {
					if( c.function == &f ) {
						return c.is_operator;
					}
				}
				return false;
			}

			static std::string type_name( TypePtr t ) {
				return t ? t->display_name( ) : std::string( "no value" );
			}

			// ************************************************************
			// Names and types
			// ************************************************************
			void declare( std::string const &name, ASTNode const *decl ) {
				auto &s = ctx ? ctx->scopes.back( ) : globals;
				fail_if( s.find_name( name ) != nullptr,
				         std::format( "{} is already declared in this scope", name ) );
				s.names.emplace_back( name, decl );
			}

			[[nodiscard]] ASTNode const *find_name( std::string_view name ) const {
				if( ctx ) {
					for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( );
					     ++it ) {
						if( auto const *d = it->find_name( name ); d ) {
							return d;
						}
					}
				}
				return globals.find_name( name );
			}

			[[nodiscard]] TypePtr find_alias( std::string_view name ) const {
				if( ctx ) {
					for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( );
					     ++it ) {
						if( auto t = it->find_alias( name ); t ) {
							return t;
						}
					}
				}
				return globals.find_alias( name );
			}

			/// The type a name refers to, or null when it is not a type
			[[nodiscard]] TypePtr find_type( std::string_view name, unsigned rank ) {
				if( auto aliased = find_alias( name ); aliased ) {
					if( rank == 0 ) {
						return aliased;
					}
					fail_if( aliased->rank > 0,
					         "Arrays of arrays are not supported; use a "
					         "multidimensional array" );
					return prog.types.get( aliased->identifier, rank );
				}
				auto info = type_info{ TypeKind::Boolean, 0 };
				if( builtin_type_info( name, info ) ) {
					return prog.types.get( name, rank );
				}
				return nullptr;
			}

			[[nodiscard]] TypePtr resolve_type( ASTNodeExpressionTypeId &t ) {
				if( auto *type_of = dynamic_cast<ASTNodeStatementTypeOf *>( &t );
				    type_of ) {
					auto result = check_expr( *type_of->expression, nullptr );
					fail_if( not result, "TYPEOF needs an expression with a value" );
					return result;
				}
				auto *name = dynamic_cast<ASTNodeExpressionTypeName *>( &t );
				fail_if( not name, "Unexpected type expression" );
				auto result = find_type( name->identifier, name->rank );
				fail_if( not result, std::format( "Unknown type {}",
				                                  name->display_name( ) ) );
				return result;
			}

			[[nodiscard]] static TypePtr decl_type( ASTNode const *decl ) {
				if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( decl );
				    v ) {
					return v->checked_type;
				}
				if( auto const *p =
				      dynamic_cast<ASTNodeStatementFunctionParam const *>( decl );
				    p ) {
					return p->checked_type;
				}
				if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( decl );
				    c ) {
					return c->value->checked_type;
				}
				return nullptr;
			}

			void require_convertible( TypePtr from, TypePtr to,
			                          std::string_view what ) const {
				fail_if( not from, std::format( "{} needs a value", what ) );
				fail_if( not implicitly_convertible( from, to ),
				         std::format( "{} needs {} but has {}.  Only widening "
				                      "conversions are implicit; use AS",
				                      what, type_name( to ), type_name( from ) ) );
			}

			// ************************************************************
			// Functions
			// ************************************************************
			/// Resolves a non-generic function's parameter types and declared
			/// result type
			void prepare_signature( ASTNodeStatementFunctionUser &f ) {
				auto *saved = std::exchange( ctx, nullptr );
				for( auto &param : f.params ) {
					if( not param->type ) {
						// A generic parameter gets its type in each instance
						continue;
					}
					param->checked_type = resolve_type( *param->type );
					fail_if( param->is_mutable and param->default_value,
					         std::format( "The MUTABLE parameter {} of {} cannot have a "
					                      "default value",
					                      param->name, f.name ) );
					if( param->default_value ) {
						require_convertible(
						  check_expr( *param->default_value, param->checked_type ),
						  param->checked_type,
						  std::format( "The default value of {} in {}", param->name, f.name ) );
					}
				}
				if( f.result_type and not f.is_generic( ) ) {
					f.checked_result_type = resolve_type( *f.result_type );
				}
				ctx = saved;
			}

			void ensure_checked( ASTNodeStatementFunctionUser &f ) {
				switch( states[&f] ) {
				case CheckState::Done:
					return;
				case CheckState::InProgress:
					fail_if( not f.result_type and not f.checked_result_type,
					         std::format( "{} is called recursively before its result "
					                      "type is known; give it a result type "
					                      "with AS",
					                      f.name ) );
					return;
				case CheckState::NotStarted:
					check_function( f );
					return;
				}
			}

			/// The intrinsics the compiler provides, and their signatures
			void check_intrinsic( ASTNodeStatementFunctionUser &f ) {
				auto const &name = f.intrinsic;
				auto const describe = std::format( "INTRINSIC \"{}\" of {}", name, f.name );
				if( name == "trap" ) {
					fail_if( not f.params.empty( ) or f.checked_result_type,
					         describe + " takes no parameters and has no result" );
					return;
				}
				if( is_one_of( name, { "add_overflows", "sub_overflows", "mul_overflows" } ) ) {
					fail_if( f.params.size( ) != 2 or
					           f.params[0]->checked_type != f.params[1]->checked_type or
					           not is_integer( f.params[0]->checked_type ) or
					           f.checked_result_type != prog.types.get( "Boolean" ),
					         describe + " takes two integers of the same type and gives a "
					                    "Boolean" );
					return;
				}
				fail( std::format( "Unknown {}", describe ) );
			}

			void check_function( ASTNodeStatementFunctionUser &f ) {
				if( not f.intrinsic.empty( ) ) {
					check_intrinsic( f );
					states[&f] = CheckState::Done;
					prog.functions.push_back( &f );
					return;
				}
				states[&f] = CheckState::InProgress;
				auto context = function_context{ &f, not f.result_type };
				auto *saved = std::exchange( ctx, &context );
				ctx->scopes.emplace_back( );
				for( auto const &param : f.params ) {
					fail_if( is_aggregate( param->checked_type ) and &f != prog.main,
					         "String and array parameters are not supported yet" );
					declare( param->name, param.get( ) );
				}
				check_stmt( *f.body );
				ctx = saved;
				states[&f] = CheckState::Done;
				prog.functions.push_back( &f );
			}

			[[nodiscard]] ASTNodeStatementFunctionUser *
			instantiate( ASTNodeStatementFunctionUser &generic,
			             std::vector<TypePtr> const &arg_types ) {
				auto key = std::format( "{}:{}(", static_cast<void *>( &generic ),
				                        generic.name );
				for( auto t : arg_types ) {
					key += t->display_name( ) + ",";
				}
				if( auto it = instance_cache.find( key ); it != instance_cache.end( ) ) {
					return it->second;
				}
				auto cloned = generic.clone( );
				auto *typed = dynamic_cast<ASTNodeStatementFunctionUser *>( cloned.get( ) );
				fail_if( not typed, "Unexpected function clone" );
				(void)cloned.release( );
				auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
				for( std::size_t n = 0; n < copy->params.size( ); ++n ) {
					auto &param = copy->params[n];
					if( not param->type ) {
						param->type = daw::make_unique<ASTNodeExpressionTypeName>(
						  arg_types[n]->identifier, arg_types[n]->rank );
					}
				}
				auto *result = copy.get( );
				callables.push_back(
				  callable{ generic.name, is_operator( generic ), result } );
				prog.instances.push_back( std::move( copy ) );
				instance_cache[key] = result;
				prepare_signature( *result );
				ensure_checked( *result );
				return result;
			}

			/// Resolves a call of a FUNCTION or OPERATOR, checks its arguments and
			/// returns the function called, which is a typed instance when the
			/// definition is generic
			[[nodiscard]] ASTNodeStatementFunctionUser *
			resolve_call( std::string const &name, bool want_operator,
			              std::vector<ASTNodeExpression *> const &args,
			              TypePtr literal_hint ) {
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				for( auto const &c : callables ) {
					if( c.name == name and c.is_operator == want_operator and
					    accepts_count( *c.function, args.size( ) ) and
					    not is_instance( *c.function ) ) {
						candidates.push_back( c.function );
					}
				}
				fail_if( candidates.empty( ),
				         std::format( "There is no {} {} taking {} argument{}",
				                      want_operator ? "OPERATOR" : "FUNCTION", name,
				                      args.size( ), args.size( ) == 1 ? "" : "s" ) );
				auto arg_types = std::vector<TypePtr>( args.size( ) );
				auto check_args_for = [&]( ASTNodeStatementFunctionUser const &f ) {
					for( std::size_t n = 0; n < args.size( ); ++n ) {
						auto const &param = f.params[n];
						auto hint = param->type ? param->checked_type
						            : is_untyped_literal( *args[n] ) ? literal_hint
						                                             : nullptr;
						arg_types[n] = check_expr( *args[n], hint );
						fail_if( not arg_types[n],
						         std::format( "Argument {} of {} has no value", n + 1,
						                      name ) );
					}
				};
				ASTNodeStatementFunctionUser *chosen = nullptr;
				if( candidates.size( ) == 1 ) {
					chosen = candidates.front( );
					check_args_for( *chosen );
				} else {
					for( std::size_t n = 0; n < args.size( ); ++n ) {
						arg_types[n] = check_expr(
						  *args[n], is_untyped_literal( *args[n] ) ? literal_hint : nullptr );
					}
					int best_score = -1;
					bool ambiguous = false;
					for( auto *c : candidates ) {
						int score = 0;
						for( std::size_t n = 0; n < args.size( ) and score >= 0; ++n ) {
							auto const &param = c->params[n];
							if( not param->type ) {
								continue;
							}
							if( param->checked_type == arg_types[n] ) {
								score += 2;
							} else if( implicitly_convertible( arg_types[n],
							                                   param->checked_type ) or
							           is_untyped_literal( *args[n] ) ) {
								score += 1;
							} else {
								score = -1;
							}
						}
						if( score > best_score ) {
							best_score = score;
							chosen = c;
							ambiguous = false;
						} else if( score == best_score and score >= 0 ) {
							ambiguous = true;
						}
					}
					fail_if( best_score < 0,
					         std::format( "No {} matches the arguments of {}",
					                      want_operator ? "OPERATOR" : "FUNCTION", name ) );
					fail_if( ambiguous, std::format( "The call of {} is ambiguous", name ) );
					check_args_for( *chosen );
				}
				for( std::size_t n = args.size( ); n < chosen->params.size( ); ++n ) {
					fail_if( not chosen->params[n]->type,
					         std::format( "The parameter {} of {} has a default value, so it "
					                      "needs a type",
					                      chosen->params[n]->name, name ) );
				}
				for( std::size_t n = 0; n < args.size( ); ++n ) {
					auto const &param = chosen->params[n];
					if( param->is_mutable ) {
						// The parameter refers to the argument, so the argument has to be
						// a variable of exactly the parameter's type
						auto const *id = dynamic_cast<ASTNodeIdentifier const *>( args[n] );
						fail_if( not id or
						           dynamic_cast<ASTNodeStatementConst const *>( id->declaration ),
						         std::format( "Argument {} of {} is passed to the MUTABLE "
						                      "parameter {}, so it must be a variable",
						                      n + 1, name, param->name ) );
						fail_if( param->type and arg_types[n] != param->checked_type,
						         std::format( "Argument {} of {} is passed to the MUTABLE "
						                      "parameter {}, so it must be a {}, not a {}",
						                      n + 1, name, param->name,
						                      type_name( param->checked_type ),
						                      type_name( arg_types[n] ) ) );
					} else if( param->type ) {
						require_convertible(
						  arg_types[n], param->checked_type,
						  std::format( "Argument {} of {}", n + 1, name ) );
					}
				}
				if( chosen->is_generic( ) ) {
					return instantiate( *chosen, arg_types );
				}
				ensure_checked( *chosen );
				return chosen;
			}

			/// Whether a call with count arguments can call f: parameters with
			/// default values can be left out from the end
			[[nodiscard]] static bool
			accepts_count( ASTNodeStatementFunctionUser const &f, std::size_t count ) {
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

			[[nodiscard]] bool
			is_instance( ASTNodeStatementFunctionUser const &f ) const {
				for( auto const &i : prog.instances ) {
					if( i.get( ) == &f ) {
						return true;
					}
				}
				return false;
			}

			// ************************************************************
			// Expressions
			// ************************************************************
			/// Checks both operands of a binary operator.  A literal operand takes
			/// its type from the other operand
			std::pair<TypePtr, TypePtr> check_operands( ASTNodeExpression &left,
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

			TypePtr check_operator( ASTNodeExpressionOperatorCall &op, TypePtr hint ) {
				auto const &name = op.identifier;
				auto const boolean = prog.types.get( "Boolean" );
				if( op.left ) {
					if( is_one_of( name, { "AND", "OR", "XOR", "AND_NSS", "OR_NSS" } ) ) {
						auto l = check_expr( *op.left, boolean );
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
						         std::format( "{} needs Boolean operands, not {} and {}", name,
						                      type_name( l ), type_name( r ) ) );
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
						bool const builtin_types = ( is_numeric( l ) or is_boolean( l ) ) and
						                           ( is_numeric( r ) or is_boolean( r ) );
						if( builtin_types ) {
							auto describe = std::format( "{} {} {}", type_name( l ), name,
							                             type_name( r ) );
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
					op.target = resolve_call( name, true, { op.left.get( ), op.right.get( ) },
					                          nullptr );
					return op.target->checked_result_type;
				}
				if( name == "NOT" ) {
					auto r = check_expr( *op.right, boolean );
					fail_if( r != boolean,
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
					      dynamic_cast<ASTNodeExpressionValueInteger const *>( op.right.get( ) );
					    literal and name == "-" ) {
						auto t = hint and is_integer( hint ) ? hint : prog.types.get( "Int64" );
						auto const info = get_type_info( t );
						auto const magnitude = literal->raw_value( );
						fail_if( info.kind == TypeKind::UnsignedInteger and magnitude != 0,
						         std::format( "A negative literal cannot be a {}", type_name( t ) ) );
						fail_if( info.kind == TypeKind::SignedInteger and info.bits < 128 and
						           magnitude > ( daw::uint128_t{ 1 } << ( info.bits - 1U ) ),
						         std::format( "The literal does not fit in {}", type_name( t ) ) );
						op.right->checked_type = t;
						return t;
					}
					auto r = check_expr( *op.right, hint );
					if( r and is_numeric( r ) ) {
						return r;
					}
				}
				if( name == "!" ) {
					auto r = check_expr( *op.right, hint );
					fail_if( not r or not is_integer( r ),
					         std::format( "! needs an integer operand, not {}", type_name( r ) ) );
					return r;
				}
				op.target = resolve_call( name, true, { op.right.get( ) }, hint );
				return op.target->checked_result_type;
			}

			TypePtr check_call( ASTNodeExpressionFunctionCall &call, TypePtr hint ) {
				if( auto t = find_type( call.identifier, 0 ); t ) {
					// A type name: construction, Type() or Type( value )
					fail_if( is_aggregate( t ), std::format( "Constructing a {} is not "
					                                         "supported yet",
					                                         type_name( t ) ) );
					fail_if( call.params.size( ) > 1,
					         std::format( "{}() takes at most one argument", type_name( t ) ) );
					if( call.params.size( ) == 1 ) {
						require_convertible( check_expr( *call.params[0], t ), t,
						                     std::format( "{}()", type_name( t ) ) );
					}
					return t;
				}
				auto args = std::vector<ASTNodeExpression *>( );
				for( auto &p : call.params ) {
					args.push_back( p.get( ) );
				}
				(void)hint;
				call.target = resolve_call( call.identifier, false, args, nullptr );
				return call.target->checked_result_type;
			}

			TypePtr check_expr_impl( ASTNodeExpression &e, TypePtr hint ) {
				if( auto *p = dynamic_cast<ASTNodeExpressionBracketed *>( &e ); p ) {
					return check_expr( *p->expression, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionValueInteger *>( &e ); p ) {
					auto t = hint and is_integer( hint ) ? hint : prog.types.get( "Int64" );
					fail_if( not literal_fits( p->raw_value( ), t ),
					         std::format( "The literal does not fit in {}", type_name( t ) ) );
					return t;
				}
				if( dynamic_cast<ASTNodeExpressionValueFloat *>( &e ) ) {
					return hint and is_float( hint ) ? hint : prog.types.get( "Float64" );
				}
				if( dynamic_cast<ASTNodeExpressionValueBoolean *>( &e ) ) {
					return prog.types.get( "Boolean" );
				}
				if( dynamic_cast<ASTNodeExpressionValueString *>( &e ) ) {
					fail( "String values are not supported yet" );
				}
				if( auto *p = dynamic_cast<ASTNodeIdentifier *>( &e ); p ) {
					auto const *decl = find_name( p->identifier_name );
					fail_if( not decl, std::format( "{} is not declared", p->identifier_name ) );
					p->declaration = decl;
					return decl_type( decl );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment *>( &e );
				    p ) {
					auto *target = dynamic_cast<ASTNodeIdentifier *>( p->left.get( ) );
					fail_if( not target, "Only variables can be assigned to yet" );
					auto t = check_expr( *target, nullptr );
					fail_if( dynamic_cast<ASTNodeStatementConst const *>( target->declaration ),
					         std::format( "{} is a CONST and cannot be assigned to",
					                      target->identifier_name ) );
					fail_if( is_aggregate( t ), "Assigning a String or array is not supported "
					                            "yet" );
					require_convertible( check_expr( *p->right, t ), t,
					                     std::format( "Assignment to {}", target->identifier_name ) );
					return t;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionOperatorCall *>( &e ); p ) {
					return check_operator( *p, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionFunctionCall *>( &e ); p ) {
					return check_call( *p, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionIsType *>( &e ); p ) {
					auto t = check_expr( *p->expression, nullptr );
					fail_if( not t, "IS needs an expression with a value" );
					p->result = t == resolve_type( *p->type );
					return prog.types.get( "Boolean" );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionConvert *>( &e ); p ) {
					auto from = check_expr( *p->expression, nullptr );
					auto to = resolve_type( *p->type );
					fail_if( not from or not is_numeric( from ) or not is_numeric( to ),
					         std::format( "AS is only built in between numeric types, not {} "
					                      "to {}",
					                      type_name( from ), type_name( to ) ) );
					return to;
				}
				fail( std::format( "A {} is not supported yet", node_kind( e ) ) );
			}

			TypePtr check_expr( ASTNodeExpression &e, TypePtr hint ) {
				auto t = check_expr_impl( e, hint );
				e.checked_type = t;
				return t;
			}

			// ************************************************************
			// Statements
			// ************************************************************
			void check_return( ASTNodeStatementReturn &r ) {
				fail_if( not ctx, "RETURN outside of a function" );
				auto &f = *ctx->function;
				if( not r.expression ) {
					fail_if( static_cast<bool>( f.result_type ),
					         std::format( "RETURN needs a {} value", type_name( f.checked_result_type ) ) );
					fail_if( f.checked_result_type != nullptr,
					         "Some RETURN statements give a value and others do not" );
					ctx->saw_return_without_value = true;
					return;
				}
				if( not ctx->infer_result ) {
					require_convertible( check_expr( *r.expression, f.checked_result_type ),
					                     f.checked_result_type, "RETURN" );
					return;
				}
				fail_if( ctx->saw_return_without_value,
				         "Some RETURN statements give a value and others do not" );
				if( not f.checked_result_type ) {
					auto t = check_expr( *r.expression, nullptr );
					fail_if( not t, "RETURN needs a value" );
					f.checked_result_type = t;
					return;
				}
				auto t = check_expr( *r.expression, f.checked_result_type );
				fail_if( t != f.checked_result_type,
				         std::format( "Without a result type, every RETURN must give the same "
				                      "type: {} and {}",
				                      type_name( f.checked_result_type ), type_name( t ) ) );
			}

			/// Whether an expression is an integer the compiler can work out: literals,
			/// CONSTs, and +, -, *, &, |, ^ and conversions of them
			[[nodiscard]] static bool is_constant_integer( ASTNodeExpression const &e ) {
				if( e.checked_type == nullptr or not is_integer( e.checked_type ) ) {
					return false;
				}
				if( dynamic_cast<ASTNodeExpressionValueInteger const *>( &e ) ) {
					return true;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return is_constant_integer( *b->expression );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c and is_constant_integer( *c->value );
				}
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    call and not call->target ) {
					return call->params.empty( ) or is_constant_integer( *call->params[0] );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				    op and not op->target ) {
					if( not op->left ) {
						return is_one_of( op->identifier, { "-", "+", "!" } ) and
						       is_constant_integer( *op->right );
					}
					return is_one_of( op->identifier, { "+", "-", "*", "&", "|", "^" } ) and
					       is_constant_integer( *op->left ) and is_constant_integer( *op->right );
				}
				return false;
			}

			/// The value of a checked Boolean expression when it is known from types
			/// alone: IS, and NOT, AND, OR and XOR whose value IS decides
			[[nodiscard]] static std::optional<bool>
			known_from_types( ASTNodeExpression const &e ) {
				if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( &e ); is ) {
					return is->result;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return known_from_types( *b->expression );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				    op ) {
					return op->static_value;
				}
				return std::nullopt;
			}

			/// The value of a checked Boolean expression when it is a constant: TRUE
			/// and FALSE, values known from types, and NOT, AND, OR and XOR of them
			[[nodiscard]] static std::optional<bool>
			constant_condition( ASTNodeExpression const &e ) {
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e );
				    v ) {
					return v->value;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_condition( *b->expression );
				}
				if( auto const k = known_from_types( e ); k ) {
					return k;
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( not op or op->target ) {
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
			[[nodiscard]] static bool can_break( ASTNode const &n ) {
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
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( &n ); i ) {
					auto const c = constant_condition( *i->condition );
					return ( c != false and can_break( *i->true_block ) ) or
					       ( c != true and i->false_block and can_break( *i->false_block ) );
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( &n ); sw ) {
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
			[[nodiscard]] static bool loop_can_end( ASTNodeStatementLoopLoopEndLoop const &l ) {
				return can_break( *l.loop_body ) or can_break( *l.step_body );
			}

			void warn( std::string message ) {
				if( ctx ) {
					message = std::format( "In {} {}: {}",
					                       is_operator( *ctx->function ) ? "OPERATOR" : "FUNCTION",
					                       ctx->function->name, message );
				}
				for( auto const &w : prog.warnings ) {
					if( w == message ) {
						return;
					}
				}
				prog.warnings.push_back( std::move( message ) );
			}

			void check_switch( ASTNodeStatementSwitch &sw ) {
				auto t = check_expr( *sw.expression, nullptr );
				fail_if( not t, "SWITCH needs a value" );
				fail_if( not is_numeric( t ) and not is_boolean( t ),
				         std::format( "SWITCH on a {} is not supported yet", type_name( t ) ) );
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
			}

			void check_var( ASTNodeStatementVar &v ) {
				auto const &name = v.identifier->identifier_name;
				TypePtr t = v.type ? resolve_type( *v.type ) : nullptr;
				if( v.rhs ) {
					auto r = check_expr( *v.rhs, t );
					if( t ) {
						require_convertible( r, t, std::format( "VAR {}", name ) );
					} else {
						fail_if( not r, std::format( "VAR {} needs a value", name ) );
						t = r;
					}
				}
				fail_if( not t, std::format( "VAR {} needs a type or a value", name ) );
				fail_if( is_aggregate( t ), "String and array variables are not supported "
				                            "yet" );
				v.checked_type = t;
				declare( name, &v );
			}

			void check_stmt( ASTNode &n ) {
				if( auto *p = dynamic_cast<ASTNodeBlock *>( &n ); p ) {
					ctx->scopes.emplace_back( );
					ASTNode const *previous = nullptr;
					for( auto &item : p->body ) {
						if( previous and ( dynamic_cast<ASTNodeStatementReturn const *>( previous ) or
						                   dynamic_cast<ASTNodeStatementBreak const *>( previous ) or
						                   dynamic_cast<ASTNodeStatementContinue const *>( previous ) ) ) {
							fail( std::format( "This {} comes after a {} and can never run",
							                   node_kind( *item ), node_kind( *previous ) ) );
						}
						if( auto const *l =
						      dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( previous );
						    l and not loop_can_end( *l ) ) {
							warn( std::format( "This {} comes after a loop that never ends and "
							                   "can never run",
							                   node_kind( *item ) ) );
						}
						check_stmt( *item );
						previous = item.get( );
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
					auto c = check_expr( *p->condition, boolean );
					fail_if( c != boolean, std::format( "An IF condition must be a Boolean, "
					                                    "not {}",
					                                    type_name( c ) ) );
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
					return;
				}
				if( auto *p = dynamic_cast<ASTNodeStatementLoopLoopEndLoop *>( &n ); p ) {
					check_stmt( *p->loop_body );
					check_stmt( *p->step_body );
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
				if( auto *p = dynamic_cast<ASTNodeStatementAlias *>( &n ); p ) {
					auto t = resolve_type( *p->aliased_to );
					auto &s = ctx ? ctx->scopes.back( ) : globals;
					s.aliases.emplace_back( p->identifier->identifier, t );
					return;
				}
				if( auto *p = dynamic_cast<ASTNodeStatementConst *>( &n ); p ) {
					auto t = check_expr( *p->value, nullptr );
					fail_if( not t, std::format( "CONST {} needs a value", p->name ) );
					fail_if( is_aggregate( t ), "String and array constants are not "
					                            "supported yet" );
					declare( p->name, p );
					return;
				}
				if( auto *p = dynamic_cast<ASTNodeExpression *>( &n ); p ) {
					(void)check_expr( *p, nullptr );
					return;
				}
				fail( std::format( "A {} statement is not supported yet", node_kind( n ) ) );
			}

			// ************************************************************
			// Program
			// ************************************************************
			void check_main( ) {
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
				bool const signature_ok =
				  m.params.size( ) == 1 and m.params[0]->type and
				  m.params[0]->checked_type == prog.types.get( "String", 1 ) and
				  m.checked_result_type == prog.types.get( "Int32" ) and
				  not m.params[0]->is_mutable;
				fail_if( not signature_ok,
				         "Main must be FUNCTION Main( args AS String[] ) AS Int32" );
				prog.main = &m;
			}

			/// A DECLAREd INTRINSIC as a function with no body, so that calls,
			/// generic instances and code generation treat it like any other
			[[nodiscard]] ASTNodeStatementFunctionUser *
			make_intrinsic( ASTNodeStatementDeclare const &d ) {
				auto f = daw::make_unique<ASTNodeStatementFunctionUser>( d.name );
				for( auto const &p : d.params ) {
					auto param = daw::make_unique<ASTNodeStatementFunctionParam>( p->name );
					param->type = clone_node( p->type );
					param->is_mutable = p->is_mutable;
					f->params.push_back( std::move( param ) );
				}
				f->result_type = clone_node( d.result_type );
				f->intrinsic = d.source_name;
				f->body = daw::make_unique<ASTNodeBlock>( );
				auto *result = f.get( );
				prog.intrinsics.push_back( std::move( f ) );
				return result;
			}

			void run( ASTNodeBlock &root ) {
				// Top level ALIASes first, as signatures can use them
				for( auto &item : root.body ) {
					if( auto *a = dynamic_cast<ASTNodeStatementAlias *>( item.get( ) ); a ) {
						check_stmt( *a );
					}
				}
				for( auto &item : root.body ) {
					ASTNode *node = item.get( );
					if( auto *f = dynamic_cast<ASTNodeStatementFunctionUser *>( node ); f ) {
						callables.push_back( callable{ f->name, false, f } );
					} else if( auto *o = dynamic_cast<ASTNodeStatementOperator *>( node ); o ) {
						auto *op_fn =
						  dynamic_cast<ASTNodeStatementFunctionUser *>( o->m_func.get( ) );
						fail_if( not op_fn, "Unexpected operator definition" );
						callables.push_back( callable{ op_fn->name, true, op_fn } );
					} else if( auto *d = dynamic_cast<ASTNodeStatementDeclare *>( node ); d ) {
						fail_if( d->source != DeclareSource::Intrinsic,
						         std::format( "DECLARE FUNCTION {} LIB is not supported yet",
						                      d->name ) );
						callables.push_back( callable{ d->name, false, make_intrinsic( *d ) } );
					} else if( dynamic_cast<ASTNodeStatementAlias *>( node ) or
					           dynamic_cast<ASTNodeStatementConst *>( node ) ) {
						continue;
					} else {
						fail( std::format( "A top level {} is not supported yet",
						                   node_kind( *node ) ) );
					}
				}
				for( auto const &c : callables ) {
					// A generic function's typed parameters are resolved too, so calls
					// can check their arguments against them
					prepare_signature( *c.function );
				}
				for( auto &item : root.body ) {
					if( auto *c = dynamic_cast<ASTNodeStatementConst *>( item.get( ) ); c ) {
						check_stmt( *c );
					}
				}
				check_main( );
				// callables grows as instances are made, so index rather than iterate
				for( std::size_t n = 0; n < callables.size( ); ++n ) {
					auto *f = callables[n].function;
					if( not f->is_generic( ) ) {
						ensure_checked( *f );
					}
				}
			}
		};
	} // namespace

	daw::unique_ptr<program> check_program( ast::ASTNodeBlock &root ) {
		auto result = daw::make_unique<program>( );
		auto c = checker{ *result };
		c.run( root );
		return result;
	}
} // namespace daw::basically::check
