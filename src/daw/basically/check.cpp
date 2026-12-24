// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/check.h"
#include "daw/basically/ast/pack_expansion.h"
#include "daw/basically/ast.h"

#include <cstddef>
#include <format>
#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <cstdint>
#include <compare>
#include <string>
#include <unordered_set>
#include <variant>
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
			/// ALIAS name = a function, by its name
			std::vector<std::pair<std::string, std::string>> function_aliases{ };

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
			/// The CATCH blocks being checked, innermost last, for THROW without a
			/// value
			std::vector<ASTNodeCatch const *> catches{ };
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

		/// Whether a value, which can be negative, fits in an integer type
		[[nodiscard]] bool integer_fits( __int128 value, TypePtr t ) {
			if( value >= 0 ) {
				return literal_fits( static_cast<daw::uint128_t>( value ), t );
			}
			// The lowest value's magnitude is one more than the highest value
			return get_type_info( t ).kind == TypeKind::SignedInteger and
			       literal_fits( static_cast<daw::uint128_t>( -( value + 1 ) ), t );
		}

		/// An integer in decimal, for errors
		[[nodiscard]] std::string number_text( __int128 value ) {
			auto left = value < 0 ? daw::uint128_t{ 0 } - static_cast<daw::uint128_t>( value )
			                      : static_cast<daw::uint128_t>( value );
			auto result = std::string( );
			do {
				result.insert( result.begin( ), static_cast<char>( '0' + static_cast<int>( left % 10U ) ) );
				left /= 10U;
			} while( left != 0 );
			return value < 0 ? "-" + result : result;
		}

		/// Appends the UTF-8 units of a Unicode scalar value
		void append_utf8( std::string &s, std::uint32_t cp ) {
			auto unit = [&]( std::uint32_t u ) { s += static_cast<char>( u ); };
			if( cp < 0x80U ) {
				unit( cp );
			} else if( cp < 0x800U ) {
				unit( 0xC0U | ( cp >> 6U ) );
				unit( 0x80U | ( cp & 0x3FU ) );
			} else if( cp < 0x10000U ) {
				unit( 0xE0U | ( cp >> 12U ) );
				unit( 0x80U | ( ( cp >> 6U ) & 0x3FU ) );
				unit( 0x80U | ( cp & 0x3FU ) );
			} else {
				unit( 0xF0U | ( cp >> 18U ) );
				unit( 0x80U | ( ( cp >> 12U ) & 0x3FU ) );
				unit( 0x80U | ( ( cp >> 6U ) & 0x3FU ) );
				unit( 0x80U | ( cp & 0x3FU ) );
			}
		}

		/// Whether s is well formed: no stray or missing continuation units, no
		/// longer encodings than needed, and only Unicode scalar values
		[[nodiscard]] bool is_valid_utf8( std::string_view s ) {
			for( std::size_t n = 0; n < s.size( ); ) {
				auto const lead = static_cast<unsigned char>( s[n] );
				std::size_t const length = lead < 0x80U                     ? 1U
				                           : lead >= 0xC2U and lead <= 0xDFU ? 2U
				                           : lead >= 0xE0U and lead <= 0xEFU ? 3U
				                           : lead >= 0xF0U and lead <= 0xF4U ? 4U
				                                                             : 0U;
				if( length == 0 or s.size( ) - n < length ) {
					return false;
				}
				for( std::size_t m = 1; m < length; ++m ) {
					auto const u = static_cast<unsigned char>( s[n + m] );
					// The first continuation unit rules out long encodings,
					// surrogates and values that are too large
					auto const low = m == 1 and lead == 0xE0U   ? 0xA0U
					                 : m == 1 and lead == 0xF0U ? 0x90U
					                                            : 0x80U;
					auto const high = m == 1 and lead == 0xEDU   ? 0x9FU
					                  : m == 1 and lead == 0xF4U ? 0x8FU
					                                             : 0xBFU;
					if( u < low or u > high ) {
						return false;
					}
				}
				n += length;
			}
			return true;
		}

		struct checker {
			program &prog;
			check_options const *options = nullptr;
			std::vector<callable> callables{ };
			/// Top level ALIAS and CONST
			scope globals{ };
			std::map<ASTNodeStatementFunctionUser const *, CheckState> states{ };
			std::map<std::string, ASTNodeStatementFunctionUser *> instance_cache{ };
			/// The type of each FUNCTION name used as a value
			std::map<std::string, TypePtr> function_objects{ };
			/// The variables lambdas capture, which are never moved from, as a
			/// lambda refers to them
			std::map<ASTNode const *, unsigned> captured_variables{ };
			/// The function each lambda was made in, by its class
			std::map<ASTNodeStatementClass const *, ASTNodeStatementFunctionUser const *> lambda_made_in{ };
			/// How many lambdas each line has, for their names
			std::map<std::string, unsigned> lambdas_on_line{ };
			/// Whether a lambda's function changes a capture, worked out once
			mutable std::map<ASTNode const *, bool> capture_changes{ };
			mutable std::set<ASTNode const *> capture_changes_in_progress{ };
			/// Set while changes( ) looks for changes of the memory that a variable's
			/// Handles refer to, and not for those of the variable
			bool of_memory = false;
			/// While finding whether a slice can refer to the array it is of: the
			/// array's variable, and the lambdas that change it
			ASTNode const *slice_source = nullptr;
			std::set<class_info const *> slice_lambdas{ };
			/// Whether mark_changed_elements also finds those slices
			bool marking_slices = false;
			/// What the values that a variable is given can be worked out from: the
			/// variables whose Handles it can hold, such as elements for h after
			/// var h = std.sys.offset( elements, 8 )
			std::map<ASTNode const *, std::set<ASTNode const *>> handles_from{ };
			/// The same for what a function returns.  Its own object is the function
			std::map<ASTNode const *, std::set<ASTNode const *>> results_from{ };
			/// The same for what a constructor or member function gives its own object
			std::map<ASTNode const *, std::set<ASTNode const *>> objects_from{ };
			/// Whether a type holds a Handle, and whether it has a copy constructor
			mutable std::map<TypePtr, std::pair<bool, bool>> handle_types{ };
			/// Whether lambdas change the memory that what they capture refers to
			std::map<ASTNode const *, bool> memory_changes{ };
			bool memory_analysed = false;
			/// The copies of functions with a pack, by the function and the number of
			/// arguments in the pack
			std::map<std::string, ASTNodeStatementFunctionUser *> expansions{ };
			/// Whether a FOREACH uses a function's pack, by the function and the
			/// number of arguments in it
			std::map<std::string, bool> pack_foreach{ };
			function_context *ctx = nullptr;
			/// The types that names stand for in the signature, or the member
			/// variables, being checked outside of any function's body
			std::vector<std::pair<std::string, TypePtr>> const *outer_bindings = nullptr;
			/// The copy of a generic class that they are part of, for errors
			ASTNodeStatementClass const *outer_class = nullptr;
			/// The copies of functions with Type CONST parameters, by the function
			/// and the types
			std::map<std::string, ASTNodeStatementFunctionUser *> bound_types{ };
			/// Whether the expression being checked is only asked about, by
			/// std.refl.valid or std.refl.typeof, and the function it is in
			bool is_unevaluated = false;
			/// Why a function's WHERE is not met, or empty when it is, by the
			/// function and the types of its untyped parameters
			std::map<std::string, std::string> unmet_constraints{ };
			std::set<std::string> constraints_in_progress{ };
			/// A WHERE asked about itself, which is an error even in what
			/// std.refl.valid asks about
			bool constraint_cycle = false;
			/// The copies of WHERE expressions that were checked, and what they are
			/// in, kept so that nothing refers to freed memory
			std::vector<daw::unique_ptr<ASTNode>> constraint_nodes{ };
			/// The error that the last std.refl.valid found
			std::string invalid_because{ };
			function_context const *unevaluated_in = nullptr;
			/// Any can be named only as the type of a CATCH
			bool allow_any = false;
			/// The expression being checked that can be an Any: the value of a
			/// THROW, IS or SWITCH
			ASTNodeExpression const *any_allowed = nullptr;
			/// Typed copies of generic functions that std.refl.valid found do not
			/// check, kept so that nothing refers to freed memory, but not generated
			std::vector<ast::ASTNodeStatementFunctionUserPtr> discarded{ };

			// ************************************************************
			// Errors
			// ************************************************************
			[[noreturn]] void fail( std::string const &message ) const {
				if( ctx ) {
					impl::do_error( std::format( "{}: {}{}", context_label( *ctx->function ), message,
					                             made_at_label( ctx->function->owner ) ) );
				}
				// The prelude's own classes, such as __Maybe, mean nothing to a program
				if( outer_class and outer_class->generic and not message.starts_with( "In CLASS" ) and
				    not outer_class->name.starts_with( "__" ) ) {
					impl::do_error( std::format( "In CLASS {}: {}", outer_class->name, message ) );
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

			/// A function's name for messages: Class.Name for a member function
			[[nodiscard]] static std::string
			function_label( ASTNodeStatementFunctionUser const &f ) {
				return f.owner ? f.owner->name + "." + f.name : f.name;
			}

			/// Where a message comes from: In FUNCTION Name, or In OPERATOR Name
			[[nodiscard]] std::string context_label( ASTNodeStatementFunctionUser const &f ) const {
				if( f.owner and f.owner->name.starts_with( "lambda at " ) ) {
					return std::format( "In the {}", f.owner->name );
				}
				constexpr auto value_prefix = std::string_view( "function " );
				if( f.owner and f.owner->name.starts_with( value_prefix ) ) {
					// The OPERATOR () of a FUNCTION's name used as a value
					return std::format( "In {}, used as a value", f.owner->name.substr( value_prefix.size( ) ) );
				}
				bool const op = is_operator( f ) or ( f.owner and ( f.name == "()" or f.name == "[]" or f.name == "[]=" ) );
				return std::format( "In {} {}{}", op ? "OPERATOR" : "FUNCTION", function_label( f ),
				                    bindings_label( f ).empty( ) ? std::string( ) : " with " + bindings_label( f ) );
			}

			/// The types a copy of a function was made for, e.g. T = Int32
			[[nodiscard]] static std::string bindings_label( ASTNodeStatementFunctionUser const &f ) {
				auto result = std::string( );
				// The class's own are in its name
				auto const of_class = f.owner ? f.owner->type_bindings.size( ) : 0U;
				for( std::size_t n = of_class; n < f.type_bindings.size( ); ++n ) {
					auto const &[name, t] = f.type_bindings[n];
					result += std::format( "{}{} = {}", result.empty( ) ? "" : ", ", name, type_name( t ) );
				}
				return result;
			}

			// ************************************************************
			// Classes
			// ************************************************************
			std::map<class_info const *, CheckState> member_states{ };
			std::map<class_info const *, CheckState> copyable_states{ };
			/// How many classes compute_copyable is in, and whether it took one that
			/// is still being worked out to be copyable
			std::size_t copyable_depth = 0;
			bool copyable_assumed = false;
			/// The expressions that are the left side of an assignment, or part of one
			std::set<ASTNodeExpression const *> assigned_places{ };
			/// For each variable a lambda captures, the variable outside it
			std::map<ASTNode const *, ASTNodeExpression const *> capture_sources{ };
			/// What a LIB function's declaration says beyond its parameters and
			/// result, by name: its result's LENGTH parameter and FREE function, the
			/// parameters that are another's LENGTH, which callers do not pass, and
			/// the CAPACITY parameters of MUTABLE CStrings
			struct declared_extra {
				std::string result_length{ };
				std::string free_function{ };
				struct hidden {
					std::size_t position = 0;
					std::string name{ };
					std::string of{ };
					ASTNodeExpressionTypeNamePtr type{ };
				};
				std::vector<hidden> lengths{ };
				std::vector<std::pair<std::string, std::string>> capacities{ };
			};
			std::map<ASTNodeStatementFunctionUser const *, declared_extra> declared_extras{ };
			/// The LIB declaration a typed copy of one with a CFUNCTION parameter
			/// was made from
			std::map<ASTNodeStatementFunctionUser const *, ASTNodeStatementFunctionUser const *> foreign_origin{ };
			/// Where the call that made such a copy is, for its errors
			std::map<ASTNodeStatementFunctionUser const *, impl::source_location> foreign_call{ };
			/// The functions C is given pointers to, by callable type and signature
			std::map<std::string, ASTNodeStatementFunctionUser *> callback_adapters{ };
			/// By the callable's type
			std::map<TypePtr, ASTNodeStatementFunctionUser *> task_adapters{ };

			[[nodiscard]] class_info *class_of( TypePtr t ) {
				if( auto it = prog.classes.find( t ); it != prog.classes.end( ) ) {
					ensure_signed( it->second );
					return &it->second;
				}
				return nullptr;
			}

			// ************************************************************
			// Generic classes
			// ************************************************************
			/// The generic classes, by name
			std::map<std::string, ASTNodeStatementClass const *, std::less<>> generic_classes{ };
			/// A copy of a generic class made for types.  It is a class like any
			/// other, but it can be made at any time, so its signatures, member
			/// variables and functions are each checked when first needed
			struct class_instance {
				TypePtr type;
				/// How deep its types are nested
				unsigned depth;
				/// Where it was first used, for errors
				impl::source_location where;
				/// Whether it is used other than in what std.refl.valid found not to
				/// check.  Its errors are then the program's
				bool used;
				/// Whether finish_class_instances is done with it
				bool finished = false;
			};
			std::vector<class_instance> class_instances{ };
			std::map<std::string, std::size_t> class_instance_of{ };
			std::map<class_info const *, CheckState> signature_states{ };
			/// Whether the FUNCTIONs' and other classes' signatures are known, which
			/// those of the instances wait for
			bool signatures_ready = false;
			/// How many std.refl.valids are being answered
			unsigned attempts = 0;
			/// Destructors and constructors that the compiler calls on its own, to
			/// check once no class's member variables are being checked
			std::vector<ASTNodeStatementFunctionUser *> pending_functions{ };
			unsigned checking_members = 0;
			/// The interned types of instances that were dropped
			std::vector<ast::ASTNodeExpressionTypeNamePtr> dropped_types{ };

			/// Those used while answering std.refl.valids, which count once what was
			/// asked about checks, as its functions can then be called
			std::vector<std::size_t> asked_instances{ };

			void use_instance( std::size_t n ) {
				if( attempts > 0 ) {
					asked_instances.push_back( n );
				} else {
					class_instances[n].used = true;
				}
			}

			/// The class whose name a class's CONSTs start with
			[[nodiscard]] static std::string const &constants_of( ASTNodeStatementClass const &c ) {
				return c.generic ? c.generic->name : c.name;
			}

			/// For an error in a copy of a generic class, where it was first used
			[[nodiscard]] std::string made_at_label( ASTNodeStatementClass const *c ) const {
				if( not c or not c->generic ) {
					return { };
				}
				auto const it = class_instance_of.find( c->name );
				if( it == class_instance_of.end( ) or class_instances[it->second].where.in_prelude( ) ) {
					return { };
				}
				auto const &where = class_instances[it->second].where;
				return std::format( ".  {} is first used at {}", c->name, line_name( where.line, where.file ) );
			}

			[[nodiscard]] static bool is_number_param( std::vector<std::string> const &numbers, std::string const &name ) {
				return std::find( numbers.begin( ), numbers.end( ), name ) != numbers.end( );
			}

			/// The CONSTs that numbers given to generic classes stand for
			std::map<std::int64_t, TypePtr> number_types{ };
			/// How many copies of each generic class were made that have numbers
			std::map<std::string, unsigned> number_copies{ };

			/// What stands for a number where a generic class has its types
			[[nodiscard]] TypePtr number_type( std::int64_t value ) {
				auto &result = number_types[value];
				if( not result ) {
					auto literal = daw::make_unique<ast::ASTNodeExpressionValueInt64>( value );
					literal->checked_type = prog.types.get( "Int64" );
					auto c = daw::make_unique<ASTNodeStatementConst>( std::to_string( value ), std::move( literal ) );
					c->file = ast::SourceFile::Prelude;
					auto type = daw::make_unique<ASTNodeExpressionTypeName>( std::to_string( value ) );
					type->number = c.get( );
					prog.number_constants.push_back( std::move( c ) );
					prog.types.types.push_back( std::move( type ) );
					result = prog.types.types.back( ).get( );
				}
				return result;
			}

			/// An argument for a number of a generic class
			[[nodiscard]] TypePtr number_argument( ASTNodeExpressionTypeName &name, std::string const &what ) {
				fail_if( static_cast<bool>( name.outer ), std::format( "{} is a number, not the type {}", what, name.display_name( ) ) );
				bool const is_name = not name.value and not name.computed and not name.element and name.rank == 0 and
				                     name.type_args.empty( ) and name.extent_exprs.empty( );
				if( is_name ) {
					if( auto const t = find_alias( name.identifier ); t and t->number ) {
						return t;
					}
					fail_if( find_type( name.identifier, 0 ) != nullptr,
					         std::format( "{} is a number, not the type {}", what, name.identifier ) );
				}
				auto value = is_name ? ASTNodeExpressionPtr( daw::make_unique<ASTNodeIdentifier>( name.identifier ) )
				                     : clone_node( name.value );
				fail_if( not value, std::format( "{} is a number, not the type {}", what, name.display_name( ) ) );
				auto const int64 = prog.types.get( "Int64" );
				require_convertible( check_expr( *value, int64 ), int64, what );
				if( auto const known = constant_extent( *value ); known ) {
					return number_type( static_cast<std::int64_t>( *known ) );
				}
				// One that calls functions
				(void)evaluable( *value, int64, what, false );
				auto c = daw::make_unique<ASTNodeStatementConst>( what, std::move( value ) );
				c->line = name.line;
				c->file = name.file;
				auto *constant = c.get( );
				prog.number_constants.push_back( std::move( c ) );
				pending_constants.push_back(
				  pending_constant{ constant, int64, ctx ? ctx->function : nullptr, impl::error_location } );
				auto const worked_out = constant_extent( value_of( constant ) );
				fail_if( not worked_out, std::format( "{} must be a constant that the compiler can work out here", what ) );
				return number_type( static_cast<std::int64_t>( *worked_out ) );
			}

			/// The type of a generic class's copy for types, which is made when it
			/// is the first use of them
			[[nodiscard]] TypePtr instantiate_class( std::string const &name, std::vector<TypePtr> const &types ) {
				auto const found = generic_classes.find( name );
				fail_if( found == generic_classes.end( ),
				         std::format( "{} is not a generic CLASS, so it takes no ( of ... )", name ) );
				auto const &generic = *found->second;
				fail_if( types.size( ) != generic.type_params.size( ),
				         std::format( "CLASS {} takes {} type{}, not {}", name, generic.type_params.size( ),
				                      generic.type_params.size( ) == 1 ? "" : "s", types.size( ) ) );
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					auto const &param = generic.type_params[n];
					bool const number = is_number_param( generic.number_params, param );
					fail_if( number and not types[n]->number,
					         std::format( "{} of CLASS {} is a number, not the type {}", param, name, type_name( types[n] ) ) );
					fail_if( not number and types[n]->number,
					         std::format( "{} of CLASS {} is a type, not the number {}", param, name, type_name( types[n] ) ) );
				}
				auto full = name + "( of ";
				auto depth = 1U;
				bool of_handle = false;
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					auto const t = types[n];
					if( t->number ) {
						full += ( n == 0 ? "" : ", " ) + t->identifier;
						continue;
					}
					fail_if( is_any( t ), "Any can only be the type of a CATCH variable" );
					full += ( n == 0 ? "" : ", " ) + type_name( t );
					auto const element = prog.types.innermost( t );
					of_handle = of_handle or is_handle( element );
					if( auto it = class_instance_of.find( element->identifier ); it != class_instance_of.end( ) ) {
						depth = std::max( depth, class_instances[it->second].depth + 1U );
					}
				}
				full += " )";
				if( auto it = class_instance_of.find( full ); it != class_instance_of.end( ) ) {
					use_instance( it->second );
					return class_instances[it->second].type;
				}
				fail_if( depth > 16U, std::format( "CLASS {} uses itself with ever more types, such as {}...", name,
				                                   full.substr( 0, 80 ) ) );
				if( not generic.number_params.empty( ) ) {
					// One that uses itself with another number does not end by itself
					fail_if( ++number_copies[name] > 1000U,
					         std::format( "CLASS {} is used with more than 1000 different sets of numbers, the last {}, as if it "
					                      "uses itself with ever more numbers",
					                      name, full.substr( 0, 80 ) ) );
				}
				if( signatures_ready ) {
					require_class_where( generic, full, types );
				}
				auto copy = daw::make_unique<ASTNodeStatementClass>( full );
				copy->line = generic.line;
				copy->file = generic.file;
				copy->layout = generic.layout;
				copy->is_sendable = generic.is_sendable;
				copy->generic = &generic;
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					copy->type_bindings.emplace_back( generic.type_params[n], types[n] );
				}
				for( auto const &v : generic.variables ) {
					copy->append_variable( clone_node( v ) );
				}
				auto prepare = [&]( ASTNodeStatementFunction &f ) {
					if( f.name == generic.name ) {
						f.name = full;
					}
					f.type_bindings = copy->type_bindings;
					// As for a generic function, only code that can use a Handle can
					// use one made for it
					f.is_unsafe = f.is_unsafe or of_handle;
				};
				for( auto const &f : generic.functions ) {
					copy->append_function( clone_node( f ) );
					prepare( *copy->functions.back( ) );
				}
				for( auto const &op : generic.operators ) {
					auto o = daw::make_unique<ASTNodeStatementOperator>( clone_node( op->m_func ), op->m_precedence );
					o->line = op->line;
					o->file = op->file;
					prepare( *o->m_func );
					copy->append_operator( std::move( o ) );
				}
				if( generic.invariant_fn ) {
					auto cloned = daw::make_unique<ASTNodeStatementFunctionUser>( "$invariant" );
					cloned->access = ast::Access::Private;
					cloned->line = generic.invariant_fn->line;
					cloned->file = generic.invariant_fn->file;
					cloned->type_bindings = copy->type_bindings;
					cloned->is_unsafe = of_handle;
					cloned->owner = copy.get( );
					for( auto const &ic : generic.invariant_fn->contracts ) {
						std::vector<ASTNodeExpressionPtr> cloned_args{ };
						cloned_args.reserve( ic.message_args.size( ) );
						for( auto const &arg : ic.message_args ) {
							cloned_args.push_back( clone_node( arg ) );
						}
						cloned->contracts.push_back(
						  { clone_node( ic.condition ), true, clone_node( ic.message ), std::move( cloned_args ),
						    ic.condition_text } );
					}
					copy->invariant_fn = std::move( cloned );
				}
				auto const &decl = *copy;
				prog.function_classes.push_back( std::move( copy ) );
				auto const t = prog.types.get_class( decl, full );
				auto &ci = prog.classes[t];
				ci.decl = &decl;
				ci.type = t;
				class_instance_of[full] = class_instances.size( );
				class_instances.push_back( class_instance{ t, depth, impl::error_location, false } );
				use_instance( class_instances.size( ) - 1U );
				collect_class( ci );
				if( generic.name == "__Maybe" and generic.file == ast::SourceFile::Prelude ) {
					daw_fail_if( ci.members.size( ) != 2, "Unexpected members of __Maybe" );
					ci.present = ci.members[0];
					ci.maybe = ci.members[1];
				}
				if( generic.name == "__Boxed" and generic.file == ast::SourceFile::Prelude ) {
					daw_fail_if( ci.members.size( ) != 1, "Unexpected members of __Boxed" );
					ci.maybe = ci.members[0];
					ci.is_boxed = true;
				}
				if( ( generic.name == "View" or generic.name == "MutableView" ) and
				    generic.file == ast::SourceFile::Prelude ) {
					daw_fail_if( types.size( ) != 1, "View expects one type argument" );
					auto const viewed = types[0];
					bool const is_mut = generic.name == "MutableView";
					ci.is_view = true;
					ci.is_mutable_view = is_mut;
					ci.viewed_type = viewed;
					if( is_array( viewed ) or is_fixed_array( viewed ) ) {
						ci.is_contiguous_view = true;
						ci.view_element_type = prog.types.element_of( viewed );
						// Contiguous array views only need { data_ptr, count } (16 bytes, 2 registers)
						auto &mutable_decl = const_cast<ASTNodeStatementClass &>( *ci.decl );
						prog.member_of.erase( ci.members[1] );
						ci.members.erase( ci.members.begin( ) + 1 );
						mutable_decl.variables.erase( mutable_decl.variables.begin( ) + 1 );
					} else if( auto *tci = class_of( viewed ); tci ) {
						fail_if( tci->is_view, "A View cannot view another View; use .view( ) or .mutable_view( ) on the View instead" );
						auto const int64 = prog.types.get( "Int64" );
						auto const needs = std::format( "{}( of {} ): CLASS {} needs FUNCTION size( ) AS Int64 and "
						                                "OPERATOR []( index AS Int64 ){}",
						                                generic.name, type_name( viewed ), tci->decl->name,
						                                is_mut ? " and OPERATOR []=( index AS Int64, value )" : "" );
						ensure_signed( *tci );
						ASTNodeStatementFunctionUser *size_fn = nullptr;
						for( auto *mf : tci->methods ) {
							if( mf->name == "size" and mf->params.empty( ) ) {
								size_fn = mf;
								break;
							}
						}
						fail_if( not size_fn, needs );
						check_access( size_fn->access, *tci, std::format( "size of {}", tci->decl->name ) );
						fail_if( size_fn->checked_result_type != int64, needs );
						ASTNodeStatementFunctionUser *getter = nullptr;
						for( auto *gf : tci->getters ) {
							if( gf->params.size( ) != 1 ) {
								continue;
							}
							auto const &param = *gf->params[0];
							if( param.type and param.checked_type == int64 ) {
								getter = gf;
								break;
							}
							if( not getter and
							    ( not param.type or implicitly_convertible( int64, param.checked_type ) ) ) {
								getter = gf;
							}
						}
						fail_if( not getter, needs );
						check_access( getter->access, *tci, std::format( "OPERATOR [] of {}", tci->decl->name ) );
						if( getter->is_generic( ) ) {
							getter = instantiate( *getter, { int64 } );
						}
						fail_if( not getter->checked_result_type,
						         std::format( "OPERATOR [] of CLASS {} needs a result", tci->decl->name ) );
						ci.view_size = size_fn;
						ci.view_getter = getter;
						ci.view_element_type = getter->checked_result_type;
						if( is_mut ) {
							auto *setter = find_setter( *tci, *getter );
							fail_if( not setter, needs );
							check_access( setter->access, *tci, std::format( "OPERATOR []= of {}", tci->decl->name ) );
							ci.view_setter = setter;
						}
					} else {
						fail( std::format( "{}( of {} ): {} is not viewable (needs an array, fixed array, or a "
						                   "CLASS with size( ) AS Int64 and OPERATOR []( index AS Int64 ))",
						                   generic.name, type_name( viewed ), type_name( viewed ) ) );
					}
					// Bind __Element so View / MutableView methods resolve their element type
					auto &mutable_decl = const_cast<ASTNodeStatementClass &>( *ci.decl );
					mutable_decl.type_bindings.emplace_back( "__Element", ci.view_element_type );
					for( auto *fn : class_functions( ci ) ) {
						fn->type_bindings.emplace_back( "__Element", ci.view_element_type );
					}
				}
				return t;
			}

			/// An error when a generic class's WHERE is FALSE for types
			void require_class_where( ASTNodeStatementClass const &generic, std::string const &full,
			                          std::vector<TypePtr> const &types ) {
				if( not generic.where ) {
					return;
				}
				auto f = daw::make_unique<ASTNodeStatementFunctionUser>( generic.name );
				f->line = generic.line;
				f->file = generic.file;
				f->where = clone_node( generic.where );
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					f->type_bindings.emplace_back( generic.type_params[n], types[n] );
				}
				auto const why = unmet_where( *f, { }, full );
				fail_if( not why.empty( ), std::format( "CLASS {} {}", generic.name, why ) );
			}

			/// Resolves the signatures of an instance's functions, the first time
			void ensure_signed( class_info &ci ) {
				if( not ci.decl->generic or not signatures_ready ) {
					return;
				}
				auto &st = signature_states[&ci];
				if( st != CheckState::NotStarted ) {
					return;
				}
				st = CheckState::InProgress;
				// An error in an attempt can have left some of it
				ci.has_default_constructor = false;
				ci.default_constructor = nullptr;
				ci.copy_constructor = nullptr;
				auto types = std::vector<TypePtr>( );
				for( auto const &[name, t] : ci.decl->type_bindings ) {
					types.push_back( t );
				}
				require_class_where( *ci.decl->generic, ci.decl->name, types );
				for( auto *f : class_functions( ci ) ) {
					prepare_signature( *f );
				}
				classify_constructors( ci );
				check_index_operators( ci );
				check_conversion_operators( ci );
				st = CheckState::Done;
			}

			/// Checks the functions of an instance that the compiler calls on its
			/// own when there is an object of it
			void ensure_lifetime( class_info &ci, bool made_by_default ) {
				if( not ci.decl->generic ) {
					return;
				}
				auto later = [&]( ASTNodeStatementFunctionUser const *f ) {
					if( f and states[f] == CheckState::NotStarted ) {
						pending_functions.push_back( const_cast<ASTNodeStatementFunctionUser *>( f ) );
					}
				};
				later( ci.destructor );
				later( ci.copy_constructor );
				if( made_by_default ) {
					later( ci.default_constructor );
				}
				check_pending_functions( );
			}

			void check_pending_functions( ) {
				while( checking_members == 0 and not pending_functions.empty( ) ) {
					auto *f = pending_functions.back( );
					pending_functions.pop_back( );
					ensure_checked( *f );
				}
			}

			/// Checks what every instance needs for its code to be generated.  An
			/// instance that was only asked about, and does not check, is dropped
			void finish_class_instances( ) {
				// Those the program uses are first, as checking them can use others
				auto next = [&] {
					auto unused = class_instances.size( );
					for( std::size_t n = 0; n < class_instances.size( ); ++n ) {
						if( class_instances[n].finished ) {
							continue;
						}
						if( class_instances[n].used ) {
							return n;
						}
						unused = std::min( unused, n );
					}
					return unused;
				};
				for( auto n = next( ); n < class_instances.size( ); n = next( ) ) {
					class_instances[n].finished = true;
					auto const instance = class_instances[n];
					auto const here = impl::location_scope( instance.where.line, instance.where.file );
					auto finish = [&] {
						auto &ci = prog.classes.at( instance.type );
						ensure_signed( ci );
						ensure_members( ci );
						ensure_lifetime( ci, false );
					};
					if( instance.used ) {
						finish( );
					} else if( not attempt( finish ) ) {
						drop_class( instance.type );
					}
				}
			}

			/// Forgets an instance that does not check, and what mentions it
			void drop_class( TypePtr t ) {
				auto &ci = prog.classes.at( t );
				auto const name = t->identifier;
				auto const mentions = [&]( TypePtr x ) {
					return x and x->identifier == name;
				};
				for( auto const *m : ci.members ) {
					prog.member_of.erase( m );
				}
				auto functions = daw::vector<ASTNodeStatementFunctionUser const *>( );
				for( auto const *f : prog.functions ) {
					bool const uses = f->owner == ci.decl or mentions( f->checked_result_type ) or
					                  std::any_of( f->params.begin( ), f->params.end( ),
					                               [&]( auto const &p ) { return mentions( p->checked_type ); } );
					if( not uses ) {
						functions.push_back( f );
					}
				}
				prog.functions = std::move( functions );
				member_states.erase( &ci );
				copyable_states.erase( &ci );
				signature_states.erase( &ci );
				prog.classes.erase( t );
				class_instance_of.erase( name );
				auto types = daw::vector<ast::ASTNodeExpressionTypeNamePtr>( );
				for( auto &x : prog.types.types ) {
					if( x->identifier == name ) {
						dropped_types.push_back( std::move( x ) );
					} else {
						types.push_back( std::move( x ) );
					}
				}
				prog.types.types = std::move( types );
			}

			/// Whether code can be generated for a class now
			[[nodiscard]] bool is_complete( class_info const &ci ) {
				auto const members = member_states[&ci];
				if( not ci.decl->generic ) {
					return members != CheckState::InProgress;
				}
				auto done = [&]( ASTNodeStatementFunctionUser const *f ) {
					return not f or states[f] == CheckState::Done;
				};
				return members == CheckState::Done and done( ci.destructor ) and done( ci.copy_constructor );
			}

			[[nodiscard]] class_info &class_of( ASTNodeStatementClass const *decl ) {
				for( auto &[t, ci] : prog.classes ) {
					if( ci.decl == decl ) {
						return ci;
					}
				}
				impl::do_error( "Unexpected class" );
			}

			/// The class whose member function is being checked, if any
			[[nodiscard]] class_info *current_class( ) {
				if( not ctx or not ctx->function->owner ) {
					return nullptr;
				}
				return &class_of( ctx->function->owner );
			}

			/// The class of self where code is checked: the current class, or in a
			/// lambda, the class of the self it captured, through nested lambdas
			[[nodiscard]] class_info *self_class( ) {
				auto *ci = current_class( );
				while( ci and ci->is_lambda ) {
					class_info *next = nullptr;
					for( auto const &c : ci->captures ) {
						if( is_me( c.decl->name ) ) {
							next = class_of( c.decl->checked_type );
						}
					}
					ci = next;
				}
				return ci;
			}

			/// self, the object a member function runs on.  Like a keyword, its case
			/// does not matter
			[[nodiscard]] static bool is_me( std::string_view name ) {
				constexpr std::string_view self = "self";
				if( name.size( ) != self.size( ) ) {
					return false;
				}
				for( std::size_t n = 0; n < self.size( ); ++n ) {
					auto const c = name[n];
					if( ( c >= 'A' and c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c ) != self[n] ) {
						return false;
					}
				}
				return true;
			}

			[[nodiscard]] static bool is_old( std::string_view name ) {
				constexpr std::string_view word = "old";
				if( name.size( ) != word.size( ) ) {
					return false;
				}
				for( std::size_t n = 0; n < word.size( ); ++n ) {
					auto const c = name[n];
					if( ( c >= 'A' and c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c ) != word[n] ) {
						return false;
					}
				}
				return true;
			}

			bool in_contract_clause = false;
			bool in_contract_post = false;
			bool in_contract_old = false;
			std::set<ASTNodeStatementClass const *> invariant_checked{ };

			[[nodiscard]] static ASTNodeStatementVar *find_member( class_info const &ci,
			                                                       std::string_view name ) {
				for( auto *m : ci.members ) {
					if( m->identifier->identifier_name == name ) {
						return m;
					}
				}
				return nullptr;
			}

			[[nodiscard]] static bool has_method( class_info const &ci,
			                                      std::string_view name ) {
				for( auto const *f : ci.methods ) {
					if( f->name == name ) {
						return true;
					}
				}
				return false;
			}

			/// PRIVATE members are only accessible to the class's own functions
			/// The class whose CONSTs can be used by name while checking a CONST
			/// or member variable of it outside its functions
			std::string const_owner{ };

			void check_access( Access access, class_info const &ci,
			                   std::string const &what ) {
				fail_if( access == Access::Private and
				           not( ctx and ctx->function->owner == ci.decl ),
				         std::format( "{} is PRIVATE to CLASS {}", what, ci.decl->name ) );
			}

			/// Works out the types of a class's member variables, checking their
			/// initializers.  A class cannot contain itself.  An array of it is not
			/// containing it, as the elements are on the heap
			void ensure_members( class_info &ci ) {
				auto &st = member_states[&ci];
				if( st == CheckState::Done ) {
					return;
				}
				fail_if( st == CheckState::InProgress,
				         std::format( "CLASS {} contains itself.  Use an array for recursive "
				                      "data",
				                      ci.decl->name ) );
				st = CheckState::InProgress;
				auto *saved = std::exchange( ctx, nullptr );
				// A member's value can use the class's CONSTs by name
				auto saved_owner = std::exchange( const_owner, constants_of( *ci.decl ) );
				auto const *saved_bindings = std::exchange( outer_bindings, &ci.decl->type_bindings );
				auto const *saved_class = std::exchange( outer_class, ci.decl );
				++checking_members;
				fail_if( ci.decl->layout == ClassLayout::Union and ci.members.empty( ),
				         std::format( "CLASS {} is LAYOUT UNION, so it needs a member variable", ci.decl->name ) );
				for( auto *m : ci.members ) {
					auto const what = std::format( "In CLASS {}: the member variable {}",
					                               ci.decl->name, m->identifier->identifier_name );
					TypePtr t = m->type ? resolve_type( *m->type ) : nullptr;
					if( m->rhs ) {
						auto r = check_expr( *m->rhs, t );
						if( t ) {
							require_convertible( r, t, what );
						} else {
							fail_if( not r, what + " needs a value" );
							t = r;
						}
					}
					fail_if( not t, what + " needs a type or a value" );
					// An array's elements are on the heap, so an array of a class,
					// even this one, does not contain it.  Nor does a __Boxed.  A fixed array's elements
					// are in place, so it does
					if( auto *mc = class_of( prog.types.in_place( t ) ); mc and not ci.is_boxed ) {
						ensure_members( *mc );
						bool const made = not m->rhs and m != ci.maybe;
						fail_if( made and not mc->has_default_constructor,
						         std::format( "{} needs a value, as CLASS {} has no constructor "
						                      "that takes no arguments",
						                      what, mc->decl->name ) );
						ensure_lifetime( *mc, made );
					}
					fail_if( is_handle( prog.types.innermost( t ) ) and
					           m->access != Access::Private,
					         what + " is a Handle, which is unsafe, so it must be PRIVATE" );
					if( ci.decl->layout == ClassLayout::Union ) {
						check_union_member( *m, t, what );
					}
					fail_if( ci.decl->layout == ClassLayout::C and not is_c_value( t ),
					         std::format( "{} is a {}, which C does not have.  CLASS {} is LAYOUT C, "
					                      "so its member variables can only be numbers, Booleans, "
					                      "Char8s, Bytes, Handles, LAYOUT C classes and fixed arrays "
					                      "of them",
					                      what, type_name( t ), ci.decl->name ) );
					m->checked_type = t;
				}
				ctx = saved;
				const_owner = std::move( saved_owner );
				outer_bindings = saved_bindings;
				outer_class = saved_class;
				--checking_members;
				st = CheckState::Done;
				check_pending_functions( );
			}

			/// Whether test is true of a type or anything it holds.  A class can hold
			/// an array of itself, so each class is only looked at once
			template<typename Test>
			[[nodiscard]] bool any_held( TypePtr type, Test const &test ) {
				auto seen = std::set<TypePtr>( );
				auto next = std::vector<TypePtr>{ type };
				while( not next.empty( ) ) {
					auto const t = prog.types.innermost( next.back( ) );
					next.pop_back( );
					if( not seen.insert( t ).second ) {
						continue;
					}
					auto *ci = class_of( t );
					if( ci ) {
						ensure_members( *ci );
					}
					if( test( t, ci ) ) {
						return true;
					}
					if( ci ) {
						for( auto const *m : ci->members ) {
							next.push_back( m->checked_type );
						}
					}
				}
				return false;
			}

			/// Why a type is more than its bits, or nothing when it is not:
			/// std.bit_cast and std.read_as can make one from bits, and give them.
			/// Anything the program can see all of is, unless it refers to memory
			[[nodiscard]] std::string not_plain( TypePtr t ) {
				auto const info = get_type_info( t );
				switch( info.kind ) {
				case TypeKind::Boolean:
				case TypeKind::SignedInteger:
				case TypeKind::UnsignedInteger:
				case TypeKind::Float:
				case TypeKind::Byte:
				case TypeKind::Char8:
				case TypeKind::CodePoint:
				case TypeKind::Enum:
					return { };
				case TypeKind::Vector:
					return is_mask( t ) ? std::format( "{} is a mask, whose lanes are not bytes", type_name( t ) ) : std::string( );
				case TypeKind::FixedArray:
					return not_plain( prog.types.element_of( t ) );
				case TypeKind::Handle:
				case TypeKind::Array:
				case TypeKind::Any:
					return std::format( "{} refers to memory", type_name( t ) );
				case TypeKind::Class:
					break;
				}
				auto *ci = class_of( t );
				if( not ci ) {
					return std::format( "{} is not known", type_name( t ) );
				}
				ensure_members( *ci );
				if( t == prog.string_type ) {
					return "String refers to memory";
				}
				if( ci->is_lambda or ci->maybe ) {
					return std::format( "{} is made by the compiler", type_name( t ) );
				}
				if( ci->destructor or ci->copy_constructor ) {
					return std::format( "{} has a {}", type_name( t ), ci->destructor ? "destructor" : "copy constructor" );
				}
				if( ci->decl->layout == ClassLayout::Union ) {
					return std::format( "{} is LAYOUT UNION, and nothing says which member it holds", type_name( t ) );
				}
				if( ci->members.empty( ) ) {
					return std::format( "{} has no member variables", type_name( t ) );
				}
				for( auto const *m : ci->members ) {
					if( m->access == Access::Private ) {
						return std::format( "{}.{} is private", type_name( t ), m->identifier->identifier_name );
					}
					if( auto why = not_plain( m->checked_type ); not why.empty( ) ) {
						return why;
					}
				}
				return { };
			}

			/// Whether a type, or anything in it, has a destructor or copy
			/// constructor, which would run whatever its memory holds
			[[nodiscard]] bool has_lifetime( TypePtr t ) {
				return any_held( t, []( TypePtr, class_info const *ci ) {
					return ci and ( ci->destructor or ci->copy_constructor );
				} );
			}

			/// The members of a LAYOUT UNION share their memory, and nothing says
			/// which one it holds, so they can only be plain values
			void check_union_member( ASTNodeStatementVar const &m, TypePtr t, std::string const &what ) {
				fail_if( static_cast<bool>( m.rhs ),
				         what + " cannot have a value, as it shares its memory with the others.  A LAYOUT "
				                "UNION starts as all zeros" );
				fail_if( not is_c_value( t ) or has_lifetime( t ),
				         std::format( "{} is a {}.  The member variables of a LAYOUT UNION can only be numbers, "
				                      "Booleans, Char8s, Bytes, Handles, LAYOUT C or LAYOUT UNION classes with no "
				                      "destructor or copy constructor, in them or their members, and fixed arrays of them",
				                      what, type_name( t ) ) );
			}

			/// Whether a type has a LAYOUT UNION with a Float in it
			[[nodiscard]] bool has_float_union( TypePtr t, bool in_union = false ) {
				t = prog.types.innermost( t );
				auto *ci = class_of( t );
				if( not ci ) {
					return in_union and get_type_info( t ).kind == TypeKind::Float;
				}
				ensure_members( *ci );
				in_union = in_union or ci->decl->layout == ClassLayout::Union;
				return std::any_of( ci->members.begin( ), ci->members.end( ), [&]( auto const *m ) {
					return has_float_union( m->checked_type, in_union );
				} );
			}

			/// What a member of a LAYOUT UNION has depends on which one was last
			/// assigned, so only assigning to one is safe
			void check_union_access( class_info const &ci, ASTNodeExpression const &e, std::string const &member ) const {
				fail_if( ci.decl->layout == ClassLayout::Union and not( ctx and ctx->function->is_unsafe ) and
				           not assigned_places.contains( &e ),
				         std::format( "Reading {}.{} is an unsafe operation, as CLASS {} is LAYOUT UNION, so it "
				                      "can only be done in an UNSAFE FUNCTION",
				                      ci.decl->name, member, ci.decl->name ) );
			}

			/// Notes the variable or member an assignment changes, and those it is in
			void note_assigned( ASTNodeExpression const *e ) {
				while( e ) {
					assigned_places.insert( e );
					if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ); b ) {
						e = b->expression.get( );
					} else if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); m ) {
						e = m->object.get( );
					} else if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e ); ix ) {
						e = ix->target.get( );
					} else {
						return;
					}
				}
			}

			/// Before a class is constructed.  Constructing only needs its
			/// constructors, so a member initializer can make the class it is in,
			/// e.g. VAR children = Node[0] in CLASS Node
			void ensure_members_for_construction( class_info &ci ) {
				if( member_states[&ci] != CheckState::InProgress ) {
					ensure_members( ci );
				}
				ensure_lifetime( ci, false );
			}

			/// Registers a class's type, so that it can be used before its members
			/// are checked
			void register_class( ASTNodeStatementClass &c ) {
				for( auto const &a : c.aliases ) {
					class_alias_names.insert( a->identifier->identifier );
				}
				fail_if( c.name == "Type", "CLASS Type: Type is what a parameter that is a type is declared "
				                           "as, T as Type const" );
				fail_if( generic_classes.contains( c.name ) or find_type( c.name, 0 ) != nullptr,
				         std::format( "CLASS {}: {} is already a type", c.name, c.name ) );
				if( not c.type_params.empty( ) ) {
					check_type_names( std::format( "CLASS {}", c.name ), c.type_params );
					generic_classes.emplace( c.name, &c );
					return;
				}
				auto t = prog.types.get_class( c, c.name );
				auto &ci = prog.classes[t];
				ci.decl = &c;
				ci.type = t;
			}

			// ************************************************************
			// Enums
			// ************************************************************
			/// Registers an ENUM's type.  Its numbers are worked out later, by
			/// number_enum, as they can use CONSTs
			void register_enum( ASTNodeStatementEnum &e ) {
				auto const here = impl::location_scope( e.line, e.file );
				fail_if( e.name == "Type", "ENUM Type: Type is what a parameter that is a type is declared "
				                           "as, T as Type const" );
				fail_if( generic_classes.contains( e.name ) or find_type( e.name, 0 ) != nullptr,
				         std::format( "ENUM {}: {} is already a type", e.name, e.name ) );
				auto held = type_info{ TypeKind::Boolean, 0 };
				bool const known = builtin_type_info( e.underlying, held );
				bool const integer = held.kind == TypeKind::SignedInteger or held.kind == TypeKind::UnsignedInteger;
				fail_if( not known or not integer or held.bits > 64U,
				         std::format( "ENUM {}: it is held as an integer of up to 64 bits, such as UInt8 or Int32, "
				                      "not {}",
				                      e.name, e.underlying ) );
				// Interned now, as debug information needs it
				(void)prog.types.get( e.underlying );
				auto names = std::set<std::string_view>( );
				for( auto const &v : e.values ) {
					auto const at = impl::location_scope( v.line, e.file );
					fail_if( not names.insert( v.name ).second,
					         std::format( "ENUM {}: {} is declared twice", e.name, v.name ) );
				}
				prog.enums.push_back( prog.types.get_enum( e ) );
			}

			/// The number an ENUM's value is given with =: integer literals and
			/// CONSTs, and +, -, *, /, %, <<, >>, &, |, ^ and ! of them.  Empty when
			/// it is anything else, or does not fit in 65 bits
			[[nodiscard]] static std::optional<__int128> enum_number( ASTNodeExpression const &e ) {
				constexpr auto limit = __int128{ 1 } << 64;
				auto in_range = []( __int128 v ) {
					return v >= -limit and v <= limit ? std::optional<__int128>( v ) : std::nullopt;
				};
				if( auto const c = constant_value( e ); c ) {
					auto const *v = std::get_if<__int128>( &*c );
					return v ? in_range( *v ) : std::nullopt;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return enum_number( *b->expression );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c ? enum_number( value_of( c ) ) : std::nullopt;
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				auto const right = op and op->right ? enum_number( *op->right ) : std::nullopt;
				if( not right ) {
					return std::nullopt;
				}
				auto const &name = op->identifier;
				if( not op->left ) {
					return name == "-"   ? in_range( -*right )
					       : name == "+" ? right
					                     : std::nullopt;
				}
				auto const left = enum_number( *op->left );
				if( not left ) {
					return std::nullopt;
				}
				auto product = __int128{ 0 };
				if( name == "+" ) {
					return in_range( *left + *right );
				}
				if( name == "-" ) {
					return in_range( *left - *right );
				}
				if( name == "*" ) {
					return __builtin_mul_overflow( *left, *right, &product ) ? std::nullopt : in_range( product );
				}
				if( ( name == "/" or name == "%" ) and *right != 0 ) {
					return in_range( name == "/" ? *left / *right : *left % *right );
				}
				if( name == "<<" and *right >= 0 and *right < 64 ) {
					return __builtin_mul_overflow( *left, __int128{ 1 } << *right, &product ) ? std::nullopt
					                                                                          : in_range( product );
				}
				if( name == ">>" and *right >= 0 and *right < 64 ) {
					return in_range( *left >> *right );
				}
				if( name == "&" ) {
					return in_range( *left & *right );
				}
				if( name == "|" ) {
					return in_range( *left | *right );
				}
				if( name == "^" ) {
					return in_range( *left ^ *right );
				}
				return std::nullopt;
			}

			/// Works out the numbers of an ENUM's values, the first time
			void number_enum( ASTNodeStatementEnum const &decl ) {
				if( decl.is_numbered ) {
					return;
				}
				auto &e = const_cast<ASTNodeStatementEnum &>( decl );
				auto const here = impl::location_scope( e.line, e.file );
				fail_if( e.is_numbering, std::format( "ENUM {}: the number of one of its values uses the ENUM", e.name ) );
				e.is_numbering = true;
				auto const held = prog.types.get( e.underlying );
				auto next = __int128{ 0 };
				auto names = std::map<__int128, std::string_view>( );
				for( auto &v : e.values ) {
					auto const at = impl::location_scope( v.line, e.file );
					if( v.value ) {
						auto const t = check_expr( *v.value, held );
						auto const number = t and is_integer( t ) ? enum_number( *v.value ) : std::nullopt;
						fail_if( not number,
						         std::format( "ENUM {}: the number of {} has to be an integer constant, such as 3, a "
						                      "CONST, or 1 << 4",
						                      e.name, v.name ) );
						next = *number;
					}
					fail_if( not integer_fits( next, held ),
					         std::format( "ENUM {}: the number of {} does not fit in {}", e.name, v.name, e.underlying ) );
					auto const [it, is_new] = names.emplace( next, v.name );
					fail_if( not is_new, std::format( "ENUM {}: {} and {} are the same number.  For another name, use "
					                                  "CONST {} = {}.{}",
					                                  e.name, it->second, v.name, v.name, e.name, it->second ) );
					v.number = next;
					++next;
				}
				e.is_numbering = false;
				e.is_numbered = true;
			}

			/// Which of an ENUM's values has a number, or empty
			[[nodiscard]] std::optional<std::size_t> enum_index( TypePtr t, __int128 number ) {
				number_enum( *t->enum_decl );
				auto const &values = t->enum_decl->values;
				for( std::size_t n = 0; n < values.size( ); ++n ) {
					if( values[n].number == number ) {
						return n;
					}
				}
				return std::nullopt;
			}

			/// An expression for the value of an ENUM with a number
			[[nodiscard]] ASTNodeExpressionPtr enum_literal( TypePtr t, __int128 number, ASTNode const &where ) {
				auto const index = enum_index( t, number );
				fail_if( not index, std::format( "Unexpected value of ENUM {}", type_name( t ) ) );
				auto literal = daw::make_unique<ASTNodeExpressionValueEnum>( t->identifier, *index );
				literal->line = where.line;
				literal->file = where.file;
				return literal;
			}

			/// The function each ENUM's AS String calls, by its type
			std::map<TypePtr, ASTNodeStatementFunctionUser *> enum_texts{ };

			/// FUNCTION ( value AS Enum ) AS String
			///   SWITCH value
			///     CASE Enum.name
			///       RETURN "name"
			///     ...
			[[nodiscard]] ASTNodeStatementFunctionUser *enum_text( TypePtr t ) {
				if( auto it = enum_texts.find( t ); it != enum_texts.end( ) ) {
					return it->second;
				}
				auto const &decl = *t->enum_decl;
				auto const here = impl::location_scope( decl.line, decl.file );
				auto locate = [&]( auto node ) {
					node->line = decl.line;
					node->file = decl.file;
					return node;
				};
				auto f = locate( daw::make_unique<ASTNodeStatementFunctionUser>( "text of " + type_name( t ) ) );
				auto param = locate( daw::make_unique<ASTNodeStatementFunctionParam>( "value" ) );
				param->type = daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U );
				f->params.push_back( std::move( param ) );
				f->result_type = daw::make_unique<ASTNodeExpressionTypeName>( "String", 0U );
				auto choose =
				  locate( daw::make_unique<ASTNodeStatementSwitch>( locate( daw::make_unique<ASTNodeIdentifier>( "value" ) ) ) );
				for( std::size_t n = 0; n < decl.values.size( ); ++n ) {
					auto text = locate( daw::make_unique<ASTNodeExpressionValueString>( decl.values[n].name ) );
					text->escaped = false;
					auto body = locate( daw::make_unique<ASTNodeBlock>( ) );
					body->append( locate( daw::make_unique<ASTNodeStatementReturn>( std::move( text ) ) ) );
					auto values = daw::vector<ast::ASTNodeSwitchCaseValuePtr>( );
					values.push_back( locate( daw::make_unique<ASTNodeSwitchCaseValue>(
					  locate( daw::make_unique<ASTNodeExpressionValueEnum>( t->identifier, n ) ) ) ) );
					choose->cases.push_back(
					  locate( daw::make_unique<ASTNodeSwitchCase>( std::move( values ), std::move( body ) ) ) );
				}
				f->body = locate( daw::make_unique<ASTNodeBlock>( ) );
				f->body->append( std::move( choose ) );
				auto *result = f.get( );
				prog.instances.push_back( std::move( f ) );
				enum_texts[t] = result;
				prepare_signature( *result );
				ensure_checked( *result );
				return result;
			}

			/// Sorts a class's members and functions into constructors, the
			/// destructor and member functions
			void collect_class( class_info &ci ) {
				auto const &c = *ci.decl;
				for( auto const &op : c.operators ) {
					auto *f = dynamic_cast<ASTNodeStatementFunctionUser *>( op->m_func.get( ) );
					fail_if( not f, "Unexpected operator definition" );
					f->owner = &c;
					if( f->name == "AS" ) {
						ci.conversions.push_back( f );
					} else if( f->name == "()" ) {
						// Called as a member function named ()
						ci.methods.push_back( f );
					} else {
						( f->name == "[]" ? ci.getters : ci.setters ).push_back( f );
					}
				}
				for( auto const &v : c.variables ) {
					auto const &name = v->identifier->identifier_name;
					fail_if( find_member( ci, name ) != nullptr,
					         std::format( "CLASS {}: {} is declared twice", c.name, name ) );
					fail_if( is_me( name ), std::format( "CLASS {}: self cannot be a member name",
					                                     c.name ) );
					ci.members.push_back( v.get( ) );
					prog.member_of[v.get( )] = &ci;
				}
				if( c.invariant_fn ) {
					c.invariant_fn->owner = &c;
					auto const here = impl::location_scope( c.invariant_fn->line, c.invariant_fn->file );
					fail_if( c.layout == ClassLayout::Union,
					         std::format( "CLASS {}: a LAYOUT UNION class cannot have an Invariant", c.name ) );
					for( auto const &v : c.variables ) {
						fail_if( v->access != Access::Private,
						         std::format( "CLASS {}: Invariant requires member VAR {} to be PRIVATE",
						                      c.name, v->identifier->identifier_name ) );
					}
				}
				for( auto const &fn : c.functions ) {
					auto *f = dynamic_cast<ASTNodeStatementFunctionUser *>( fn.get( ) );
					fail_if( not f, "Unexpected member function" );
					f->owner = &c;
					if( f->name == c.name ) {
						f->is_constructor = true;
						fail_if( static_cast<bool>( f->result_type ),
						         std::format( "CLASS {}: a constructor has no result type", c.name ) );
						ci.constructors.push_back( f );
					} else if( f->name.starts_with( '~' ) ) {
						f->is_destructor = true;
						fail_if( ci.destructor != nullptr,
						         std::format( "CLASS {} has more than one destructor", c.name ) );
						fail_if( static_cast<bool>( f->result_type ),
						         std::format( "CLASS {}: a destructor has no result type", c.name ) );
						ci.destructor = f;
					} else {
						fail_if( find_member( ci, f->name ) != nullptr,
						         std::format( "CLASS {}: {} is both a member variable and a "
						                      "member function",
						                      c.name, f->name ) );
						ci.methods.push_back( f );
					}
				}
			}

			/// After the signatures are known: the copy and default constructors
			void classify_constructors( class_info &ci ) {
				if( ci.constructors.empty( ) ) {
					ci.has_default_constructor = true;
					return;
				}
				for( auto *f : ci.constructors ) {
					if( missing_names.contains( f ) ) {
						continue;
					}
					// A constructor that takes just the class is its copy constructor,
					// which only classes that cannot otherwise be copied have
					if( f->params.size( ) == 1 and f->params[0]->type and
					    f->params[0]->checked_type == ci.type ) {
						fail_if( ci.copy_constructor,
						         std::format( "CLASS {} has more than one copy constructor",
						                      ci.decl->name ) );
						fail_if( static_cast<bool>( f->where ),
						         std::format( "CLASS {}: a copy constructor cannot have a WHERE", ci.decl->name ) );
						ci.copy_constructor = f;
						continue;
					}
					fail_if( f->where and accepts_count( *f, 0 ),
					         std::format( "CLASS {}: a constructor that takes no arguments cannot have a WHERE",
					                      ci.decl->name ) );
					if( accepts_count( *f, 0 ) ) {
						fail_if( ci.has_default_constructor,
						         std::format( "CLASS {} has more than one constructor that "
						                      "takes no arguments",
						                      ci.decl->name ) );
						ci.has_default_constructor = true;
						ci.default_constructor = f;
					}
				}
			}

			/// Whether objects of type t can be copied.  A Handle itself can, in
			/// UNSAFE code; it is the classes holding one that cannot
			[[nodiscard]] bool type_copyable( TypePtr t ) {
				if( is_array( t ) or is_fixed_array( t ) ) {
					return type_copyable( prog.types.element_of( t ) );
				}
				auto *c = class_of( t );
				return not c or compute_copyable( *c );
			}

			/// Why an object of type t cannot be given to another thread, or empty
			/// when it can.  An object is only ever in one place, so it is what a
			/// Handle refers to that two threads could share: a Handle on its own,
			/// or an object whose copies refer to the same thing
			[[nodiscard]] std::string not_sendable( TypePtr t, std::set<TypePtr> &seen ) {
				if( is_array( t ) or is_fixed_array( t ) ) {
					return not_sendable( prog.types.element_of( t ), seen );
				}
				if( is_handle( t ) ) {
					return "a Handle can refer to what another thread uses";
				}
				auto *ci = class_of( t );
				if( not ci or not seen.insert( t ).second ) {
					return { };
				}
				if( ci->is_view ) {
					return "a View cannot leave the function that made it";
				}
				ensure_members_for_construction( *ci );
				// UNSAFE SENDABLE speaks for the class's own Handles.  Its other members,
				// such as those of a generic class's types, still have to be sendable
				if( ci->copy_constructor and not ci->decl->is_sendable ) {
					return std::format( "{} has a copy constructor, so its copies can share what its Handle refers to",
					                    type_name( t ) );
				}
				for( auto const &c : ci->captures ) {
					if( auto why = not_sendable( c.decl->checked_type, seen ); not why.empty( ) ) {
						return std::format( "it captures {}: {}", c.decl->name, why );
					}
				}
				for( auto const *m : ci->members ) {
					// A class that holds a Handle and cannot be copied is its only owner
					auto const mt = m->checked_type;
					if( not mt or is_handle( prog.types.innermost( mt ) ) ) {
						continue;
					}
					if( auto why = not_sendable( mt, seen ); not why.empty( ) ) {
						return std::format( "its member {} cannot be sent: {}", m->identifier->identifier_name, why );
					}
				}
				return { };
			}

			/// A class that holds a Handle, or a member that cannot be copied, can
			/// only be moved, unless it has a copy constructor
			bool compute_copyable( class_info &ci ) {
				auto &state = copyable_states[&ci];
				if( state == CheckState::Done ) {
					return ci.copyable;
				}
				if( ci.is_view ) {
					ci.copyable = true;
					state = CheckState::Done;
					return true;
				}
				if( state == CheckState::InProgress ) {
					// Through an array or a Box of itself; whether it can be copied is up
					// to its other members
					copyable_assumed = true;
					return true;
				}
				state = CheckState::InProgress;
				++copyable_depth;
				if( member_states[&ci] == CheckState::NotStarted ) {
					ensure_members( ci );
				}
				for( auto const *m : ci.members ) {
					auto const mt = m->checked_type;
					if( not mt ) {
						// Still being checked
						copyable_assumed = true;
						continue;
					}
					auto const &member = m->identifier->identifier_name;
					if( is_handle( prog.types.innermost( mt ) ) ) {
						ci.not_copyable_reason = std::format( "its member {} is a Handle", member );
					} else if( not type_copyable( mt ) ) {
						ci.not_copyable_reason =
						  std::format( "its member {} cannot be copied", member );
					}
					if( not ci.not_copyable_reason.empty( ) ) {
						break;
					}
				}
				for( auto const &c : ci.captures ) {
					if( ci.not_copyable_reason.empty( ) and not type_copyable( c.decl->checked_type ) ) {
						ci.not_copyable_reason = std::format( "it has {}, which cannot be copied", c.decl->name );
					}
				}
				--copyable_depth;
				// That it can be copied is only certain once nothing it depends on is
				// still being worked out
				bool const certain = not ci.not_copyable_reason.empty( ) or not copyable_assumed or
				                     ( copyable_depth == 0 and member_states[&ci] == CheckState::Done );
				if( copyable_depth == 0 ) {
					copyable_assumed = false;
				}
				if( ci.copy_constructor ) {
					fail_if( certain and ci.not_copyable_reason.empty( ),
					         std::format( "CLASS {}: only a class that cannot otherwise be copied, as it "
					                      "holds a Handle, has a copy constructor.  Copying copies each "
					                      "member variable",
					                      ci.decl->name ) );
					fail_if( not ci.copy_constructor->is_unsafe,
					         std::format( "CLASS {}: its copy constructor must be UNSAFE, as it copies "
					                      "what a Handle refers to",
					                      ci.decl->name ) );
				}
				ci.copyable = ci.not_copyable_reason.empty( ) or ci.copy_constructor;
				state = certain ? CheckState::Done : CheckState::NotStarted;
				return ci.copyable;
			}

			[[nodiscard]] bool compute_needs_destroy( class_info &ci ) {
				if( ci.is_lambda ) {
					// Its copies own copies of the variables
					ci.needs_destroy = not ci.captures.empty( );
					return ci.needs_destroy;
				}
				if( ci.destructor or ci.is_boxed ) {
					ci.needs_destroy = true;
					return true;
				}
				if( member_states[&ci] == CheckState::NotStarted ) {
					ensure_members( ci );
				}
				for( auto const *m : ci.members ) {
					if( not m->checked_type ) {
						// Still being checked
						continue;
					}
					if( is_array( m->checked_type ) ) {
						// An array frees its elements' storage
						ci.needs_destroy = true;
					} else if( auto *mc = class_of( m->checked_type );
					           mc and compute_needs_destroy( *mc ) ) {
						ci.needs_destroy = true;
					}
				}
				return ci.needs_destroy;
			}

			/// The variable an assignable expression refers to: a variable, a
			/// parameter, self, or a member of one of them.  Null otherwise
			[[nodiscard]] static ASTNode const *lvalue_root( ASTNodeExpression const &e ) {
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
					// A FOREACH element is an element of the group
					if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>(
					      id->declaration );
					    fe and fe->group_is_variable ) {
						return lvalue_root( *fe->group );
					}
					return id->declaration;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e );
				    m ) {
					return lvalue_root( *m->object );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
				    ix and not ix->created_element ) {
					return lvalue_root( *ix->target );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return lvalue_root( *b->expression );
				}
				return nullptr;
			}

			/// The CONST that an assignable expression is part of, through the
			/// elements of FOREACH loops over it, or null
			[[nodiscard]] static ASTNodeStatementConst const *constant_root( ASTNodeExpression const &e ) {
				auto const *root = lvalue_root( e );
				while( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( root ) ) {
					root = lvalue_root( *fe->group );
				}
				return dynamic_cast<ASTNodeStatementConst const *>( root );
			}

			/// Whether an assignable expression is an element of an array, or a
			/// member of one, whose storage moves when the array changes size
			[[nodiscard]] static bool through_index( ASTNodeExpression const &e ) {
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
					// The element of a class is a copy that is written back, so only
					// array elements refer into storage
					auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( id->declaration );
					return fe and not fe->getter;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e );
				    m ) {
					return through_index( *m->object );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return through_index( *b->expression );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e ); ix ) {
					return not ix->created_element and not ix->getter and not ix->assigned;
				}
				return false;
			}

			TypePtr check_construct( ASTNodeExpressionFunctionCall &call, class_info &ci ) {
				call.constructs = true;
				take_type_args( call.params, call.type_args );
				auto args = std::vector<ASTNodeExpression *>( );
				for( auto &p : call.params ) {
					args.push_back( p.get( ) );
				}
				(void)resolve_constructor( ci, args, call.target, call.type_args );
				return ci.type;
			}

			/// The constructor that makes a ci from args, in target.  Returns
			/// whether it is the implicit copy, for which target is null.  target is
			/// also null for the implicit constructor of a class that declares none
			bool resolve_constructor( class_info &ci,
			                          std::vector<ASTNodeExpression *> const &args,
			                          ASTNodeStatementFunctionUser const *&target,
			                          daw::vector<ast::TypeArgument> const &type_args = daw::vector<ast::TypeArgument>( ) ) {
				ensure_members_for_construction( ci );
				target = nullptr;
				if( args.size( ) == 1 and type_args.empty( ) and not is_untyped_literal( *args[0] ) and
				    check_expr( *args[0], nullptr ) == ci.type ) {
					// The implicit copy
					return true;
				}
				if( ci.constructors.empty( ) ) {
					fail_if( not args.empty( ) or not type_args.empty( ),
					         std::format( "CLASS {} declares no constructors, so it is made with "
					                      "no arguments",
					                      ci.decl->name ) );
					return false;
				}
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				auto not_deduced = std::string( );
				for( auto *f : ci.constructors ) {
					if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
						candidates.push_back( c );
					}
				}
				auto const count = args.size( ) + type_args.size( );
				if( candidates.empty( ) ) {
					explain_type_arguments( ci.decl->name, ci.constructors, count, type_args );
					fail_if( not not_deduced.empty( ), not_deduced );
				}
				fail_if( candidates.empty( ),
				         std::format( "CLASS {} has no constructor taking {} argument{}",
				                      ci.decl->name, count, count == 1 ? "" : "s" ) );
				auto *constructor = resolve_among( ci.decl->name, "constructor", candidates, args, nullptr );
				check_access( constructor->access, ci,
				              std::format( "This constructor of {}", ci.decl->name ) );
				target = specialize( *constructor, args );
				return false;
			}

			/// A call of a member function, on an object or on self
			[[nodiscard]] ASTNodeStatementFunctionUser *
			resolve_method( class_info &ci, std::string const &name,
			                std::vector<ASTNodeExpression *> const &args,
			                daw::vector<ast::TypeArgument> const &type_args = daw::vector<ast::TypeArgument>( ) ) {
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				auto named = std::vector<ASTNodeStatementFunctionUser *>( );
				auto not_deduced = std::string( );
				for( auto *f : ci.methods ) {
					if( f->name != name ) {
						continue;
					}
					named.push_back( f );
					if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
						candidates.push_back( c );
					}
				}
				auto const count = args.size( ) + type_args.size( );
				fail_if( find_member( ci, name ) != nullptr,
				         std::format( "{} is a member variable of CLASS {}, not a function", name,
				                      ci.decl->name ) );
				if( candidates.empty( ) ) {
					explain_type_arguments( ci.decl->name + "." + name, named, count, type_args );
					fail_if( not not_deduced.empty( ), not_deduced );
				}
				fail_if( candidates.empty( ),
				         std::format( "There is no FUNCTION {}.{} taking {} argument{}",
				                      ci.decl->name, name, count, count == 1 ? "" : "s" ) );
				auto *target = resolve_among( ci.decl->name + "." + name, "FUNCTION",
				                              candidates, args, nullptr );
				check_access( target->access, ci,
				              std::format( "FUNCTION {}.{}", ci.decl->name, name ) );
				return specialize( *target, args );
			}

			// ************************************************************
			// Names and types
			// ************************************************************
			void declare( std::string const &name, ASTNode const *decl ) {
				// _ ignores a value: it declares nothing, so there can be several
				if( name == "_" ) {
					return;
				}
				auto &s = ctx ? ctx->scopes.back( ) : globals;
				fail_if( s.find_name( name ) != nullptr,
				         std::format( "{} is already declared in this scope", name ) );
				s.names.emplace_back( name, decl );
			}

			/// A variable or parameter of the current function
			[[nodiscard]] ASTNode const *find_local( std::string_view name ) const {
				if( ctx ) {
					for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( );
					     ++it ) {
						if( auto const *d = it->find_name( name ); d ) {
							return d;
						}
					}
				}
				return nullptr;
			}

			/// Whether the prelude's code is being checked.  It does not see the
			/// functions and CONSTs of the program, whose names can be the same as
			/// those the prelude uses.  It does see its operators, such as the < of
			/// what is sorted
			[[nodiscard]] static bool in_prelude( ) {
				return impl::error_location.in_prelude( );
			}

			[[nodiscard]] static bool in_prelude_file( ASTNode const &n ) {
				return ast::is_system( n.file );
			}

			/// A line, with its file's name when that is not the program's first
			[[nodiscard]] std::string line_name( std::uint32_t line, ast::SourceFile file ) const {
				if( file == ast::SourceFile::Program ) {
					return std::format( "line {}", line );
				}
				auto const &path = options->files->file( file ).path;
				return std::format( "line {} of {}", line, path.substr( path.find_last_of( '/' ) + 1U ) );
			}

			/// Whether a function or CONST cannot be used by what is being checked.
			/// The prelude's code sees only the prelude's, and a library's not the
			/// program's, whose names are not in the library's namespace.  Libraries
			/// can only name each other's when they import them, as the parser checks
			[[nodiscard]] bool is_hidden( ASTNode const &decl ) const {
				if( in_prelude( ) ) {
					return not ast::is_system( decl.file );
				}
				return options->files->is_library( impl::error_location.file ) and options->files->is_program( decl.file );
			}

			/// The top level CONSTs, in the order they are written
			std::vector<ASTNodeStatementConst *> top_constants{ };
			std::unordered_set<ASTNodeStatementConst const *> constants_checked_early{ };
			/// How many of top_constants can be asked for by name.  A CONST cannot
			/// use one written after it
			std::size_t early_limit = 0;
			/// The CONST being checked early.  Its value cannot call anything, as
			/// there are no signatures to call yet
			ASTNodeStatementConst const *early_constant = nullptr;

			/// Signatures and ALIASes can use CONSTs, so one that they ask for is
			/// checked and declared then, before the others
			void declare_early( std::string_view name ) {
				if( signatures_ready or globals.find_name( name ) ) {
					return;
				}
				for( std::size_t n = 0; n < early_limit; ++n ) {
					auto *c = top_constants[n];
					if( c->name != name or constants_checked_early.contains( c ) ) {
						continue;
					}
					constants_checked_early.insert( c );
					auto const here = impl::location_scope( c->line, c->file );
					auto *saved_ctx = std::exchange( ctx, nullptr );
					auto saved_owner = std::exchange( const_owner, std::string( ) );
					auto const *saved_bindings = std::exchange( outer_bindings, nullptr );
					auto const *saved_class = std::exchange( outer_class, nullptr );
					auto const saved_limit = std::exchange( early_limit, n );
					auto const saved_defer = std::exchange( defer_evaluation, true );
					auto const *saved_constant = std::exchange( early_constant, c );
					check_stmt( *c );
					early_constant = saved_constant;
					defer_evaluation = saved_defer;
					early_limit = saved_limit;
					outer_class = saved_class;
					outer_bindings = saved_bindings;
					const_owner = std::move( saved_owner );
					ctx = saved_ctx;
					return;
				}
			}

			/// A top level CONST
			[[nodiscard]] ASTNode const *find_global( std::string_view name ) {
				declare_early( name );
				auto const *result = globals.find_name( name );
				if( result and is_hidden( *result ) ) {
					return nullptr;
				}
				if( result ) {
					looked_up.insert( result );
				}
				return result;
			}
			/// One of a class that T stands for.  A library that was given the class
			/// can use it, though it cannot see the program's names
			[[nodiscard]] ASTNode const *find_const_of( std::string const &owner, std::string const &name ) {
				declare_early( owner + "." + name );
				auto const *result = globals.find_name( owner + "." + name );
				if( result ) {
					looked_up.insert( result );
				}
				return result;
			}
			/// The top level CONSTs something asked for by name
			mutable std::unordered_set<ASTNode const *> looked_up{ };

			/// What a name in ( of ... ) of the class or function being checked stands
			/// for, or null
			[[nodiscard]] TypePtr bound_type( std::string_view name ) const {
				if( auto const *bindings = ctx ? &ctx->function->type_bindings : outer_bindings; bindings ) {
					for( auto const &[n, t] : *bindings ) {
						if( n == name ) {
							return t;
						}
					}
				}
				return nullptr;
			}

			/// The names of the ALIASes that classes have
			std::unordered_set<std::string> class_alias_names{ };
			std::map<std::pair<ASTNodeStatementClass const *, ASTNodeStatementAlias const *>, TypePtr> class_aliases{ };
			std::set<std::pair<ASTNodeStatementClass const *, ASTNodeStatementAlias const *>> aliases_in_progress{ };
			/// The copies of what they stand for that were checked, kept so that
			/// nothing refers to freed memory
			std::vector<ast::ASTNodeExpressionTypeIdPtr> alias_nodes{ };

			/// The class whose code or members are being checked, which for a lambda
			/// is the class it is in, or null
			[[nodiscard]] ASTNodeStatementClass const *class_around( ) const {
				auto const *result = ctx ? ctx->function->owner : outer_class;
				while( result and result->enclosing ) {
					result = result->enclosing;
				}
				return result;
			}

			/// What an ALIAS in a class stands for, or null when it has none called
			/// name.  It is worked out when it is first used, as it can use names that
			/// are declared after it
			[[nodiscard]] TypePtr class_alias( ASTNodeStatementClass const &c, std::string_view name ) {
				if( not class_alias_names.contains( std::string( name ) ) ) {
					return nullptr;
				}
				auto const &aliases = c.generic ? c.generic->aliases : c.aliases;
				auto const found = std::find_if( aliases.begin( ), aliases.end( ),
				                                 [&]( auto const &a ) { return a->identifier->identifier == name; } );
				if( found == aliases.end( ) ) {
					return nullptr;
				}
				auto const &alias = **found;
				if( alias.access == Access::Private ) {
					auto const *user = class_around( );
					auto const &from = user ? constants_of( *user ) : const_owner;
					fail_if( from != constants_of( c ), std::format( "ALIAS {} is PRIVATE to CLASS {}", name, constants_of( c ) ) );
				}
				auto const key = std::pair( &c, &alias );
				if( auto const it = class_aliases.find( key ); it != class_aliases.end( ) ) {
					return it->second;
				}
				auto const here = impl::location_scope( alias.line, alias.file );
				struct state_scope {
					checker &self;
					decltype( key ) const &which;
					function_context *context;
					std::vector<std::pair<std::string, TypePtr>> const *bindings;
					ASTNodeStatementClass const *in_class;
					std::string owner;
					bool any;

					~state_scope( ) {
						self.aliases_in_progress.erase( which );
						self.ctx = context;
						self.outer_bindings = bindings;
						self.outer_class = in_class;
						self.const_owner = std::move( owner );
						self.allow_any = any;
					}
				};
				fail_if( not aliases_in_progress.insert( key ).second,
				         std::format( "ALIAS {} of CLASS {} stands for itself", name, constants_of( c ) ) );
				auto const saved = state_scope{ *this, key, ctx, outer_bindings, outer_class, const_owner, allow_any };
				ctx = nullptr;
				outer_bindings = &c.type_bindings;
				outer_class = &c;
				const_owner = constants_of( c );
				allow_any = false;
				alias_nodes.push_back( clone_node( alias.aliased_to ) );
				auto const result = resolve_type( *alias_nodes.back( ) );
				if( attempts == 0 ) {
					// What std.refl.valid asks about can be forgotten, with what it uses
					class_aliases.emplace( key, result );
				}
				return result;
			}

			/// t.name, what the class that t is was given for its name in ( of ... ),
			/// or an ALIAS it has, or null
			[[nodiscard]] TypePtr type_member( TypePtr t, std::string_view name ) {
				auto const *ci = t and not is_array( t ) and not is_fixed_array( t ) ? class_of( t ) : nullptr;
				if( not ci ) {
					return nullptr;
				}
				for( auto const &[n, bound] : ci->decl->type_bindings ) {
					if( n == name ) {
						return bound;
					}
				}
				return class_alias( *ci->decl, name );
			}

			/// An ALIAS that the class being checked has
			[[nodiscard]] TypePtr own_class_alias( std::string_view name ) {
				if( not class_alias_names.contains( std::string( name ) ) ) {
					return nullptr;
				}
				if( auto const *c = class_around( ); c ) {
					return class_alias( *c, name );
				}
				if( const_owner.empty( ) ) {
					return nullptr;
				}
				// In a CONST of a class
				if( auto const it = generic_classes.find( const_owner ); it != generic_classes.end( ) ) {
					auto const &aliases = it->second->aliases;
					fail_if( std::any_of( aliases.begin( ), aliases.end( ),
					                      [&]( auto const &a ) { return a->identifier->identifier == name; } ),
					         std::format( "A CONST of the generic CLASS {} is the same for all of its types, so it "
					                      "cannot use {}",
					                      const_owner, name ) );
					return nullptr;
				}
				for( auto const &[t, ci] : prog.classes ) {
					if( t->identifier == const_owner ) {
						return class_alias( *ci.decl, name );
					}
				}
				return nullptr;
			}

			/// Class.Name or Class.Name.Other, for ALIASes in classes, or null
			[[nodiscard]] TypePtr dotted_class_alias( std::string_view name ) {
				auto const dot = name.rfind( '.' );
				if( dot == std::string_view::npos or not class_alias_names.contains( std::string( name.substr( dot + 1 ) ) ) ) {
					return nullptr;
				}
				auto const owner = name.substr( 0, dot );
				if( auto const it = generic_classes.find( std::string( owner ) ); it != generic_classes.end( ) ) {
					auto const &aliases = it->second->aliases;
					if( std::none_of( aliases.begin( ), aliases.end( ),
					                  [&]( auto const &a ) { return a->identifier->identifier == name.substr( dot + 1 ); } ) ) {
						return nullptr;
					}
				}
				return type_member( find_type( owner, 0 ), name.substr( dot + 1 ) );
			}

			/// T.U, what the class that T is was given for its U, or an ALIAS it has,
			/// or null
			[[nodiscard]] TypePtr bound_argument( std::string_view name ) {
				auto dot = name.find( '.' );
				auto t = dot == std::string_view::npos ? nullptr : bound_type( name.substr( 0, dot ) );
				while( t and dot != std::string_view::npos ) {
					name.remove_prefix( dot + 1 );
					dot = name.find( '.' );
					t = type_member( t, name.substr( 0, dot ) );
				}
				return t;
			}

			[[nodiscard]] TypePtr find_alias( std::string_view name ) {
				if( ctx ) {
					for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( );
					     ++it ) {
						if( auto t = it->find_alias( name ); t ) {
							return t;
						}
					}
				}
				if( auto const t = bound_argument( name ); t ) {
					return t;
				}
				// The types a copy of a function was made for
				if( auto const *bindings = ctx ? &ctx->function->type_bindings : outer_bindings; bindings ) {
					for( auto const &[n, t] : *bindings ) {
						if( n == name ) {
							return t;
						}
					}
				}
				if( auto const t = own_class_alias( name ); t ) {
					return t;
				}
				return globals.find_alias( name );
			}

			/// The CONSTs that Int32.Min, Int32.Max and so on are
			std::map<std::pair<TypePtr, bool>, ASTNodeStatementConst const *> integer_limits{ };

			/// The highest, or lowest, value of an integer type
			[[nodiscard]] ASTNodeStatementConst const *integer_limit( TypePtr t, bool highest ) {
				auto &result = integer_limits[{ t, highest }];
				if( not result ) {
					auto const info = get_type_info( t );
					bool const is_signed = info.kind == TypeKind::SignedInteger;
					// 2^( bits - 1 ), which is the magnitude of the lowest signed value
					auto const top = daw::uint128_t{ 1 } << ( info.bits - 1U );
					auto const where = ASTNodeExpressionTypeName( t->identifier );
					auto literal = unsigned_literal( highest ? ( is_signed ? top - 1U : ( top - 1U ) + top )
					                                 : is_signed ? top
					                                             : daw::uint128_t{ 0 },
					                                 where );
					if( is_signed and not highest ) {
						literal = daw::make_unique<ASTNodeExpressionOperatorCall>( "-", 0U, std::move( literal ) );
					}
					(void)check_expr( *literal, t );
					auto c = daw::make_unique<ASTNodeStatementConst>( type_name( t ) + ( highest ? ".Max" : ".Min" ),
					                                                  std::move( literal ) );
					c->file = ast::SourceFile::Prelude;
					result = c.get( );
					prog.number_constants.push_back( std::move( c ) );
				}
				return result;
			}

			/// The CONST of a name in ( of ... ) that stands for a number, of T.N, or
			/// that T's class has, or null
			[[nodiscard]] ASTNodeStatementConst const *number_named( std::string const &name ) {
				if( auto const t = find_alias( name ); t ) {
					return t->number;
				}
				auto const dot = name.rfind( '.' );
				auto const owner_name = dot == std::string::npos ? std::string( ) : name.substr( 0, dot );
				auto t = owner_name.empty( ) ? nullptr : bound_type( owner_name );
				if( not t and not owner_name.empty( ) ) {
					t = bound_argument( owner_name );
				}
				if( not t and not owner_name.empty( ) ) {
					t = own_class_alias( owner_name );
				}
				if( not t and not owner_name.empty( ) ) {
					t = dotted_class_alias( owner_name );
				}
				auto const last = dot == std::string::npos ? std::string( ) : name.substr( dot + 1 );
				bool const is_limit = last == "Max" or last == "Min";
				if( not t and is_limit ) {
					// Int32.Max, or that of an ALIAS of it
					t = find_type( owner_name, 0 );
					if( t and is_enum( t ) and t->identifier == owner_name ) {
						return nullptr;
					}
					if( auto const *ci = t ? class_of( t ) : nullptr; ci and constants_of( *ci->decl ) == owner_name ) {
						return nullptr;
					}
				}
				if( not t ) {
					return nullptr;
				}
				if( is_limit and is_integer( t ) ) {
					return integer_limit( t, last == "Max" );
				}
				fail_if( is_enum( t ) and find_const_of( t->identifier, last ),
				         std::format( "{0} is another name for ENUM {1}, whose values are only named with its own: use "
				                      "{1}.{2}",
				                      owner_name, type_name( t ), last ) );
				if( auto *ci = class_of( t ); ci and not is_array( t ) ) {
					// T.name, a CONST of the class that T is
					auto const owner = constants_of( *ci->decl );
					if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>(
					      find_const_of( owner, name.substr( dot + 1 ) ) );
					    c ) {
						fail_if( c->access == Access::Private and
						           ( not current_class( ) or constants_of( *current_class( )->decl ) != owner ),
						         std::format( "CONST {} is PRIVATE to CLASS {}", c->name, c->owner ) );
						return c;
					}
				}
				fail( std::format( "{} has no number, CONST or ALIAS called {}", type_name( t ), name.substr( dot + 1 ) ) );
			}

			/// The type a name refers to, or null when it is not a type
			[[nodiscard]] TypePtr find_type( std::string_view name, unsigned rank ) {
				if( name.ends_with( ']' ) ) {
					// The identifier of an array of arrays, which was checked before
					return prog.types.get( name, rank );
				}
				if( auto aliased = find_alias( name ); aliased ) {
					if( aliased->number ) {
						return nullptr;
					}
					if( rank == 0 ) {
						return aliased;
					}
					return prog.types.get( aliased->display_name( ), rank );
				}
				auto info = type_info{ TypeKind::Boolean, 0 };
				if( builtin_type_info( name, info ) ) {
					return prog.types.get( name, rank );
				}
				for( auto const &[t, ci] : prog.classes ) {
					if( t->identifier == name ) {
						return rank == 0 ? t : prog.types.get( name, rank );
					}
				}
				for( auto const t : prog.enums ) {
					if( t->identifier == name ) {
						return rank == 0 ? t : prog.types.get( name, rank );
					}
				}
				if( auto const t = dotted_class_alias( name ); t ) {
					if( t->number ) {
						return nullptr;
					}
					return rank == 0 ? t : prog.types.get( t->display_name( ), rank );
				}
				if( auto it = ctx or outer_bindings ? generic_classes.end( ) : generic_classes.find( const_owner );
				    it != generic_classes.end( ) ) {
					auto const &params = it->second->type_params;
					fail_if( std::find( params.begin( ), params.end( ), name ) != params.end( ),
					         std::format( "A CONST of the generic CLASS {} is the same for all of its types, so it "
					                      "cannot use {}",
					                      const_owner, name ) );
				}
				if( auto it = generic_classes.find( name ); it != generic_classes.end( ) ) {
					auto params = std::string( );
					for( auto const &p : it->second->type_params ) {
						params += ( params.empty( ) ? "" : ", " ) + p;
					}
					fail( std::format( "{0} is a generic CLASS, so it needs its types: {0}( of {1} )", name, params ) );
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
				if( not name->extent_exprs.empty( ) or not name->extents.empty( ) ) {
					return resolve_fixed_type( *name );
				}
				if( name->element ) {
					return prog.types.array_of( resolve_type( *name->element ) );
				}
				if( name->outer ) {
					auto const member = outer_member( *name );
					return name->rank == 0 ? member : prog.types.get( member->display_name( ), name->rank );
				}
				if( not name->type_args.empty( ) ) {
					auto const made = generic_type( *name );
					return name->rank == 0 ? made : prog.types.get( made->identifier, name->rank );
				}
				if( auto *r = dynamic_cast<ASTNodeExpressionReflection *>( name->computed.get( ) ); r ) {
					return computed_type( *r, name->rank );
				}
				auto result = find_type( name->identifier, name->rank );
				if( auto const alias = result ? nullptr : find_alias( name->identifier ); alias and alias->number ) {
					fail( std::format( "{} is a number, not a type", name->identifier ) );
				}
				fail_if( not result, std::format( "Unknown type {}",
				                                  name->display_name( ) ) );
				fail_if( is_any( result ) and ( result->rank > 0 or not allow_any ),
				         "Any can only be the type of a CATCH variable: CATCH( e AS Any ), or "
				         "CATCH( e )" );
				return result;
			}

			/// Type.Name, without the array dimensions after it
			[[nodiscard]] TypePtr outer_member( ASTNodeExpressionTypeName &name ) {
				auto const t = resolve_type( *name.outer );
				auto const result = type_member( t, name.identifier );
				fail_if( not result, std::format( "{} has no ALIAS called {}", type_name( t ), name.identifier ) );
				fail_if( result->number, std::format( "{} is a number, not a type", name.display_name( ) ) );
				return result;
			}

			/// What an expression would be as a type, when it can be one: a name,
			/// or Type.Name, or null
			[[nodiscard]] ASTNodeExpressionTypeNamePtr written_type( ASTNodeExpression const &e ) {
				auto result = ASTNodeExpressionTypeNamePtr( );
				if( auto const *tn = dynamic_cast<ASTNodeExpressionTypeName const *>( &e ); tn ) {
					result = daw::make_unique<ASTNodeExpressionTypeName>( "" );
					result->element = ASTNodeExpressionTypeNamePtr( static_cast<ASTNodeExpressionTypeName *>( tn->clone( ).release( ) ) );
					if( tn->rank == 0 and tn->extent_exprs.empty( ) and tn->extents.empty( ) ) {
						result = std::move( result->element );
					} else {
						return nullptr;
					}
				} else if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
					if( is_me( id->identifier_name ) or names_a_value( id->identifier_name ) or
					    not find_type( id->identifier_name, 0 ) ) {
						return nullptr;
					}
					result = daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
				} else if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e ); m ) {
					if( not class_alias_names.contains( m->member ) ) {
						return nullptr;
					}
					auto outer = written_type( *m->object );
					if( not outer or not type_member( resolve_type( *outer ), m->member ) ) {
						return nullptr;
					}
					result = daw::make_unique<ASTNodeExpressionTypeName>( m->member );
					result->outer = std::move( outer );
				} else {
					return nullptr;
				}
				result->line = e.line;
				result->file = e.file;
				return result;
			}

			/// Name( of Type, ... ), without the array dimensions after it
			[[nodiscard]] TypePtr generic_type( ASTNodeExpressionTypeName &name ) {
				auto types = std::vector<TypePtr>( );
				auto const found = generic_classes.find( name.identifier );
				for( std::size_t n = 0; n < name.type_args.size( ); ++n ) {
					auto &a = *name.type_args[n];
					if( found != generic_classes.end( ) and n < found->second->type_params.size( ) and
					    is_number_param( found->second->number_params, found->second->type_params[n] ) ) {
						types.push_back(
						  number_argument( a, std::format( "{} of CLASS {}", found->second->type_params[n], name.identifier ) ) );
						continue;
					}
					fail_if( static_cast<bool>( a.value ),
					         found == generic_classes.end( )
					           ? std::format( "{} is not a generic CLASS, so it takes no ( of ... )", name.identifier )
					           : std::format( "CLASS {} takes a type there, not a number", name.identifier ) );
					types.push_back( resolve_type( a ) );
				}
				return instantiate_class( name.identifier, types );
			}

			/// The type a node in an expression names when it is not a value, such
			/// as the element type in Type[count], or null
			[[nodiscard]] TypePtr named_type( ASTNodeExpression &e ) {
				if( auto *tn = dynamic_cast<ASTNodeExpressionTypeName *>( &e ); tn ) {
					return resolve_type( *tn );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e ); m ) {
					auto const written = written_type( *m );
					return written ? resolve_type( *written ) : nullptr;
				}
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e );
				return id and not names_a_value( id->identifier_name ) ? find_type( id->identifier_name, 0 ) : nullptr;
			}

			/// Type[const 3, 4]: the element type, and each size, which has to be a
			/// positive constant the compiler can work out
			[[nodiscard]] TypePtr resolve_fixed_type( ASTNodeExpressionTypeName &name ) {
				auto element = TypePtr( );
				if( auto *r = dynamic_cast<ASTNodeExpressionReflection *>( name.computed.get( ) ); r ) {
					element = computed_type( *r, 0 );
				} else if( name.element ) {
					element = resolve_type( *name.element );
				} else if( name.outer ) {
					element = outer_member( name );
				} else if( not name.type_args.empty( ) ) {
					element = generic_type( name );
				} else {
					element = find_type( name.identifier, 0 );
					fail_if( not element, std::format( "Unknown type {}", name.identifier ) );
				}
				fail_if( is_fixed_array( element ),
				         std::format( "The elements of a fixed array cannot be fixed arrays, as {} is; use "
				                      "more sizes, e.g. Int32[const 3, 4]",
				                      type_name( element ) ) );
				fail_if( is_any( element ), "Any can only be the type of a CATCH variable" );
				auto extents = name.extents;
				if( extents.empty( ) ) {
					auto const int64 = prog.types.get( "Int64" );
					for( auto &e : name.extent_exprs ) {
						require_convertible( check_expr( *e, int64 ), int64, "The size of a fixed array" );
						auto const size = constant_extent( *e );
						fail_if( not size,
						         "The size of a fixed array must be a constant the compiler can work out: "
						         "an integer literal, a CONST, or +, -, *, / and % of them" );
						fail_if( *size < 1, std::format( "The size of a fixed array must be at least 1, not {}",
						                                 static_cast<long long>( *size ) ) );
						extents.push_back( static_cast<std::int64_t>( *size ) );
					}
				}
				auto total = __int128{ 1 };
				for( auto const e : extents ) {
					total *= e;
					fail_if( total > ( __int128{ 1 } << 40 ),
					         "A fixed array cannot have more than 2^40 elements" );
				}
				return prog.types.get_fixed( element->display_name( ), extents );
			}

			/// The value of a fixed array's size: an integer constant, or +, -, *, /
			/// and % of them
			[[nodiscard]] static std::optional<__int128> constant_extent( ASTNodeExpression const &e ) {
				auto const limit = __int128{ 1 } << 62;
				if( auto const c = constant_value( e ); c ) {
					if( auto const *v = std::get_if<__int128>( &*c ); v and *v > -limit and *v < limit ) {
						return *v;
					}
					return std::nullopt;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_extent( *b->expression );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration ); c ) {
						return constant_extent( value_of( c ) );
					}
					return std::nullopt;
				}
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    call and call->target and ast::is_system( call->target->file ) and call->params.size( ) == 2 and
				    is_one_of( call->target->name, { "std.math.gcd", "std.math.lcm", "__SecondParts" } ) ) {
					// These are known here, as the ratios of std.time need them a lot
					auto const a = constant_extent( *call->params[0] );
					auto const b = constant_extent( *call->params[1] );
					if( not a or not b or *a <= 0 or *b <= 0 ) {
						return std::nullopt;
					}
					auto const divisor = std::gcd( static_cast<std::int64_t>( *a ), static_cast<std::int64_t>( *b ) );
					if( call->target->name == "std.math.gcd" ) {
						return divisor;
					}
					if( call->target->name == "std.math.lcm" ) {
						auto const result = *a / divisor * *b;
						return result < limit ? std::optional( result ) : std::nullopt;
					}
					// The power of 10 that a / b is a whole number of parts of, up to
					// 10 ** 18, or 10 ** 6 when there is none
					auto result = __int128{ 1 };
					for( auto n = 0; n <= 18; ++n ) {
						if( result % ( *b / divisor ) == 0 ) {
							return result;
						}
						result *= 10;
					}
					return 1'000'000;
				}
				if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e ); mc and mc->object_call ) {
					return constant_extent( *mc->object_call );
				}
				auto const calculate = [&]( std::string_view name, ASTNodeExpression const &left,
				                            ASTNodeExpression const &right ) -> std::optional<__int128> {
					auto const l = constant_extent( left );
					auto const r = constant_extent( right );
					if( not l or not r ) {
						return std::nullopt;
					}
					auto result = __int128{ 0 };
					if( name == "+" ) {
						result = *l + *r;
					} else if( name == "-" ) {
						result = *l - *r;
					} else if( name == "*" ) {
						result = *l * *r;
					} else if( ( name == "/" or name == "%" ) and *r != 0 ) {
						result = name == "/" ? *l / *r : *l % *r;
					} else {
						return std::nullopt;
					}
					if( result <= -limit or result >= limit ) {
						return std::nullopt;
					}
					return result;
				};
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    call and call->target and ast::is_system( call->target->file ) and call->params.size( ) == 2 and
				    call->checked_type and is_integer( call->checked_type ) ) {
					// n.add_wrapped( m ) and so on are like the operators when the result
					// fits.  Others have to run
					constexpr std::pair<std::string_view, std::string_view> members[] = { { "__integer_add_", "+" },
					                                                                      { "__integer_sub_", "-" },
					                                                                      { "__integer_mul_", "*" },
					                                                                      { "__integer_div_", "/" },
					                                                                      { "__integer_rem_", "%" } };
					for( auto const &[prefix, name] : members ) {
						auto const &called = call->target->name;
						if( called.starts_with( prefix ) and
						    is_one_of( std::string_view( called ).substr( prefix.size( ) ), { "checked", "wrapped", "saturated" } ) ) {
							auto const result = calculate( name, *call->params[0], *call->params[1] );
							return result and integer_fits( *result, call->checked_type ) ? result : std::nullopt;
						}
					}
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( not op or not op->left or not op->right ) {
					return std::nullopt;
				}
				return calculate( op->identifier, *op->left, *op->right );
			}

			/// std.refl.typeof( x ) and std.refl.elementtype( T ), with rank array
			/// dimensions after them
			[[nodiscard]] TypePtr computed_type( ASTNodeExpressionReflection &r, unsigned rank ) {
				auto result = TypePtr( );
				if( r.query == "typeof" ) {
					auto const asked = unevaluated_scope( *this );
					result = check_expr( *r.params[0], nullptr );
					fail_if( not result, "std.refl.typeof needs an expression with a value" );
				} else {
					auto const t = resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
					fail_if( not is_array( t ) and not is_fixed_array( t ),
					         std::format( "std.refl.elementtype needs an array type, not {}", type_name( t ) ) );
					result = prog.types.element_of( t );
				}
				fail_if( is_any( result ), "Any can only be the type of a CATCH variable" );
				if( rank > 0 ) {
					result = prog.types.get( result->display_name( ), rank );
				}
				return result;
			}

			/// The type a reflection query is about: its argument's type, or the
			/// argument when it names a type
			[[nodiscard]] TypePtr reflected_type( ASTNodeExpression &arg, std::string_view query ) {
				if( auto const named = type_argument( arg ); named ) {
					return named;
				}
				auto const asked = unevaluated_scope( *this );
				auto t = check_expr( arg, nullptr );
				fail_if( not t, std::format( "std.refl.{} needs a value or a type", query ) );
				return t;
			}

			[[nodiscard]] std::uint64_t type_alignment( TypePtr t ) {
				if( auto *ci = class_of( prog.types.in_place( t ) ) ) {
					ensure_members( *ci );
				}
				fail_if( not options->abi_alignment, "The target's ABI alignment is unavailable" );
				return options->abi_alignment( prog, t );
			}

			/// Whether a type has a member variable or member function, or an
			/// array a method, of that name that can be used here
			[[nodiscard]] bool has_reflected_member( TypePtr t, std::string_view name ) {
				if( is_array( t ) and is_prelude_array_method( name ) ) {
					return t->rank == 1 or name == "contains";
				}
				if( is_array( t ) ) {
					return std::any_of( std::begin( array_methods ), std::end( array_methods ), [&]( auto const &m ) {
						return m.name == name and ( t->rank == 1 or not one_dimensional( m.method ) );
					} );
				}
				if( has_integer_method( t, name ) ) {
					return true;
				}
				auto *ci = class_of( t );
				if( not ci ) {
					return false;
				}
				bool const inside = ctx and ctx->function->owner == ci->decl;
				for( auto const *m : ci->members ) {
					if( m->identifier->identifier_name == name ) {
						return inside or m->access != Access::Private;
					}
				}
				for( auto const *f : ci->methods ) {
					if( f->name == name and ( inside or f->access != Access::Private ) ) {
						return true;
					}
				}
				return false;
			}

			/// While it lives, the expressions checked in this function are only
			/// asked about, never evaluated
			struct unevaluated_scope {
				checker &self;
				bool saved;
				function_context const *saved_in;

				explicit unevaluated_scope( checker &c )
				  : self( c )
				  , saved( std::exchange( c.is_unevaluated, true ) )
				  , saved_in( std::exchange( c.unevaluated_in, c.ctx ) ) {}
				unevaluated_scope( unevaluated_scope const & ) = delete;
				unevaluated_scope &operator=( unevaluated_scope const & ) = delete;
				~unevaluated_scope( ) {
					self.is_unevaluated = saved;
					self.unevaluated_in = saved_in;
				}
			};

			/// Whether an expression checks, for std.refl.valid: whether checking
			/// it, and the typed copies of generic functions it needs, finds no
			/// error.  After an error, what checking it changed is undone: copies
			/// that did not finish are put aside, and the states of the functions
			/// and classes it was in are restored
			[[nodiscard]] bool checks( ASTNodeExpression &e ) {
				auto const asked = unevaluated_scope( *this );
				return attempt( [&] { (void)check_expr( e, nullptr ); } );
			}

			/// Runs check, and gives whether it found no error, undoing what it
			/// changed when it did
			template<typename Check>
			[[nodiscard]] bool attempt( Check check ) {
				struct counted {
					unsigned &count;
					explicit counted( unsigned &c )
					  : count( c ) {
						++count;
					}
					counted( counted const & ) = delete;
					counted &operator=( counted const & ) = delete;
					~counted( ) {
						--count;
					}
				} const counting( attempts );
				auto const *const saved_bindings = outer_bindings;
				auto const *const saved_class = outer_class;
				auto const saved_signature_states = signature_states;
				auto const saved_checking_members = checking_members;
				auto const saved_functions = pending_functions;
				auto const saved_asked = asked_instances.size( );
				auto const saved_states = states;
				auto const saved_member_states = member_states;
				auto const saved_copyable_states = copyable_states;
				auto const saved_copyable_depth = copyable_depth;
				auto const saved_copyable_assumed = copyable_assumed;
				auto const saved_instances = prog.instances.size( );
				auto const saved_warnings = prog.warnings.size( );
				auto *const saved_ctx = ctx;
				auto const saved_scopes = ctx ? ctx->scopes.size( ) : 0U;
				auto const saved_catches = ctx ? ctx->catches.size( ) : 0U;
				auto const saved_allow_any = allow_any;
				auto const *const saved_any_allowed = any_allowed;
				auto const saved_owner = const_owner;
				auto *const saved_expansion = ast::current_expansion;
				auto const saved_pending = pending_constants.size( );
				try {
					check( );
					// The CONSTs of what was checked are part of whether it is valid
					auto made = std::vector<pending_constant>( pending_constants.begin( ) +
					                                             static_cast<std::ptrdiff_t>( saved_pending ),
					                                           pending_constants.end( ) );
					pending_constants.resize( saved_pending );
					evaluate_pending( made );
					if( attempts == 1 ) {
						for( auto const n : std::exchange( asked_instances, { } ) ) {
							class_instances[n].used = true;
						}
					}
					return true;
				} catch( impl::compile_error const &error ) {
					if( constraint_cycle ) {
						throw;
					}
					invalid_because = error.message;
				}
				pending_constants.resize( std::min( pending_constants.size( ), saved_pending ) );
				// What was checked during the attempt may refer to what it set aside
				checked_expressions.clear( );
				ctx = saved_ctx;
				outer_bindings = saved_bindings;
				outer_class = saved_class;
				asked_instances.resize( std::min( asked_instances.size( ), saved_asked ) );
				checking_members = saved_checking_members;
				pending_functions = saved_functions;
				if( ctx ) {
					ctx->scopes.resize( saved_scopes );
					ctx->catches.resize( saved_catches );
				}
				allow_any = saved_allow_any;
				any_allowed = saved_any_allowed;
				const_owner = saved_owner;
				ast::current_expansion = saved_expansion;
				prog.warnings.resize( saved_warnings );
				// What was being checked when the error came is checked again when
				// needed, and then reports it
				auto restore = []( auto &now, auto const &before ) {
					for( auto it = now.begin( ); it != now.end( ); ) {
						if( it->second == CheckState::Done ) {
							++it;
						} else if( auto b = before.find( it->first ); b != before.end( ) ) {
							it->second = b->second;
							++it;
						} else {
							it = now.erase( it );
						}
					}
				};
				auto unfinished = std::set<ASTNodeStatementFunctionUser const *>( );
				for( std::size_t n = saved_instances; n < prog.instances.size( ); ++n ) {
					auto const *f = prog.instances[n].get( );
					if( auto it = states.find( f ); it == states.end( ) or it->second != CheckState::Done ) {
						unfinished.insert( f );
					}
				}
				restore( states, saved_states );
				restore( member_states, saved_member_states );
				restore( copyable_states, saved_copyable_states );
				copyable_depth = saved_copyable_depth;
				copyable_assumed = saved_copyable_assumed;
				restore( signature_states, saved_signature_states );
				for( auto const *f : unfinished ) {
					states.erase( f );
				}
				auto drop_cached = [&]( auto &cache ) {
					for( auto it = cache.begin( ); it != cache.end( ); ) {
						it = unfinished.contains( it->second ) ? cache.erase( it ) : std::next( it );
					}
				};
				drop_cached( instance_cache );
				drop_cached( expansions );
				drop_cached( specializations );
				drop_cached( bound_types );
				std::erase_if( callables, [&]( callable const &c ) { return unfinished.contains( c.function ); } );
				auto kept = daw::vector<ast::ASTNodeStatementFunctionUserPtr>( );
				for( std::size_t n = saved_instances; n < prog.instances.size( ); ++n ) {
					if( unfinished.contains( prog.instances[n].get( ) ) ) {
						discarded.push_back( std::move( prog.instances[n] ) );
					} else {
						kept.push_back( std::move( prog.instances[n] ) );
					}
				}
				prog.instances.resize( saved_instances );
				for( auto &f : kept ) {
					prog.instances.push_back( std::move( f ) );
				}
				return false;
			}

			/// A reflection query that gives a value: its answer is a literal,
			/// which is checked and generated in its place
			[[nodiscard]] TypePtr check_reflection( ASTNodeExpressionReflection &r ) {
				auto const &q = r.query;
				if( q == "value" ) {
					fail_if( not is_unevaluated or unevaluated_in != ctx,
					         "std.refl.value stands for a value of a type without making one, so it can only "
					         "be used in what std.refl.valid or std.refl.typeof asks about" );
					return resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
				}
				if( q == "typeof" or q == "elementtype" ) {
					fail( std::format( "std.refl.{} gives a type, so it is used where a type is written, "
					                   "e.g. var x as std.refl.typeof( y )",
					                   q ) );
				}
				if( q == "members" or q == "member_functions" ) {
					fail( std::format( "std.refl.{0} can only be what a FOREACH loops over: foreach m in "
					                   "std.refl.{0}( T )",
					                   q ) );
				}
				if( q == "member" ) {
					fail( "std.refl.member( value, m ) needs m to be the variable of a FOREACH over "
					      "std.refl.members" );
				}
				if( q == "evaluate" ) {
					// The value, worked out now
					auto const t = check_expr( *r.params[0], nullptr );
					fail_if( not t, "std.refl.evaluate needs an expression with a value" );
					if( plain_constant( *r.params[0] ) or ( t == prog.string_type and constant_text( *r.params[0] ) ) ) {
						r.value = clone_node( r.params[0] );
					} else {
						r.value = std::move( *evaluate_value( *r.params[0], t, "std.refl.evaluate's expression", false ) );
					}
					r.value->line = r.line;
					r.value->file = r.file;
					return check_expr( *r.value, t );
				}
				if( q == "can_evaluate" ) {
					// Whether the value can be worked out now: it uses no variables, and
					// does nothing that cannot be done while compiling
					auto const t = check_expr( *r.params[0], nullptr );
					fail_if( not t, "std.refl.can_evaluate needs an expression with a value" );
					bool const can = plain_constant( *r.params[0] ) or
					                 ( t == prog.string_type and constant_text( *r.params[0] ) ) or
					                 evaluate_value( *r.params[0], t, "std.refl.can_evaluate's expression", true );
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( can );
				} else if( q == "valid" ) {
					bool const ok = checks( *r.params[0] );
					r.why = ok ? std::string( ) : invalid_because;
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( ok );
				} else if( q == "copyable" ) {
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
					  type_copyable( resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) ) ) );
				} else if( q == "sendable" ) {
					auto seen = std::set<TypePtr>( );
					r.why = not_sendable( resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) ), seen );
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( r.why.empty( ) );
				} else if( q == "name" ) {
					// m.name in a FOREACH over std.refl.members
					r.value = daw::make_unique<ASTNodeExpressionValueString>(
					  dynamic_cast<ASTNodeExpressionValueString const &>( *r.params[0] ).value );
				} else if( q == "typename" ) {
					r.value = daw::make_unique<ASTNodeExpressionValueString>(
					  type_name( reflected_type( *r.params[0], q ) ) );
				} else if( q == "hasmember" ) {
					auto const t = reflected_type( *r.params[0], q );
					auto const *name = dynamic_cast<ASTNodeExpressionValueString const *>( r.params[1].get( ) );
					fail_if( not name, "std.refl.hasmember needs the member's name as text, e.g. "
					                   "std.refl.hasmember( x, \"Length\" )" );
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
					  has_reflected_member( t, name->value ) );
				} else if( q == "isclass" ) {
					auto const t = resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
					r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( class_of( t ) != nullptr and
					                                                           not is_array( t ) );
				} else if( q == "alignof" ) {
					auto &arg = *r.params[0];
					auto const named = type_argument( arg );
					auto const t = named ? named : reflected_type( arg, q );
					if( not named and is_array( t ) ) {
						auto call = daw::make_unique<ASTNodeExpressionFunctionCall>( "std.refl.__buffer_alignment" );
						call->add_param( clone_node( r.params[0] ) );
						r.value = std::move( call );
					} else {
						auto alignment = type_alignment( is_array( t ) ? prog.types.element_of( t ) : t );
						if( not named ) {
							if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( strip_brackets( &arg ) ); id ) {
								if( auto const *var = dynamic_cast<ASTNodeStatementVar const *>( id->declaration ); var ) {
									alignment = std::max( alignment, var->requested_alignment );
								}
							}
						}
						r.value = daw::make_unique<ASTNodeExpressionValueInt64>( static_cast<std::int64_t>( alignment ) );
					}
				} else if( q == "bits" ) {
					auto const t = resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
					auto const bits = is_vector( t ) ? 0U : get_type_info( t ).bits;
					fail_if( bits == 0,
					         std::format( "std.refl.bits needs a number, Byte, Char8 or CodePoint type, not {}",
					                      type_name( t ) ) );
					r.value = daw::make_unique<ASTNodeExpressionValueInt64>( static_cast<std::int64_t>( bits ) );
				} else {
					// rank
					auto const t = resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
					fail_if( not is_array( t ) and not is_fixed_array( t ),
					         std::format( "std.refl.rank needs an array type, not {}", type_name( t ) ) );
					auto const rank = is_fixed_array( t ) ? t->extents.size( ) : t->rank;
					r.value = daw::make_unique<ASTNodeExpressionValueInt64>( static_cast<std::int64_t>( rank ) );
				}
				r.value->line = r.line;
				r.value->file = r.file;
				return check_expr( *r.value, nullptr );
			}

			/// A FOREACH over std.refl.members( T ) or std.refl.member_functions( T ),
			/// as a copy of its body for each member that can be used here
			[[nodiscard]] ASTNodePtr unroll_reflection( ASTNodeStatementLoopForEach const &fe,
			                                            ASTNodeExpressionReflection &r ) {
				auto const t = resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
				auto *ci = class_of( t );
				fail_if( not ci or is_array( t ),
				         std::format( "std.refl.{} needs a CLASS, not {}", r.query, type_name( t ) ) );
				bool const inside = ctx and ctx->function->owner == ci->decl;
				auto list = std::vector<ast::reflected_member>( );
				bool const functions = r.query == "member_functions";
				if( not functions ) {
					ensure_members( *ci );
					for( auto const *m : ci->members ) {
						if( inside or m->access != Access::Private ) {
							list.push_back( { m->identifier->identifier_name, m->checked_type->identifier,
							                  m->checked_type->rank, m->checked_type->extents } );
						}
					}
				} else {
					for( auto const *f : ci->methods ) {
						bool const named = not f->name.empty( ) and
						                   ( std::isalpha( static_cast<unsigned char>( f->name[0] ) ) or
						                     f->name[0] == '_' ) and
						                   not f->name.starts_with( "__" );
						bool const listed = std::any_of( list.begin( ), list.end( ),
						                                 [&]( auto const &m ) { return m.name == f->name; } );
						if( named and not listed and ( inside or f->access != Access::Private ) ) {
							list.push_back( { f->name } );
						}
					}
				}
				try {
					return ast::unroll_members( fe, list, functions );
				} catch( impl::compile_error const &e ) {
					// Copying the body found the mistake; say which function it is in
					fail( e.message );
				}
			}

			[[nodiscard]] static bool is_any( TypePtr t ) {
				return t and get_type_info( t ).kind == TypeKind::Any;
			}

			/// The CATCH an Any expression names
			[[nodiscard]] static ASTNode const *any_variable( ASTNodeExpression const &e ) {
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e );
				return id ? id->declaration : nullptr;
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
					if( c->value->checked_type and is_array( c->value->checked_type ) ) {
						// Worked out now, as its type is a fixed array of its size
						(void)value_of( c );
					}
					return c->value->checked_type;
				}
				if( auto const *c = dynamic_cast<ASTNodeCatch const *>( decl ); c ) {
					return c->variable_type;
				}
				if( auto const *c = dynamic_cast<ASTNodeSwitchCase const *>( decl ); c ) {
					return c->narrowed;
				}
				if( auto const *c = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( decl ); c ) {
					return c->narrowed;
				}
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( decl );
				    fe ) {
					return fe->element_type;
				}
				return nullptr;
			}

			/// Whether a read-only parameter of type to can be given a from: a
			/// fixed array is seen as an array of its elements
			[[nodiscard]] bool views_as( TypePtr from, TypePtr to ) {
				return from and to and is_fixed_array( from ) and is_array( to ) and prog.types.dynamic_of( from ) == to;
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
			/// The names given to types in a declaration
			void check_type_names( std::string const &what, std::vector<std::string> const &names ) const {
				for( std::size_t n = 0; n < names.size( ); ++n ) {
					auto info = type_info{ TypeKind::Boolean, 0 };
					fail_if( names[n] == "Type" or builtin_type_info( names[n], info ),
					         std::format( "{}: {} is a type, so it cannot be the name of a type parameter", what, names[n] ) );
					auto const before = names.begin( ) + static_cast<std::ptrdiff_t>( n );
					fail_if( std::find( names.begin( ), before, names[n] ) != before,
					         std::format( "{} has two types called {}", what, names[n] ) );
				}
			}

			/// Whether a type, as written, uses a name that can be worked out from
			/// a type that matches it
			[[nodiscard]] static bool mentions( ASTNodeExpressionTypeName const &type, std::string const &name ) {
				if( type.computed or type.outer ) {
					return false;
				}
				if( type.element ) {
					return mentions( *type.element, name );
				}
				if( type.type_args.empty( ) ) {
					return type.identifier == name;
				}
				return std::any_of( type.type_args.begin( ), type.type_args.end( ),
				                    [&]( auto const &a ) { return mentions( *a, name ); } );
			}

			/// Why a function made for types cannot be called: its signature uses a
			/// T.Name that the class T is does not have
			std::unordered_map<ASTNodeStatementFunctionUser const *, std::string> missing_names{ };

			/// The part of T.Name or T.U.Name that the type before it does not have,
			/// as a reason, or empty
			[[nodiscard]] std::string missing_name( std::string_view name ) {
				auto dot = name.find( '.' );
				auto t = dot == std::string_view::npos ? nullptr : bound_type( name.substr( 0, dot ) );
				while( t and dot != std::string_view::npos ) {
					auto const next = name.find( '.', dot + 1 );
					auto const part = name.substr( dot + 1, next == std::string_view::npos ? next : next - dot - 1 );
					auto const member = type_member( t, part );
					if( not member ) {
						auto const *ci = is_array( t ) or is_fixed_array( t ) ? nullptr : class_of( t );
						if( ci and find_const_of( constants_of( *ci->decl ), std::string( part ) ) ) {
							return { };
						}
						return std::format( "needs {}, which {} does not have", name.substr( 0, next ), type_name( t ) );
					}
					t = member;
					dot = next;
				}
				return { };
			}

			/// The same, for a type or an expression in a signature
			[[nodiscard]] std::string missing_name( ASTNodeExpression const *e ) {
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
				if( auto const *t = dynamic_cast<ASTNodeExpressionTypeName const *>( e ); t ) {
					look( t->computed.get( ) );
					look( t->element.get( ) );
					look( t->outer.get( ) );
					look( t->value.get( ) );
					look_all( t->type_args );
					look_all( t->extent_exprs );
					if( why.empty( ) and not t->computed and not t->element and not t->outer ) {
						why = missing_name( std::string_view( t->identifier ) );
					}
				} else if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( e ); i ) {
					why = missing_name( std::string_view( i->identifier_name ) );
				} else if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ); b ) {
					look( b->expression.get( ) );
				} else if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( e ); op ) {
					look( op->left.get( ) );
					look( op->right.get( ) );
				} else if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( e ); r ) {
					// std.refl.valid( ... ) asks whether there is one
					if( r->query != "valid" ) {
						look_all( r->params );
					}
				} else if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( e ); c ) {
					look( c->constructed.get( ) );
					look_all( c->params );
					if( why.empty( ) and not c->constructed ) {
						why = missing_name( std::string_view( c->identifier ) );
					}
				} else if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( e ); m ) {
					look( m->object.get( ) );
					look_all( m->params );
				} else if( auto const *a = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); a ) {
					look( a->object.get( ) );
				} else if( auto const *v = dynamic_cast<ASTNodeExpressionConvert const *>( e ); v ) {
					look( v->expression.get( ) );
					look( v->type.get( ) );
				} else if( auto const *x = dynamic_cast<ASTNodeExpressionIndex const *>( e ); x ) {
					look( x->target.get( ) );
					look_all( x->indices );
				} else if( auto const *k = dynamic_cast<ASTNodeExpressionCall const *>( e ); k ) {
					look( k->callee.get( ) );
					look_all( k->params );
				}
				return why;
			}

			/// Finds what the signature of a function made for types is missing.  The
			/// types are those of outer_bindings.  Returns whether it can be called
			[[nodiscard]] bool has_signature_names( ASTNodeStatementFunctionUser const &f ) {
				bool const looked_up_by_type = f.owner and is_one_of( f.name, { "[]", "[]=", "AS" } );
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
			[[nodiscard]] bool misses_name( ASTNodeStatementFunctionUser const &f, std::string &why ) const {
				auto const it = missing_names.find( &f );
				if( it == missing_names.end( ) ) {
					return false;
				}
				if( why.empty( ) ) {
					bool const constructor = f.owner and f.name == f.owner->name;
					bool const is_symbol = f.name[0] != '_' and not std::isalpha( static_cast<unsigned char>( f.name[0] ) );
					why = std::format( "{} {} {}", constructor ? "The constructor" : is_symbol ? "OPERATOR" : "FUNCTION",
					                   constructor ? "of " + f.name : f.name, it->second );
				}
				return true;
			}

			/// Resolves a non-generic function's parameter types and declared
			/// result type
			void prepare_signature( ASTNodeStatementFunctionUser &f ) {
				auto const here = impl::location_scope( f.line, f.file );
				fail_if( f.where and f.is_destructor, "A destructor cannot have a WHERE" );
				if( f.takes_types( ) ) {
					// Its other types can depend on them, so only its copies made for
					// types have a signature
					auto names = f.type_params;
					bool const index_op = f.owner and is_one_of( f.name, { "[]", "[]=", "AS" } );
					fail_if( index_op and not names.empty( ),
					         std::format( "OPERATOR {} cannot have types of its own, ( of {} )", f.name, names.empty( ) ? "" : names[0] ) );
					for( auto const &p : f.params ) {
						if( p->is_type ) {
							fail_if( index_op or ( not f.owner and is_operator( f ) ),
							         std::format( "OPERATOR {} cannot have a Type parameter", f.name ) );
							names.push_back( p->name );
						}
					}
					check_type_names( std::format( "FUNCTION {}", f.name ), names );
					for( auto const &n : names ) {
						for( auto const &[name, t] : f.type_bindings ) {
							fail_if( n == name, std::format( "{} is already the name of one of the CLASS's types", name ) );
						}
					}
					fail_if( f.is_destructor, "A destructor has no types of its own" );
					for( auto const &n : f.type_params ) {
						fail_if( not std::any_of( f.params.begin( ), f.params.end( ),
						                          [&]( auto const &p ) { return p->type and mentions( *p->type, n ); } ),
						         std::format( "The type {0} of FUNCTION {1} cannot be worked out from a call's arguments, as "
						                      "no parameter's type uses it.  To give it in the call, make it a parameter: {0} as "
						                      "Type const",
						                      n, f.name ) );
					}
					fail_if( not f.foreign_name.empty( ),
					         std::format( "DECLARE FUNCTION {} cannot have a Type parameter", f.name ) );
					return;
				}
				// The result's type can need what a WHERE asks for, as Sorted( of T )
				// can, so it is not worked out for a function that is not called
				bool const has_result = f.result_type and not f.is_generic( );
				bool const wait = has_result and f.where and not f.type_bindings.empty( );
				auto *saved = std::exchange( ctx, nullptr );
				auto const *saved_bindings = std::exchange( outer_bindings, &f.type_bindings );
				auto const *saved_class = std::exchange( outer_class, f.owner );
				// A method's signature can use the class's CONSTs by name
				auto saved_owner = std::exchange( const_owner, f.owner ? constants_of( *f.owner ) : const_owner );
				bool const callable = has_signature_names( f );
				for( auto &param : f.params ) {
					if( not param->type or not callable ) {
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
				if( callable and has_result and ( not wait or unmet_where( f, { } ).empty( ) ) ) {
					f.checked_result_type = resolve_type( *f.result_type );
				}
				const_owner = std::move( saved_owner );
				outer_bindings = saved_bindings;
				outer_class = saved_class;
				ctx = saved;
			}

			void ensure_checked( ASTNodeStatementFunctionUser &f ) {
				switch( states[&f] ) {
				case CheckState::Done:
					return;
				case CheckState::InProgress:
					// One that never returns a value has no result
					fail_if( not f.result_type and not f.checked_result_type and leaves( f.body.get( ), true, true ),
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

			/// The math and vector intrinsics.  Their parameters are generic, so each
			/// instance is checked for the types it was called with, and the result
			/// is worked out from them.  Returns false for any other intrinsic
			[[nodiscard]] bool check_vector_intrinsic( ASTNodeStatementFunctionUser &f,
			                                           std::string const &describe ) {
				auto const &name = f.intrinsic;
				auto type_of = [&]( std::size_t n ) {
					return n < f.params.size( ) ? f.params[n]->checked_type : nullptr;
				};
				auto count = [&]( std::size_t n, std::string_view what ) {
					fail_if( f.params.size( ) != n, std::format( "{} takes {}", describe, what ) );
				};
				auto numbers = [&]( TypePtr t ) {
					return t and ( is_numeric( t ) or ( is_vector( t ) and not is_mask( t ) ) );
				};
				auto floats = [&]( TypePtr t ) {
					return numbers( t ) and lane_is_float( t );
				};
				auto give = [&]( TypePtr t ) {
					f.checked_result_type = t;
					return true;
				};
				auto const shown = [&]( std::size_t n ) { return type_name( type_of( n ) ); };
				if( name == "lanes" ) {
					count( 1, "a vector" );
					fail_if( not is_vector( type_of( 0 ) ),
					         std::format( "Lanes needs a vector, not a {}", shown( 0 ) ) );
					return give( prog.types.get( "Int64" ) );
				}
				if( is_one_of( name, { "reduce_add", "reduce_mul", "reduce_min", "reduce_max" } ) ) {
					count( 1, "a vector" );
					fail_if( not is_vector( type_of( 0 ) ) or is_mask( type_of( 0 ) ),
					         std::format( "{} needs a vector of numbers, not a {}", f.name, shown( 0 ) ) );
					return give( lane_type( type_of( 0 ) ) );
				}
				if( name == "min" or name == "max" ) {
					count( 2, "two values" );
					fail_if( not numbers( type_of( 0 ) ) or type_of( 0 ) != type_of( 1 ),
					         std::format( "{} needs two numbers or two vectors of the same type, not {} "
					                      "and {}.  Use AS to give them one type",
					                      f.name, shown( 0 ), shown( 1 ) ) );
					return give( type_of( 0 ) );
				}
				if( name.ends_with( "_checked" ) or name.ends_with( "_wrapped" ) or name.ends_with( "_saturated" ) ) {
					if( is_one_of( name.substr( 0, 4 ), { "add_", "sub_", "mul_", "div_", "rem_" } ) ) {
						count( 2, "two values" );
						fail_if( not numbers( type_of( 0 ) ) or not lane_is_integer( type_of( 0 ) ) or
						           type_of( 0 ) != type_of( 1 ),
						         std::format( "{} needs two integers or two vectors of them of the same type, not {} and {}",
						                      f.name, shown( 0 ), shown( 1 ) ) );
						return give( type_of( 0 ) );
					}
				}
				if( is_one_of( name, { "count_ones", "count_leading_zeros", "count_trailing_zeros", "reverse_bits", "swap_bytes",
				                       "as_unsigned", "as_signed" } ) ) {
					count( 1, "an integer" );
					auto const t = type_of( 0 );
					fail_if( not numbers( t ) or not lane_is_integer( t ),
					         std::format( "{} needs an integer or a vector of them, not a {}", f.name, shown( 0 ) ) );
					if( name.starts_with( "count_" ) ) {
						return give( is_vector( t ) ? t : prog.types.get( "Int64" ) );
					}
					if( name.starts_with( "as_" ) ) {
						auto const lane = std::format( "{}Int{}", name == "as_unsigned" ? "U" : "", get_type_info( lane_type( t ) ).bits );
						return give( is_vector( t )
						               ? find_type( std::format( "std.simd.{}x{}", lane, get_type_info( t ).lanes ), 0 )
						               : prog.types.get( lane ) );
					}
					return give( t );
				}
				if( is_one_of( name, { "rotate_left", "rotate_right", "shl_wrapped", "shr_wrapped" } ) ) {
					count( 2, "an integer and an Int64" );
					auto const t = type_of( 0 );
					fail_if( not numbers( t ) or not lane_is_integer( t ) or
					           not( type_of( 1 ) == prog.types.get( "Int64" ) or ( is_vector( t ) and type_of( 1 ) == t ) ),
					         std::format( "{} needs an integer or a vector of them, and an Int64 or a vector of the same type, "
					                      "not {} and {}",
					                      f.name, shown( 0 ), shown( 1 ) ) );
					return give( type_of( 0 ) );
				}
				if( name == "keep_bits" ) {
					count( 2, "an integer and a MUTABLE one" );
					auto const whole = [&]( TypePtr t ) { return numbers( t ) and lane_is_integer( t ); };
					fail_if( not whole( type_of( 0 ) ) or not whole( type_of( 1 ) ) or not f.params[1]->is_mutable or
					           lanes_of( type_of( 0 ) ) != lanes_of( type_of( 1 ) ),
					         std::format( "{} needs an integer and a MUTABLE one, not {} and {}", f.name, shown( 0 ), shown( 1 ) ) );
					return give( nullptr );
				}
				if( name == "abs" ) {
					count( 1, "a value" );
					fail_if( not numbers( type_of( 0 ) ) or lane_kind( type_of( 0 ) ) == TypeKind::UnsignedInteger,
					         std::format( "{} needs a signed integer or floating point number, or a vector "
					                      "of them, not a {}",
					                      f.name, shown( 0 ) ) );
					return give( type_of( 0 ) );
				}
				if( name == "reciprocal_sqrt_estimate" ) {
					count( 1, "a value" );
					fail_if( not floats( type_of( 0 ) ) or lane_type( type_of( 0 ) ) != prog.types.get( "Float32" ),
					         std::format( "{} needs a Float32 or a vector of them, not a {}", f.name, shown( 0 ) ) );
					return give( type_of( 0 ) );
				}
				if( is_one_of( name, { "sqrt", "floor", "ceil", "round" } ) ) {
					count( 1, "a value" );
					fail_if( not floats( type_of( 0 ) ),
					         std::format( "{} needs a floating point number or a vector of them, not a {}",
					                      f.name, shown( 0 ) ) );
					return give( type_of( 0 ) );
				}
				if( name.starts_with( "algebraic_" ) ) {
					count( 2, "two values" );
					fail_if( not floats( type_of( 0 ) ) or type_of( 1 ) != type_of( 0 ),
					         std::format( "{} needs two floating point numbers or vectors of the same type, not {} and {}",
					                      f.name, shown( 0 ), shown( 1 ) ) );
					return give( type_of( 0 ) );
				}
				if( name == "multiply_add" ) {
					count( 3, "three values" );
					fail_if( not floats( type_of( 0 ) ) or type_of( 1 ) != type_of( 0 ) or
					           type_of( 2 ) != type_of( 0 ),
					         std::format( "{} needs three floating point numbers or vectors of the same "
					                      "type, not {}, {} and {}",
					                      f.name, shown( 0 ), shown( 1 ), shown( 2 ) ) );
					return give( type_of( 0 ) );
				}
				if( name == "select" ) {
					count( 3, "a mask and two values" );
					auto const choice = type_of( 0 );
					auto const value = type_of( 1 );
					bool const lanes_match =
					  is_mask( choice ) and value and is_vector( value ) and
					  get_type_info( value ).lanes == get_type_info( choice ).lanes;
					bool const single = choice == prog.types.get( "Boolean" ) and value and not is_vector( value );
					fail_if( not( lanes_match or single ) or type_of( 2 ) != value,
					         std::format( "{} needs a mask and two vectors of the same type with as many "
					                      "lanes, or a Boolean and two values of the same type, not {}, {} "
					                      "and {}",
					                      f.name, shown( 0 ), shown( 1 ), shown( 2 ) ) );
					fail_if( is_object( value ), std::format( "{} chooses between numbers and vectors, not "
					                                          "{} values",
					                                          f.name, shown( 1 ) ) );
					return give( value );
				}
				if( is_one_of( name, { "any", "all", "bits" } ) ) {
					count( 1, "a mask" );
					fail_if( not is_mask( type_of( 0 ) ),
					         std::format( "{} needs a mask, such as the result of comparing vectors, not a {}",
					                      f.name, shown( 0 ) ) );
					return give( prog.types.get( name == "bits" ? "UInt64" : "Boolean" ) );
				}
				if( name == "store" ) {
					count( 3, "a vector, an array and an index" );
					auto const value = type_of( 0 );
					auto const into = type_of( 1 );
					fail_if( not value or not is_vector( value ) or is_mask( value ) or not into or
					           not holds_lanes( into ) or
					           prog.types.element_of( into ) != lane_type( value ) or
					           not f.params[1]->is_mutable,
					         std::format( "{} needs a vector of numbers and a MUTABLE array of its lanes' "
					                      "type, not a {} and a {}",
					                      f.name, shown( 0 ), shown( 1 ) ) );
					fail_if( type_of( 2 ) != prog.types.get( "Int64" ),
					         std::format( "The index of {} needs an Int64, not a {}", f.name, shown( 2 ) ) );
					return give( nullptr );
				}
				return false;
			}

			/// The intrinsics the compiler provides, and their signatures
			void check_intrinsic( ASTNodeStatementFunctionUser &f ) {
				auto const &name = f.intrinsic;
				auto const describe = std::format( "INTRINSIC \"{}\" of {}", name, f.name );
				if( name == "trap_index" or name == "trap_start" ) {
					auto const int64 = prog.types.get( "Int64" );
					fail_if( f.params.size( ) != 2 or f.params[0]->checked_type != int64 or f.params[1]->checked_type != int64 or
					           f.params[0]->is_mutable or f.params[1]->is_mutable or f.checked_result_type,
					         describe + " takes two Int64s and has no result" );
					return;
				}
				if( name == "trap" ) {
					bool const has_message = f.params.size( ) == 1 and f.params[0]->checked_type == prog.string_type and
					                         not f.params[0]->is_mutable;
					fail_if( not( f.params.empty( ) or has_message ) or f.checked_result_type,
					         describe + " takes nothing or a message, a String, and has no result" );
					return;
				}
				if( name == "copy_from_handle" ) {
					fail_if( f.params.size( ) != 3 or not is_handle( f.params[0]->checked_type ) or
					           f.params[1]->checked_type != prog.types.get( "Int64" ) or
					           not f.params[2]->is_mutable or not is_array( f.params[2]->checked_type ) or
					           not is_c_value( prog.types.element_of( f.params[2]->checked_type ) ) or
					           f.checked_result_type,
					         std::format( "{} takes a Handle, an Int64 and a MUTABLE array of numbers, "
					                      "Booleans, Char8s, Bytes, Handles or LAYOUT C classes, and has no "
					                      "result.  It was given a {}",
					                      describe, type_name( f.params[2]->checked_type ) ) );
					return;
				}
				if( name == "copy_to_handle" ) {
					auto const t = f.params.size( ) == 2 ? f.params[0]->checked_type : nullptr;
					fail_if( not t or not( is_array( t ) or is_fixed_array( t ) ) or
					           not is_c_value( prog.types.element_of( t ) ) or not is_handle( f.params[1]->checked_type ) or
					           f.checked_result_type,
					         std::format( "{} takes an array of numbers, Booleans, Char8s, Bytes, Handles or LAYOUT C "
					                      "classes and a Handle, and has no result.  It was given a {}",
					                      describe, type_name( t ) ) );
					return;
				}
				if( name == "bit_cast" or name == "read_as" or name == "write_as" ) {
					auto const need_plain = [&]( TypePtr t ) {
						fail_if( not t, describe + " needs a type" );
						auto const why = not_plain( t );
						fail_if( not why.empty( ), std::format( "{} needs types that are only their bits, not {}, as {}", f.name,
						                                        type_name( t ), why ) );
					};
					auto const is_bytes = [&]( std::size_t n ) {
						auto const t = n < f.params.size( ) ? f.params[n]->checked_type : nullptr;
						return t and is_array( t ) and t->rank == 1 and
						       get_type_info( prog.types.element_of( t ) ).kind == TypeKind::Byte;
					};
					auto const int64 = prog.types.get( "Int64" );
					bool const fits =
					  name == "bit_cast"  ? f.params.size( ) == 1 and f.checked_result_type
					  : name == "read_as" ? f.params.size( ) == 2 and is_bytes( 0 ) and f.params[1]->checked_type == int64 and
					                          f.checked_result_type
					                      : f.params.size( ) == 3 and is_bytes( 1 ) and f.params[1]->is_mutable and
					                          f.params[2]->checked_type == int64 and not f.checked_result_type;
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
					auto const t = f.params.size( ) == 2 ? f.params[1]->checked_type : nullptr;
					fail_if( not t or not is_c_value( t ) or not is_handle( f.params[0]->checked_type ) or
					           f.checked_result_type,
					         std::format( "{} takes a Handle, and a number, Boolean, Char8, Byte, Handle or LAYOUT C "
					                      "object, and has no result.  It was given a {}",
					                      describe, type_name( t ) ) );
					return;
				}
				if( name == "array_handle" ) {
					auto const t = f.params.size( ) == 1 ? f.params[0]->checked_type : nullptr;
					fail_if( not t or not( is_array( t ) or is_fixed_array( t ) ) or
					           not is_c_value( prog.types.element_of( t ) ) or not is_handle( f.checked_result_type ),
					         std::format( "{} takes an array of numbers, Booleans, Char8s, Bytes, Handles or LAYOUT C "
					                      "classes, and gives a Handle.  It was given a {}",
					                      describe, type_name( t ) ) );
					return;
				}
				if( name == "array_buffer_alignment" ) {
					fail_if( not ast::is_system( f.file ) or f.params.size( ) != 1 or
					           not is_array( f.params[0]->checked_type ) or
					           f.checked_result_type != prog.types.get( "Int64" ),
					         "Buffer alignment requires a dynamic array and is only supported by std.refl.alignof" );
					return;
				}
				if( name == "borrow_units" ) {
					fail_if( not ast::is_system( f.file ), describe + " is only for the prelude" );
					return;
				}
				if( name == "handle_offset" ) {
					fail_if( f.params.size( ) != 2 or not is_handle( f.params[0]->checked_type ) or
					           f.params[1]->checked_type != prog.types.get( "Int64" ) or
					           not is_handle( f.checked_result_type ),
					         describe + " takes a Handle and an Int64, and gives a Handle" );
					return;
				}
				if( name == "is_null" ) {
					fail_if( f.params.size( ) != 1 or not is_handle( f.params[0]->checked_type ) or
					           f.checked_result_type != prog.types.get( "Boolean" ),
					         describe + " takes a Handle and gives a Boolean" );
					return;
				}
				auto const int64 = prog.types.get( "Int64" );
				if( name == "syscall" ) {
					fail_if( f.params.size( ) != 7 or
					           not std::all_of( f.params.begin( ), f.params.end( ),
					                            [&]( auto const &p ) {
						                            return p->checked_type == int64 and not p->is_mutable;
					                            } ) or
					           f.checked_result_type != int64,
					         describe + " takes seven Int64s and gives an Int64" );
					return;
				}
				if( name == "will_write_promise" ) {
					fail_if( not ast::is_system( f.file ), describe + " is only for the prelude" );
					auto const t = f.params[0]->checked_type;
					auto const element = is_array( t ) ? prog.types.element_of( t ) : nullptr;
					fail_if( not element or t->rank != 1 or
					           not( is_numeric( element ) or is_boolean( element ) or
					                element == prog.types.get( "Byte" ) or element == prog.types.get( "Char8" ) ),
					         "std.optimization.will_write_promise needs a one-dimensional array of numbers, Booleans, Bytes or Char8s" );
					return;
				}
				if( name == "array_address" ) {
					fail_if( f.params.size( ) != 1 or not f.params[0]->is_mutable or
					           not is_array( f.params[0]->checked_type ) or
					           not is_c_value( prog.types.element_of( f.params[0]->checked_type ) ) or
					           f.checked_result_type != int64,
					         std::format( "{} takes a MUTABLE array of numbers, Booleans, Char8s, Bytes, "
					                      "Handles or LAYOUT C classes, and gives an Int64.  It was given "
					                      "a {}",
					                      describe, type_name( f.params[0]->checked_type ) ) );
					return;
				}
				if( name == "asm" ) {
					// An ASM statement's operands go in registers
					for( auto const &p : f.params ) {
						auto const t = p->checked_type;
						fail_if( not t or not is_c_value( t ) or class_of( t ) or is_array( t ) or
						           is_fixed_array( t ),
						         std::format( "An ASM operand is a number, Boolean, Char8, Byte or "
						                      "Handle, not a {}",
						                      type_name( t ) ) );
					}
					return;
				}
				if( name == "handle_address" ) {
					fail_if( f.params.size( ) != 1 or not is_handle( f.params[0]->checked_type ) or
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
					auto const *ci = f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->maybe or not f.params[0]->is_mutable or f.checked_result_type,
					         describe + " takes a MUTABLE __Maybe, and its result is the value" );
					f.checked_result_type = ci->maybe->checked_type;
					return;
				}
				if( name == "has_boxed" ) {
					auto const *ci = f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->is_boxed or
					           f.checked_result_type != prog.types.get( "Boolean" ),
					         describe + " takes a __Boxed, and gives a Boolean" );
					return;
				}
				if( name == "view_at" ) {
					auto const *ci = f.params.size( ) == 2 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->is_view or f.params[1]->checked_type != int64 or
					           f.checked_result_type,
					         describe + " takes a View and an Int64" );
					f.checked_result_type = ci->view_element_type;
					return;
				}
				if( name == "view_set" ) {
					auto const *ci = f.params.size( ) == 3 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->is_mutable_view or f.params[1]->checked_type != int64 or
					           f.params[2]->checked_type != ci->view_element_type or f.checked_result_type,
					         describe + " takes a MutableView, an Int64, and an element" );
					return;
				}
				if( name == "array_own_handle" ) {
					fail_if( not ast::is_system( f.file ), describe + " is only for standard libraries" );
					auto const t = f.params.size( ) == 1 ? f.params[0]->checked_type : nullptr;
					fail_if( not t or not is_array( t ) or not f.params[0]->is_mutable or
					           not is_handle( f.checked_result_type ),
					         describe + " takes a MUTABLE array and gives a Handle" );
					return;
				}
				if( name == "make_mutable_view" ) {
					fail_if( not ast::is_system( f.file ), describe + " is only for standard libraries" );
					auto const *vci = class_of( f.checked_result_type );
					fail_if( not vci or not vci->is_mutable_view or not vci->is_contiguous_view or
					           f.params.size( ) != 3 or not is_handle( f.params[0]->checked_type ) or
					           f.params[1]->checked_type != int64 or f.params[2]->checked_type != int64,
					         describe + " takes a Handle and two Int64s, and gives a contiguous MutableView" );
					return;
				}
				if( name == "view_advance" ) {
					auto const *ci = f.params.size( ) == 2 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->is_view or not f.params[0]->is_mutable or
					           f.params[1]->checked_type != int64 or f.checked_result_type,
					         describe + " takes a MUTABLE View and an Int64" );
					return;
				}
				if( name == "task_new" ) {
					auto const *ci = f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or not ci->maybe or not f.params[0]->is_mutable or
					           not is_handle( f.checked_result_type ),
					         describe + " takes a MUTABLE __Maybe that has a callable, and gives a Handle" );
					auto const *adapter = task_adapter( ci->maybe->checked_type );
					fail_if( not adapter->checked_result_type, describe + " needs a callable with a result" );
					f.params[0]->callback_adapter = adapter;
					return;
				}
				if( name == "task_take" ) {
					auto const *ci = f.params.size( ) == 1 ? class_of( f.params[0]->checked_type ) : nullptr;
					fail_if( not ci or ci->decl->type_bindings.size( ) != 1 or ci->members.size( ) != 1 or
					           not is_handle( ci->members[0]->checked_type ) or not f.params[0]->is_mutable or
					           f.checked_result_type,
					         describe + " takes a MUTABLE Task, and its result is the task's" );
					f.checked_result_type = ci->decl->type_bindings[0].second;
					return;
				}
				if( name == "swap" ) {
					fail_if( f.params.size( ) != 2 or not f.params[0]->is_mutable or
					           not f.params[1]->is_mutable or
					           f.params[0]->checked_type != f.params[1]->checked_type or
					           f.checked_result_type,
					         describe + " takes two MUTABLE values of the same type and has no result" );
					return;
				}
				if( name == "negate" ) {
					fail_if( f.params.size( ) != 1 or not f.params[0]->is_mutable or
					           not( is_integer( f.params[0]->checked_type ) or
					                is_float( f.params[0]->checked_type ) ) or
					           f.checked_result_type,
					         std::format( "{} takes one MUTABLE integer or float and has no result.  It "
					                      "was given a {}",
					                      describe, type_name( f.params[0]->checked_type ) ) );
					return;
				}
				if( is_one_of( name, { "add_overflows", "sub_overflows", "mul_overflows", "div_overflows" } ) ) {
					fail_if( f.params.size( ) != 2 or
					           f.params[0]->checked_type != f.params[1]->checked_type or
					           not is_integer( f.params[0]->checked_type ) or
					           f.checked_result_type != prog.types.get( "Boolean" ),
					         describe + " takes two integers of the same type and gives a "
					                    "Boolean" );
					return;
				}
				// The utf8proc functions and output, for the prelude
				auto const signature = [&]( std::vector<std::string_view> const &params,
				                            std::string_view result ) {
					auto matches = f.params.size( ) == params.size( );
					for( std::size_t n = 0; matches and n < params.size( ); ++n ) {
						auto const &p = *f.params[n];
						auto const mutable_param = params[n].ends_with( " MUTABLE" );
						auto type = params[n].substr( 0, params[n].find( ' ' ) );
						auto const rank = type.ends_with( "[]" ) ? 1U : 0U;
						type = type.substr( 0, type.size( ) - 2U * rank );
						matches = p.checked_type == prog.types.get( type, rank ) and
						          p.is_mutable == mutable_param;
					}
					auto const want = result.empty( ) ? nullptr
					                  : result.ends_with( "[]" )
					                    ? prog.types.get( result.substr( 0, result.size( ) - 2 ), 1 )
					                    : prog.types.get( result );
					auto text = std::string( "( " );
					for( std::size_t n = 0; n < params.size( ); ++n ) {
						text += ( n ? ", " : "" ) + std::string( params[n] );
					}
					text += " )";
					if( not result.empty( ) ) {
						text += " AS " + std::string( result );
					}
					fail_if( not matches or f.checked_result_type != want,
					         std::format( "{} has the signature {}", describe, text ) );
				};
				if( name == "utf8proc_iterate" ) {
					return signature( { "Char8[]", "Int64", "CodePoint MUTABLE" }, "Int64" );
				}
				if( name == "utf8proc_grapheme_break_stateful" ) {
					return signature( { "CodePoint", "CodePoint", "Int32 MUTABLE" }, "Boolean" );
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
					return signature( { "CodePoint", "Char8[] MUTABLE" }, "" );
				}
				if( name.starts_with( "llvm." ) ) {
					// LLVM checks the name and signature when it is called
					auto allowed = [&]( TypePtr t ) {
						return t and ( is_numeric( t ) or is_boolean( t ) or is_handle( t ) or is_vector( t ) );
					};
					for( auto const &param : f.params ) {
						fail_if( param->is_mutable or not allowed( param->checked_type ),
						         std::format( "{}: the parameter {} is a {}{}.  An LLVM intrinsic takes "
						                      "numbers, Booleans, vectors and Handles",
						                      describe, param->name, param->is_mutable ? "MUTABLE " : "",
						                      type_name( param->checked_type ) ) );
					}
					fail_if( f.checked_result_type and not allowed( f.checked_result_type ),
					         std::format( "{} gives a {}.  An LLVM intrinsic gives a number, a Boolean, a "
					                      "vector or a Handle",
					                      describe, type_name( f.checked_result_type ) ) );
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
				if( check_vector_intrinsic( f, describe ) ) {
					return;
				}
				fail( std::format( "Unknown {}", describe ) );
			}

			/// The types that are the same in C, and that any value C gives is valid
			/// for.  A CodePoint or an ENUM is not, as not every number is one
			[[nodiscard]] static bool is_foreign_value( TypePtr t ) {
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
			[[nodiscard]] bool is_c_value( TypePtr t ) {
				if( is_foreign_value( t ) ) {
					return true;
				}
				if( is_fixed_array( t ) ) {
					// A C array, such as the int v[4] of a struct
					return is_c_value( prog.types.element_of( t ) );
				}
				auto const *ci = class_of( t );
				return ci and ci->decl->layout != ClassLayout::Compiler;
			}

			/// The function a C function pointer for a CFUNCTION parameter points
			/// to: a C function that makes the callable, which holds nothing, and
			/// calls it
			[[nodiscard]] ASTNodeStatementFunctionUser *
			callback_adapter( ASTNodeStatementFunctionUser const &f, ASTNodeStatementFunctionParam const &p ) {
				auto const *signature = dynamic_cast<ASTNodeStatementFunctionUser const *>( p.callback.get( ) );
				fail_if( not signature, "Unexpected CFUNCTION" );
				auto const t = p.checked_type;
				auto const *ci = class_of( t );
				fail_if( not ci or not has_call_operator( *ci ),
				         std::format( "DECLARE FUNCTION {}: the CFUNCTION parameter {} needs a callable: a "
				                      "FUNCTION's name, a lambda, or an object of a CLASS with OPERATOR (), not "
				                      "a {}",
				                      f.name, p.name, type_name( t ) ) );
				auto const what = not ci->captures.empty( ) ? std::string( "captures variables" )
				                  : not ci->members.empty( ) ? std::string( "has member variables" )
				                  : ci->destructor           ? std::string( "has a destructor" )
				                                             : std::string( );
				fail_if( not what.empty( ),
				         std::format( "DECLARE FUNCTION {}: the {} given for {} {}, so it cannot be a C function "
				                      "pointer.  Only a callable that holds nothing can be, such as a lambda that "
				                      "captures nothing or a FUNCTION's name",
				                      f.name, type_name( t ), p.name, what ) );
				auto key = type_name( t ) + "(";
				auto separator = std::string_view( );
				for( auto const &sp : signature->params ) {
					fail_if( not sp->type or sp->is_mutable or sp->is_pack or sp->default_value,
					         std::format( "DECLARE FUNCTION {}: each parameter of the CFUNCTION {} needs a type, and "
					                      "cannot be MUTABLE, a pack or have a default value",
					                      f.name, p.name ) );
					auto const st = resolve_type( *sp->type );
					fail_if( not is_foreign_value( st ),
					         std::format( "DECLARE FUNCTION {}: C cannot pass a {} to the CFUNCTION {}; its "
					                      "parameters can be numbers, Boolean, Byte, Char8 and Handle",
					                      f.name, type_name( st ), p.name ) );
					key += std::string( separator ) + type_name( st );
					separator = ",";
				}
				key += ")";
				if( signature->result_type ) {
					auto const rt = resolve_type( *signature->result_type );
					fail_if( not is_foreign_value( rt ) and not is_enum( rt ),
					         std::format( "DECLARE FUNCTION {}: the CFUNCTION {} cannot give C a {}; it can give "
					                      "numbers, Boolean, Byte, Char8 and Handle",
					                      f.name, p.name, type_name( rt ) ) );
					key += " as " + type_name( rt );
				}
				if( auto it = callback_adapters.find( key ); it != callback_adapters.end( ) ) {
					return it->second;
				}
				// FUNCTION ( params ) {AS Type}
				//   VAR $callable AS T
				//   {RETURN} $callable( params )
				auto adapter = daw::make_unique<ASTNodeStatementFunctionUser>( "cfunction for " + type_name( t ) );
				auto const line = impl::error_location.line != 0 ? impl::error_location.line : f.line;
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
				  std::move( object_name ), daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, t->rank ) );
				locate( object );
				adapter->body->append( std::move( object ) );
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				for( auto const &sp : signature->params ) {
					auto arg = daw::make_unique<ASTNodeIdentifier>( sp->name );
					locate( arg );
					args.push_back( std::move( arg ) );
				}
				auto call = daw::make_unique<ASTNodeExpressionFunctionCall>( "$callable", std::move( args ) );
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
			[[nodiscard]] ASTNodeStatementFunctionUser *task_adapter( TypePtr t ) {
				if( auto it = task_adapters.find( t ); it != task_adapters.end( ) ) {
					return it->second;
				}
				auto adapter = daw::make_unique<ASTNodeStatementFunctionUser>( "task of " + type_name( t ) );
				auto locate = [&]( auto &node ) {
					node->line = impl::error_location.line;
					node->file = impl::error_location.file;
				};
				locate( adapter );
				auto param = daw::make_unique<ASTNodeStatementFunctionParam>( "$callable" );
				param->type = daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, t->rank );
				locate( param );
				adapter->params.push_back( std::move( param ) );
				auto call = daw::make_unique<ASTNodeExpressionFunctionCall>( "$callable",
				                                                             daw::vector<ASTNodeExpressionPtr>( ) );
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

			void check_foreign( ASTNodeStatementFunctionUser &f ) {
				for( auto const &p : f.params ) {
					if( p->callback ) {
						continue;
					}
					auto const t = p->checked_type;
					auto const element =
					  is_array( t ) or is_fixed_array( t ) ? prog.types.element_of( t ) : t;
					auto const *ci = class_of( element );
					auto const hint = t == prog.string_type ? std::string( ".  Use CString" )
					                  : ci                  ? std::format( ".  CLASS {} needs LAYOUT C to have "
					                                                       "the memory of a C struct",
					                                                       ci->decl->name )
					                  : is_enum( element )  ? std::string( ", which could give it a number that is "
					                                                       "not one of its values.  Use the integer "
					                                                       "type that holds it" )
					                                        : std::string( );
					// C only reads one that is not MUTABLE
					bool const read_enum = is_enum( element ) and not p->is_mutable;
					fail_if( not p->is_c_string and not is_c_value( element ) and not read_enum,
					         std::format( "DECLARE FUNCTION {}: the parameter {} is a {}, which cannot "
					                      "be passed to a LIB function{}",
					                      f.name, p->name, type_name( t ), hint ) );
					fail_if( p->by_value and not ci,
					         std::format( "DECLARE FUNCTION {}: BYVALUE applies to a LAYOUT C class, "
					                      "not the {} {}",
					                      f.name, type_name( t ), p->name ) );
					fail_if( p->by_value and has_float_union( t ),
					         std::format( "DECLARE FUNCTION {}: {} is a {}, and passing a LAYOUT UNION that has a "
					                      "Float by value is not supported yet",
					                      f.name, p->name, type_name( t ) ) );
				}
				auto const result = f.checked_result_type;
				for( auto const &p : f.params ) {
					if( p->callback ) {
						auto const where = foreign_call.contains( &f ) ? foreign_call.at( &f ) : impl::error_location;
						auto const here = impl::location_scope( where.line, where.file );
						p->callback_adapter = callback_adapter( f, *p );
					}
				}
				auto const *origin = foreign_origin.contains( &f ) ? foreign_origin.at( &f ) : &f;
				auto &extra = declared_extras.at( origin );
				auto const &length = extra.result_length;
				auto const &free_name = extra.free_function;
				auto find_param = [&]( std::string_view name ) -> ASTNodeStatementFunctionParam * {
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
					fail_if( not is_integer( t ),
					         std::format( "DECLARE FUNCTION {}: the LENGTH parameter {} must be an "
					                      "integer",
					                      f.name, hidden.name ) );
					auto const *of = find_param( hidden.of );
					fail_if( not of, std::format( "DECLARE FUNCTION {}: {} is the LENGTH of {}, which "
					                              "is itself a LENGTH",
					                              f.name, hidden.name, hidden.of ) );
					f.foreign_lengths.push_back( { hidden.position, of, t } );
				}
				for( auto const &[name, capacity_name] : extra.capacities ) {
					auto *p = find_param( name );
					auto const *capacity = find_param( capacity_name );
					fail_if( not capacity or not is_integer( capacity->checked_type ) or
					           capacity->is_mutable,
					         std::format( "DECLARE FUNCTION {}: CAPACITY {} must name a read-only "
					                      "integer parameter",
					                      f.name, capacity_name ) );
					p->capacity = capacity;
				}
				auto find_free = [&] {
					for( auto const &c : callables ) {
						if( c.name == free_name and not c.is_operator ) {
							f.foreign_free = c.function;
						}
					}
					auto const *freer = f.foreign_free;
					fail_if( not freer or freer->foreign_name.empty( ) or freer->params.size( ) != 1 or
					           not is_handle( freer->params[0]->checked_type ) or
					           freer->params[0]->is_mutable,
					         std::format( "DECLARE FUNCTION {}: FREE {} must name a LIB function that "
					                      "takes one Handle",
					                      f.name, free_name ) );
				};
				if( f.foreign_c_string_result ) {
					if( not free_name.empty( ) ) {
						find_free( );
					}
					return;
				}
				if( result and is_array( result ) ) {
					// C gives a pointer to the elements, which are copied into an array
					fail_if( result->rank > 1,
					         std::format( "DECLARE FUNCTION {}: a LIB function cannot give a {}, as C gives no "
					                      "size for each dimension",
					                      f.name, type_name( result ) ) );
					fail_if( not is_c_value( prog.types.element_of( result ) ),
					         std::format( "DECLARE FUNCTION {}: a LIB function cannot give a {}",
					                      f.name, type_name( result ) ) );
					for( auto const &p : f.params ) {
						if( p->name == length ) {
							f.foreign_result_length = p.get( );
						}
					}
					fail_if( not f.foreign_result_length or
					           not is_integer( f.foreign_result_length->checked_type ),
					         std::format( "DECLARE FUNCTION {}: LENGTH {} must name an integer "
					                      "parameter",
					                      f.name, length ) );
					if( not free_name.empty( ) ) {
						find_free( );
					}
					return;
				}
				// A LAYOUT C class is given by value, as a C struct.  C cannot give
				// an array
				fail_if( result and not is_enum( result ) and ( not is_c_value( result ) or is_fixed_array( result ) ),
				         std::format( "DECLARE FUNCTION {}: a LIB function cannot give a {}", f.name,
				                      type_name( result ) ) );
				fail_if( result and has_float_union( result ),
				         std::format( "DECLARE FUNCTION {}: it gives a {}, and a LAYOUT UNION that has a Float as "
				                      "a result is not supported yet",
				                      f.name, type_name( result ) ) );
			}

			// Collects parameter references from any contract expression and enforces
			// constructor-Pre self rules and direct no-mutation rules.
			void collect_contract_expr( std::vector<ASTNodeStatementFunctionParam const *> &parameters,
			                            ASTNodeExpression const &e,
			                            ASTNodeStatementFunctionUser const *scope_fn, bool allow_self,
			                            std::vector<ASTNodeExpressionFunctionCall const *> *old_exprs = nullptr,
			                            ASTNodeStatementFunctionParam const *result_param = nullptr,
			                            bool inside_old = false ) {
				if( dynamic_cast<ASTNodeExpressionValue const *>( &e ) or
				    dynamic_cast<ASTNodeExpressionValueEnum const *>( &e ) or
				    dynamic_cast<ASTNodeExpressionConstantObject const *>( &e ) ) {
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r ) {
					if( r->value ) {
						collect_contract_expr( parameters, *r->value, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ) ) {
					if( inside_old and result_param and id->declaration == result_param ) {
						fail( "old( ) cannot read Result" );
					}
					if( auto const *p = dynamic_cast<ASTNodeStatementFunctionParam const *>( id->declaration ) ) {
						if( not inside_old ) {
							parameters.push_back( p );
						}
						return;
					}
					if( id->declaration == scope_fn or prog.member_of.contains( id->declaration ) ) {
						fail_if( not allow_self,
						         inside_old ? "old( ) in a constructor's Post cannot read self or its members"
						                    : "A constructor's Pre cannot read self or its members" );
					}
					return;
				}
				if( dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( &e ) ) {
					fail( "Pre and Post cannot mutate variables or parameters" );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ) ) {
					collect_contract_expr( parameters, *b->expression, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					return;
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e ) ) {
					if( op->left ) {
						collect_contract_expr( parameters, *op->left, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					collect_contract_expr( parameters, *op->right, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionConvert const *>( &e ) ) {
					collect_contract_expr( parameters, *c->expression, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e ) ) {
					collect_contract_expr( parameters, *m->object, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e ) ) {
					if( m->object_call ) {
						collect_contract_expr( parameters, *m->object_call, scope_fn, allow_self, old_exprs,
						                       result_param, inside_old );
						return;
					}
					fail_if( m->array_method != ArrayMethod::None and changes_array( m->array_method ),
					         "Pre and Post cannot mutate variables or parameters" );
					collect_contract_expr( parameters, *m->object, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					for( auto const &arg : m->params ) {
						collect_contract_expr( parameters, *arg, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e ) ) {
					if( fc->is_contract_old ) {
						if( old_exprs ) {
							old_exprs->push_back( fc );
						}
						bool const old_allow_self = allow_self and not( scope_fn and scope_fn->is_constructor );
						collect_contract_expr( parameters, *fc->params[0], scope_fn, old_allow_self, nullptr,
						                       result_param, true );
						return;
					}
					if( fc->object_call ) {
						collect_contract_expr( parameters, *fc->object_call, scope_fn, allow_self, old_exprs,
						                       result_param, inside_old );
						return;
					}
					if( fc->target and fc->target->owner and not fc->constructs ) {
						fail_if( not allow_self,
						         inside_old ? "old( ) in a constructor's Post cannot read self or its members"
						                    : "A constructor's Pre cannot read self or its members" );
					}
					for( auto const &arg : fc->params ) {
						collect_contract_expr( parameters, *arg, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( &e ) ) {
					if( c->object_call ) {
						collect_contract_expr( parameters, *c->object_call, scope_fn, allow_self, old_exprs,
						                       result_param, inside_old );
						return;
					}
					collect_contract_expr( parameters, *c->callee, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					for( auto const &arg : c->params ) {
						collect_contract_expr( parameters, *arg, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *i = dynamic_cast<ASTNodeExpressionIndex const *>( &e ) ) {
					collect_contract_expr( parameters, *i->target, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					for( auto const &index : i->indices ) {
						collect_contract_expr( parameters, *index, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( &e ) ) {
					for( auto const &elem : a->elements ) {
						collect_contract_expr( parameters, *elem, scope_fn, allow_self, old_exprs, result_param,
						                       inside_old );
					}
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( &e ) ) {
					collect_contract_expr( parameters, *t->expression, scope_fn, allow_self, old_exprs, result_param,
					                       inside_old );
					return;
				}
				if( auto const *l = dynamic_cast<ASTNodeExpressionLambda const *>( &e ) ) {
					if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
						for( auto const &cap : lc->captures ) {
							if( cap.source ) {
								collect_contract_expr( parameters, *cap.source, scope_fn, allow_self, old_exprs,
								                       result_param, inside_old );
							}
						}
					}
					return;
				}
			}

			// Checks whether a function or member method is a read-only single-return
			// helper safe to inline-expand on both sides of a Pre/Post contract.
			[[nodiscard]] bool check_contract_getter(
			  ASTNodeStatementFunctionUser const &target, bool &uses_string_size,
			  std::vector<ASTNodeStatementFunctionUser const *> &visiting ) {
				if( target.is_unsafe or target.is_constructor or target.is_destructor or
				    lambda_class_of( target ) or not target.foreign_name.empty( ) or not target.intrinsic.empty( ) or
				    std::ranges::find( visiting, &target ) != visiting.end( ) ) {
					return false;
				}
				auto &method = const_cast<ASTNodeStatementFunctionUser &>( target );
				if( states[&method] == CheckState::NotStarted ) {
					check_function( method );
				}
				if( states[&method] != CheckState::Done or not method.contracts.empty( ) or
				    not method.checked_result_type or not method.body or method.body->body.size( ) != 1U ) {
					return false;
				}
				if( std::ranges::any_of( method.params, []( auto const &p ) { return p->is_mutable; } ) ) {
					return false;
				}
				auto const *ret = dynamic_cast<ASTNodeStatementReturn const *>( method.body->body[0].get( ) );
				if( not ret or not ret->expression or ret->gives_nothing ) {
					return false;
				}
				visiting.push_back( &method );
				bool inner_string_size = false;
				bool const ok = is_assumable_contract_expr( *ret->expression, inner_string_size, &method, visiting );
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
			[[nodiscard]] bool is_assumable_contract_expr(
			  ASTNodeExpression const &e, bool &uses_string_size,
			  ASTNodeStatementFunctionUser const *scope_fn,
			  std::vector<ASTNodeStatementFunctionUser const *> &visiting ) {
				if( dynamic_cast<ASTNodeExpressionValue const *>( &e ) or
				    dynamic_cast<ASTNodeExpressionValueEnum const *>( &e ) or
				    dynamic_cast<ASTNodeExpressionConstantObject const *>( &e ) ) {
					return true;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					return is_assumable_contract_expr( *r->value, uses_string_size, scope_fn, visiting );
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ) ) {
					return dynamic_cast<ASTNodeStatementFunctionParam const *>( id->declaration ) != nullptr or
					       dynamic_cast<ASTNodeStatementConst const *>( id->declaration ) != nullptr or
					       id->declaration == scope_fn or prog.member_of.contains( id->declaration );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e ); op and not op->target ) {
					if( op->left and
					    not is_assumable_contract_expr( *op->left, uses_string_size, scope_fn, visiting ) ) {
						return false;
					}
					return is_assumable_contract_expr( *op->right, uses_string_size, scope_fn, visiting );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ) ) {
					return is_assumable_contract_expr( *b->expression, uses_string_size, scope_fn, visiting );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionConvert const *>( &e );
				    c and not c->target and not c->constructor and not c->function and
				    is_numeric( c->checked_type ) and is_numeric( c->expression->checked_type ) ) {
					return is_assumable_contract_expr( *c->expression, uses_string_size, scope_fn, visiting );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e ) ) {
					return is_assumable_contract_expr( *m->object, uses_string_size, scope_fn, visiting );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e );
				    m and ( m->array_method == ArrayMethod::Size or
				            ( ( m->array_method == ArrayMethod::IsEmpty or m->array_method == ArrayMethod::Rank ) and
				              m->params.empty( ) ) ) ) {
					if( not is_assumable_contract_expr( *m->object, uses_string_size, scope_fn, visiting ) ) {
						return false;
					}
					for( auto const &arg : m->params ) {
						if( not is_assumable_contract_expr( *arg, uses_string_size, scope_fn, visiting ) ) {
							return false;
						}
					}
					return true;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e );
				    m and m->object->checked_type == prog.string_type and m->method == "size" and m->params.empty( ) ) {
					uses_string_size = true;
					return is_assumable_contract_expr( *m->object, uses_string_size, scope_fn, visiting );
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    fc and fc->target and fc->target->owner and fc->target->name == "size" and fc->params.empty( ) and
				    fc->target->owner == class_of( prog.string_type )->decl ) {
					uses_string_size = true;
					return true;
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    fc and fc->is_contract_old and fc->params.size( ) == 1U ) {
					if( is_object( fc->checked_type ) ) {
						return false;
					}
					bool old_string_size = false;
					bool const ok = is_assumable_contract_expr( *fc->params[0], old_string_size, scope_fn, visiting );
					return ok and not old_string_size;
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    fc and not fc->object_call and fc->target and fc->target->intrinsic == "has_boxed" and
				    fc->params.size( ) == 1U ) {
					return is_assumable_contract_expr( *fc->params[0], uses_string_size, scope_fn, visiting );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e );
				    m and not m->object_call and m->target and
				    check_contract_getter( *m->target, uses_string_size, visiting ) ) {
					if( not is_assumable_contract_expr( *m->object, uses_string_size, scope_fn, visiting ) ) {
						return false;
					}
					for( auto const &arg : m->params ) {
						if( not is_assumable_contract_expr( *arg, uses_string_size, scope_fn, visiting ) ) {
							return false;
						}
					}
					for( std::size_t n = m->params.size( ); n < m->target->params.size( ); ++n ) {
						if( m->target->params[n]->default_value and
						    not is_assumable_contract_expr( *m->target->params[n]->default_value, uses_string_size,
						                                    m->target, visiting ) ) {
							return false;
						}
					}
					return true;
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    fc and not fc->object_call and not fc->constructs and fc->target and
				    check_contract_getter( *fc->target, uses_string_size, visiting ) ) {
					for( auto const &arg : fc->params ) {
						if( not is_assumable_contract_expr( *arg, uses_string_size, scope_fn, visiting ) ) {
							return false;
						}
					}
					for( std::size_t n = fc->params.size( ); n < fc->target->params.size( ); ++n ) {
						if( fc->target->params[n]->default_value and
						    not is_assumable_contract_expr( *fc->target->params[n]->default_value, uses_string_size,
						                                    fc->target, visiting ) ) {
							return false;
						}
					}
					return true;
				}
				if( auto const *i = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
				    i and not i->getter and not i->created_element ) {
					if( not is_assumable_contract_expr( *i->target, uses_string_size, scope_fn, visiting ) ) {
						return false;
					}
					for( auto const &index : i->indices ) {
						if( not is_assumable_contract_expr( *index, uses_string_size, scope_fn, visiting ) ) {
							return false;
						}
					}
					return true;
				}
				return false;
			}

			void check_contracts( ASTNodeStatementFunctionUser &f, bool post, bool is_invariant = false ) {
				for( auto &c : f.contracts ) {
					if( c.post != post ) {
						continue;
					}
					auto const here = impl::location_scope( c.condition->line, c.condition->file );
					fail_if( not is_invariant and ( f.is_destructor or lambda_class_of( f ) ),
					         "Contracts require a named function, method, constructor or operator" );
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
							f.contract_result = daw::make_unique<ASTNodeStatementFunctionParam>( "Result" );
							f.contract_result->checked_type = f.checked_result_type;
						}
						declare( f.contract_result->name, f.contract_result.get( ) );
					}
					bool const allow_self = is_invariant or not( f.is_constructor and not post );
					auto const boolean = prog.types.get( "Boolean" );
					bool const saved_clause = std::exchange( in_contract_clause, true );
					bool const saved_post = std::exchange( in_contract_post, post and not is_invariant );
					bool const saved_old = std::exchange( in_contract_old, false );
					fail_if( check_expr( *c.condition, boolean ) != boolean,
					         is_invariant ? "Invariant requires a Boolean" : "Pre and Post require a Boolean" );
					collect_contract_expr( c.parameters, *c.condition, &f, allow_self, &c.old_exprs,
					                       f.contract_result.get( ) );
					std::vector<ASTNodeStatementFunctionUser const *> visiting{ &f };
					bool uses_string_size = false;
					c.assumable = is_assumable_contract_expr( *c.condition, uses_string_size, &f, visiting );
					c.uses_string_size = c.assumable and uses_string_size;
					if( c.message ) {
						auto *literal = dynamic_cast<ASTNodeExpressionValueString *>( c.message.get( ) );
						fail_if( not literal, "Pre and Post message must be a string literal" );
						fail_if( c.message_args.size( ) > 3U,
						         "Pre and Post message supports at most 3 integer arguments" );
						auto const units = literal->escaped ? literal_units( literal->value ) : literal->value;
						std::size_t placeholders = 0;
						std::string format;
						for( std::size_t i = 0; i < units.size( ); ++i ) {
							if( i + 1 < units.size( ) and units[i] == '{' and units[i + 1] == '}' ) {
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
						         std::format( "Pre and Post message has {} placeholders for {} arguments",
						                      placeholders, c.message_args.size( ) ) );
						c.format = c.message_args.empty( ) ? units : std::move( format );
						for( auto const &arg : c.message_args ) {
							check_int64( *arg, "contract message argument" );
							collect_contract_expr( c.message_parameters, *arg, &f, allow_self, &c.message_old_exprs,
							                       f.contract_result.get( ) );
						}
					}
					in_contract_clause = saved_clause;
					in_contract_post = saved_post;
					in_contract_old = saved_old;
					ctx->scopes.pop_back( );
				}
			}

			void check_all_invariants( ) {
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

			void check_function( ASTNodeStatementFunctionUser &f ) {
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
				// Main without a result type has none, rather than one inferred from
				// its RETURNs
				bool const is_main = not f.owner and f.name == "Main";
				auto context = function_context{
				  &f, not f.result_type and not f.is_constructor and not f.is_destructor and not is_main };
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
				states[&f] = CheckState::Done;
				prog.functions.push_back( &f );
			}

			// ************************************************************
			// Type CONST parameters
			// ************************************************************
			/// The type an argument names, or null when it is a value
			[[nodiscard]] TypePtr type_argument( ASTNodeExpression &arg ) {
				if( auto *tn = dynamic_cast<ASTNodeExpressionTypeName *>( &arg ); tn ) {
					return resolve_type( *tn );
				}
				if( auto *r = dynamic_cast<ASTNodeExpressionReflection *>( &arg );
				    r and is_one_of( r->query, { "typeof", "elementtype" } ) ) {
					return computed_type( *r, 0 );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &arg ); m ) {
					auto const written = written_type( *m );
					return written ? resolve_type( *written ) : nullptr;
				}
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &arg );
				if( not id or is_me( id->identifier_name ) or names_a_value( id->identifier_name ) ) {
					return nullptr;
				}
				return find_type( id->identifier_name, 0 );
			}

			/// Takes the arguments that are types out of a call's arguments
			void take_type_args( daw::vector<ASTNodeExpressionPtr> &params,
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
					if( auto *tn = dynamic_cast<ASTNodeExpressionTypeName *>( params[n].get( ) ); tn ) {
						(void)params[n].release( );
						name = ASTNodeExpressionTypeNamePtr( tn );
					} else if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( params[n].get( ) ); id ) {
						name = daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
					} else if( dynamic_cast<ASTNodeExpressionMemberAccess const *>( params[n].get( ) ) ) {
						name = written_type( *params[n] );
					} else {
						name = daw::make_unique<ASTNodeExpressionTypeName>( "std.refl.typeof( ... )" );
						name->computed = std::move( params[n] );
					}
					type_args.push_back( ast::TypeArgument{ n, std::move( name ), t } );
				}
				params = std::move( values );
			}

			/// The type given for parameter n, or null when it is given a value
			[[nodiscard]] static TypePtr type_at( daw::vector<ast::TypeArgument> const &type_args, std::size_t n ) {
				for( auto const &a : type_args ) {
					if( a.position == n ) {
						return a.checked;
					}
				}
				return nullptr;
			}

			/// Works out the types of a FUNCTION Name( of T, ... ) from a call's
			/// arguments, by matching the types of its parameters with theirs
			struct deduction {
				checker &self;
				ASTNodeStatementFunctionUser const &f;
				std::vector<TypePtr> types;
				/// Why there are none
				std::string why{ };

				[[nodiscard]] std::optional<std::size_t> index_of( std::string const &name ) const {
					auto const it = std::find( f.type_params.begin( ), f.type_params.end( ), name );
					return it == f.type_params.end( )
					         ? std::nullopt
					         : std::optional( static_cast<std::size_t>( it - f.type_params.begin( ) ) );
				}

				/// Whether a type uses one of the names that is not known yet
				[[nodiscard]] bool is_open( ASTNodeExpressionTypeName const &pattern ) const {
					for( std::size_t n = 0; n < types.size( ); ++n ) {
						if( not types[n] and mentions( pattern, f.type_params[n] ) ) {
							return true;
						}
					}
					return false;
				}

				/// Whether pattern is just one of the names
				[[nodiscard]] std::optional<std::size_t> whole( ASTNodeExpressionTypeName const &pattern ) const {
					if( pattern.computed or pattern.element or pattern.outer or pattern.rank > 0 or not pattern.extents.empty( ) or
					    not pattern.extent_exprs.empty( ) or not pattern.type_args.empty( ) ) {
						return std::nullopt;
					}
					return index_of( pattern.identifier );
				}

				[[nodiscard]] bool match( ASTNodeExpressionTypeName const &pattern, TypePtr t ) {
					if( std::none_of( f.type_params.begin( ), f.type_params.end( ),
					                  [&]( auto const &name ) { return mentions( pattern, name ); } ) ) {
						// Whether the argument converts to it is checked later
						return true;
					}
					auto const sizes = std::max( pattern.extents.size( ), pattern.extent_exprs.size( ) );
					if( sizes > 0 ) {
						if( not is_fixed_array( t ) or t->extents.size( ) != sizes ) {
							return false;
						}
						t = self.prog.types.element_of( t );
					} else if( pattern.rank > 0 ) {
						if( not( is_array( t ) and t->rank == pattern.rank ) and
						    not( is_fixed_array( t ) and t->extents.size( ) == pattern.rank ) ) {
							return false;
						}
						t = self.prog.types.element_of( t );
					}
					if( pattern.element ) {
						return match( *pattern.element, t );
					}
					if( pattern.type_args.empty( ) ) {
						auto const n = *index_of( pattern.identifier );
						if( types[n] and types[n] != t ) {
							why = std::format( "{} would be both {} and {}", f.type_params[n], type_name( types[n] ),
							                   type_name( t ) );
							return false;
						}
						types[n] = t;
						return true;
					}
					auto const *ci = self.class_of( t );
					if( not ci or not ci->decl->generic or ci->decl->generic->name != pattern.identifier or
					    ci->decl->type_bindings.size( ) != pattern.type_args.size( ) ) {
						return false;
					}
					for( std::size_t n = 0; n < pattern.type_args.size( ); ++n ) {
						if( not match( *pattern.type_args[n], ci->decl->type_bindings[n].second ) ) {
							return false;
						}
					}
					return true;
				}

				[[nodiscard]] bool from( std::vector<ASTNodeExpression *> const &args ) {
					auto params = std::vector<ASTNodeStatementFunctionParam const *>( );
					for( auto const &p : f.params ) {
						if( not p->is_type ) {
							params.push_back( p.get( ) );
						}
					}
					auto pattern_of = [&]( std::size_t n ) -> ASTNodeExpressionTypeName const * {
						return params[std::min( n, params.size( ) - 1U )]->type.get( );
					};
					// A literal takes its type from the other arguments when it can, so
					// they are first, then array literals, then numbers
					auto stage_of = []( ASTNodeExpression const &e ) {
						return is_untyped_literal( e )                                              ? 2
						       : dynamic_cast<ASTNodeExpressionArrayLiteral const *>( &e ) != nullptr ? 1
						                                                                              : 0;
					};
					auto numbers = std::vector<TypePtr>( types.size( ) );
					for( int stage = 0; stage < 3; ++stage ) {
						for( std::size_t n = 0; n < args.size( ); ++n ) {
							auto const *pattern = pattern_of( n );
							if( stage_of( *args[n] ) != stage or not pattern or ( stage > 0 and not is_open( *pattern ) ) or
							    std::none_of( f.type_params.begin( ), f.type_params.end( ),
							                  [&]( auto const &name ) { return mentions( *pattern, name ); } ) ) {
								continue;
							}
							auto const t = self.check_expr( *args[n], nullptr );
							if( not t ) {
								why = std::format( "Argument {} of {} has no value", n + 1, f.name );
								return false;
							}
							if( auto const name = whole( *pattern ); stage == 2 and name ) {
								// Several numbers have one type after widening
								auto &known = numbers[*name];
								auto const common = known ? common_type( known, t ) : t;
								if( not common ) {
									why = std::format( "Argument {} of {} is {}, which does not match {}: {} would be both {} and {}",
									                   n + 1, f.name, type_name( t ), pattern->display_name( ), f.type_params[*name],
									                   type_name( known ), type_name( t ) );
									return false;
								}
								known = common;
								continue;
							}
							why.clear( );
							if( not match( *pattern, t ) ) {
								why = std::format( "Argument {} of {} is {}, which does not match {}{}{}", n + 1, f.name,
								                   type_name( t ), pattern->display_name( ), why.empty( ) ? "" : ": ", why );
								return false;
							}
						}
					}
					for( std::size_t n = 0; n < types.size( ); ++n ) {
						types[n] = types[n] ? types[n] : numbers[n];
						if( not types[n] ) {
							why = std::format( "The type {} of {} cannot be worked out from these arguments", f.type_params[n],
							                   f.name );
							return false;
						}
						if( bool const number = is_number_param( f.number_params, f.type_params[n] );
						    number != ( types[n]->number != nullptr ) ) {
							why = std::format( "{} of {} is a {}, but would be {}", f.type_params[n], f.name,
							                   number ? "number" : "type", type_name( types[n] ) );
							return false;
						}
					}
					return true;
				}
			};

			/// What a call with the values and the types can call f as: f itself,
			/// its copy made for the types, or null when it does not accept them.
			/// why is set when it is because f's types cannot be worked out
			[[nodiscard]] ASTNodeStatementFunctionUser *
			candidate( ASTNodeStatementFunctionUser &f, std::vector<ASTNodeExpression *> const &args,
			           daw::vector<ast::TypeArgument> const &type_args, std::string &why ) {
				auto const count = args.size( );
				if( not f.takes_types( ) ) {
					return type_args.empty( ) and accepts_count( f, count ) and not misses_name( f, why ) ? &f : nullptr;
				}
				auto const total = count + type_args.size( );
				for( std::size_t n = 0; n < f.params.size( ); ++n ) {
					if( f.params[n]->is_type != ( n < total and type_at( type_args, n ) ) ) {
						return nullptr;
					}
				}
				if( total > f.params.size( ) and ( f.params.empty( ) or not f.params.back( )->is_pack ) ) {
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
				auto deduced = deduction{ *this, f, std::vector<TypePtr>( f.type_params.size( ) ) };
				if( not f.type_params.empty( ) and not deduced.from( args ) ) {
					if( why.empty( ) ) {
						why = std::move( deduced.why );
					}
					return nullptr;
				}
				auto *bound = bind_types( f, type_args, deduced.types );
				return accepts_count( *bound, count ) and not misses_name( *bound, why ) ? bound : nullptr;
			}

			/// A copy of a function made for its Type CONST arguments, without
			/// those parameters, and for the types worked out for its ( of ... ).
			/// Their names stand for the types in it
			[[nodiscard]] ASTNodeStatementFunctionUser *
			bind_types( ASTNodeStatementFunctionUser &f, daw::vector<ast::TypeArgument> const &type_args,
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
				auto *typed = dynamic_cast<ASTNodeStatementFunctionUser *>( cloned.get( ) );
				daw_fail_if( not typed, "Unexpected function clone" );
				(void)cloned.release( );
				auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
				copy->line = f.line;
				copy->file = f.file;
				auto bind = [&]( std::string const &name, TypePtr t ) {
					copy->type_bindings.emplace_back( name, t );
					// As for an untyped parameter, only code that can use a Handle can
					// make one for it
					copy->is_unsafe = copy->is_unsafe or ( not t->number and is_handle( prog.types.innermost( t ) ) );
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
							bool const whole = p->type->identifier == name and p->type->rank == 0 and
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
			void explain_type_arguments( std::string const &name,
			                             std::vector<ASTNodeStatementFunctionUser *> const &functions,
			                             std::size_t count, daw::vector<ast::TypeArgument> const &type_args ) const {
				for( auto const *f : functions ) {
					for( std::size_t n = 0; n < count and n < f->params.size( ); ++n ) {
						auto const &p = *f->params[n];
						auto const t = type_at( type_args, n );
						fail_if( p.is_type and not t,
						         std::format( "Argument {} of {} must be a type, such as Int32, as the parameter {} is "
						                      "a Type",
						                      n + 1, name, p.name ) );
						fail_if( t and not p.is_type,
						         std::format( "Argument {} of {} is the type {}, but the parameter {} takes a value",
						                      n + 1, name, type_name( t ), p.name ) );
					}
				}
			}

			/// What a function made for types, with no other parameters, gives when
			/// types alone decide it: a predicate such as one that returns
			/// std.refl.valid( ... ).  Empty when it has to run
			[[nodiscard]] std::optional<bool> predicate_result( ASTNodeStatementFunctionUser const &f ) {
				if( f.type_bindings.empty( ) or not f.params.empty( ) or not f.body or
				    f.checked_result_type != prog.types.get( "Boolean" ) or states[&f] != CheckState::Done ) {
					return std::nullopt;
				}
				ASTNodeExpression const *returned = nullptr;
				(void)decide( *f.body, returned );
				return returned ? constant_condition( *returned ) : std::nullopt;
			}

			/// Follows statements that types decide to the RETURN they reach, and
			/// what it returns.  Returns whether to go on to the statement after n
			[[nodiscard]] static bool decide( ASTNode const &n, ASTNodeExpression const *&result ) {
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( &n ); b ) {
					return std::all_of( b->body.begin( ), b->body.end( ),
					                    [&]( auto const &item ) { return decide( *item, result ); } );
				}
				if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( &n ); r ) {
					result = r->expression.get( );
					return false;
				}
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( &n ); i ) {
					auto const c = constant_condition( *i->condition );
					if( not c ) {
						return false;
					}
					if( *c ) {
						return decide( *i->true_block, result );
					}
					return not i->false_block or decide( *i->false_block, result );
				}
				return dynamic_cast<ASTNodeStatementAlias const *>( &n ) or
				       dynamic_cast<ASTNodeStatementConst const *>( &n );
			}

			// ************************************************************
			// WHERE
			// ************************************************************
			/// An expression as the program writes it, for messages, or empty for
			/// one that is not usual in a WHERE
			[[nodiscard]] static std::string source_text( ASTNodeExpression const &e ) {
				auto list = []( auto const &params, daw::vector<ast::TypeArgument> const &types ) {
					auto result = std::string( "(" );
					auto const count = params.size( ) + types.size( );
					std::size_t value = 0;
					for( std::size_t n = 0; n < count; ++n ) {
						auto text = std::string( );
						for( auto const &t : types ) {
							if( t.position == n ) {
								text = t.type->computed ? source_text( *t.type->computed ) : t.type->display_name( );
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
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					auto const inner = source_text( *b->expression );
					return inner.empty( ) ? inner : "( " + inner + " )";
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					return i->identifier_name;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionTypeName const *>( &e ); t ) {
					return t->computed ? source_text( *t->computed ) : t->display_name( );
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e ); v ) {
					return v->value ? "true" : "false";
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueString const *>( &e ); v ) {
					return '"' + v->value + '"';
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueInteger const *>( &e );
				    v and v->raw_value( ) <= std::numeric_limits<std::uint64_t>::max( ) ) {
					return std::to_string( static_cast<std::uint64_t>( v->raw_value( ) ) );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e ); c ) {
					auto const args = list( c->params, c->type_args );
					return args.empty( ) ? args : c->identifier + args;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r ) {
					auto const args = list( r->params, no_types );
					return args.empty( ) ? args : "std.refl." + r->query + args;
				}
				if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( &e ); is ) {
					// A type on the left is held as std.refl.value( T )
					auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( is->expression.get( ) );
					auto const left = source_text( r and r->query == "value" ? *r->params[0] : *is->expression );
					return left.empty( ) ? left : left + " is " + source_text( *is->type );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e ); op ) {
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
			[[nodiscard]] static ASTNodeExpression const &false_part( ASTNodeExpression const &e ) {
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return false_part( *b->expression );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				    op and op->left and is_one_of( op->identifier, { "AND", "AND_NSS" } ) ) {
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
			/// std.refl.valid, in it or in the predicates it calls
			[[nodiscard]] static std::string error_behind( ASTNodeExpression const &e ) {
				auto const &part = false_part( e );
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &part ); r ) {
					return r->why;
				}
				auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &part );
				if( call and call->known_from_types and call->target and call->target->body ) {
					ASTNodeExpression const *returned = nullptr;
					(void)decide( *call->target->body, returned );
					return returned ? error_behind( *returned ) : std::string( );
				}
				return { };
			}

			/// Why a call with these argument types cannot choose f because of its
			/// WHERE, or empty when it can.  arg_types gives the untyped
			/// parameters their types
			[[nodiscard]] std::string unmet_where( ASTNodeStatementFunctionUser const &f,
			                                       std::vector<TypePtr> const &arg_types,
			                                       std::string const &class_name = std::string( ) ) {
				if( not f.where ) {
					return { };
				}
				auto key = class_name.empty( ) ? std::format( "{}", static_cast<void const *>( &f ) ) : class_name;
				for( std::size_t n = 0; n < f.params.size( ); ++n ) {
					if( not f.params[n]->type and n < arg_types.size( ) ) {
						key += std::format( "|{}", static_cast<void const *>( arg_types[n] ) );
					}
				}
				if( auto it = unmet_constraints.find( key ); it != unmet_constraints.end( ) ) {
					return it->second;
				}
				auto const here = impl::location_scope( f.line, f.file );
				if( not constraints_in_progress.insert( key ).second ) {
					constraint_cycle = true;
					fail( std::format( "The WHERE of {} depends on itself: working it out needs to know whether {} "
					                   "can be called with the same types",
					                   function_label( f ), function_label( f ) ) );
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
					param->checked_type = p.type ? p.checked_type : n < arg_types.size( ) ? arg_types[n] : nullptr;
					param->line = f.line;
					param->file = f.file;
					auto const t = param->checked_type;
					// As its instance for a Handle is
					inside->is_unsafe = inside->is_unsafe or
					                    ( t and is_handle( prog.types.innermost( t ) ) );
					declare( p.name, param.get( ) );
					inside->params.push_back( std::move( param ) );
				}
				auto condition = clone_node( f.where );
				auto const &e = *condition;
				auto const boolean = prog.types.get( "Boolean" );
				auto const t = check_expr( *condition, boolean );
				fail_if( t != boolean, std::format( "WHERE needs a Boolean, not {}", type_name( t ) ) );
				auto met = constant_condition( e );
				if( not met ) {
					// Not decided by types alone, so it is run
					auto const value = evaluate_value( e, boolean, "The WHERE", false );
					met = constant_condition( **value );
					daw_fail_if( not met, "Unexpected value of a WHERE" );
				}
				auto why = std::string( );
				if( not *met ) {
					auto const text = source_text( false_part( e ) );
					auto types = bindings_label( f );
					for( auto const &p : inside->params ) {
						if( types.empty( ) or not f.params[static_cast<std::size_t>( &p - &inside->params[0] )]->type ) {
							types += std::format( "{}{} as {}", types.empty( ) ? "" : ", ", p->name,
							                      type_name( p->checked_type ) );
						}
					}
					why = std::format( "needs {}, which is FALSE{}{}", text.empty( ) ? "its WHERE to be TRUE" : text,
					                   types.empty( ) ? "" : " for ", types );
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
			[[nodiscard]] bool is_excluded( ASTNodeStatementFunctionUser const &f ) {
				return missing_names.contains( &f ) or
				       ( f.where and states[&f] == CheckState::NotStarted and not unmet_where( f, { } ).empty( ) );
			}

			/// A copy of a function with a pack, for a call's arguments in the pack:
			/// a parameter for each, of the pack's type, or untyped so that the
			/// copy is made for each call's types.  Copying expands the uses of
			/// the pack, see pack_expansion.h.  When no FOREACH uses the pack, a
			/// literal argument stays a literal where the pack is passed on, so the
			/// copy is made for its value
			[[nodiscard]] ASTNodeStatementFunctionUser *
			expand_pack( ASTNodeStatementFunctionUser &f,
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
				auto const uses_key = std::format( "{}:{}", static_cast<void *>( &f ), count );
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
				auto *typed = dynamic_cast<ASTNodeStatementFunctionUser *>( cloned.get( ) );
				fail_if( not typed, "Unexpected function clone" );
				(void)cloned.release( );
				auto copy = daw::unique_ptr<ASTNodeStatementFunctionUser>( typed );
				copy->line = f.line;
				copy->file = f.file;
				copy->params.pop_back( );
				for( std::size_t n = 0; n < count; ++n ) {
					auto param =
					  daw::make_unique<ASTNodeStatementFunctionParam>( ast::pack_element( pack.name, n ) );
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
				copy->line = generic.line;
				copy->file = generic.file;
				for( std::size_t n = 0; n < copy->params.size( ); ++n ) {
					auto &param = copy->params[n];
					if( not param->type ) {
						param->type = daw::make_unique<ASTNodeExpressionTypeName>(
						  arg_types[n]->identifier, arg_types[n]->rank );
						param->type->extents = arg_types[n]->extents;
						// An instance for a Handle can only be called where Handles can be
						// used, so it can use them too
						if( is_handle( prog.types.innermost( arg_types[n] ) ) ) {
							copy->is_unsafe = true;
						}
					}
				}
				auto *result = copy.get( );
				if( not generic.foreign_name.empty( ) ) {
					foreign_origin[result] = foreign_origin.contains( &generic ) ? foreign_origin.at( &generic )
					                                                              : &generic;
					foreign_call[result] = impl::error_location;
				}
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
			/// The function an ALIAS stands for, or name when it is not one
			[[nodiscard]] std::string function_alias( std::string const &name ) const {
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
				if( auto const *target = in_prelude( ) ? nullptr : find( globals ); target ) {
					return *target;
				}
				return name;
			}

			void check_function_alias( std::string const &alias, std::string const &target ) const {
				for( auto const &c : callables ) {
					if( c.name == target and not c.is_operator ) {
						return;
					}
				}
				fail( std::format( "ALIAS {}: there is no type or function {}", alias, target ) );
			}

			[[nodiscard]] ASTNodeStatementFunctionUser *
			resolve_call( std::string const &called, bool want_operator,
			              std::vector<ASTNodeExpression *> const &args,
			              TypePtr literal_hint,
			              daw::vector<ast::TypeArgument> const &type_args = daw::vector<ast::TypeArgument>( ) ) {
				auto const name = want_operator ? called : function_alias( called );
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				auto named = std::vector<ASTNodeStatementFunctionUser *>( );
				auto not_deduced = std::string( );
				// Making a copy for types can add to callables, so they are found first
				for( auto const &c : callables ) {
					if( not want_operator and is_hidden( *c.function ) ) {
						continue;
					}
					if( c.name == name and c.is_operator == want_operator and
					    ( c.function->takes_types( ) or not type_args.empty( ) or
					      accepts_count( *c.function, args.size( ) ) ) and
					    not is_instance( *c.function ) ) {
						named.push_back( c.function );
					}
				}
				for( auto *f : named ) {
					if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
						candidates.push_back( c );
					}
				}
				auto const kind = want_operator ? "OPERATOR" : "FUNCTION";
				auto const count = args.size( ) + type_args.size( );
				if( candidates.empty( ) ) {
					explain_type_arguments( name, named, count, type_args );
					fail_if( not not_deduced.empty( ), not_deduced );
				}
				fail_if( candidates.empty( ),
				         std::format( "There is no {} {} taking {} argument{}", kind, name, count,
				                      count == 1 ? "" : "s" ) );
				return resolve_among( name, kind, candidates, args, literal_hint );
			}

			/// Whether an argument is a number's literal that can have type to: a
			/// whole number is any integer, and one with a point any float
			[[nodiscard]] bool literal_can_be( ASTNodeExpression const &e, TypePtr literal, TypePtr to ) {
				if( not is_untyped_literal( e ) or not literal or not to ) {
					return false;
				}
				auto const lane = lane_type( to );
				return is_integer( literal ) ? is_integer( lane ) : is_float( literal ) and is_float( lane );
			}

			/// Chooses among candidates that accept the number of arguments: the
			/// best match of the argument types.  A generic candidate is
			/// instantiated for the argument types
			[[nodiscard]] ASTNodeStatementFunctionUser *
			resolve_among( std::string const &name, std::string_view kind,
			               std::vector<ASTNodeStatementFunctionUser *> candidates,
			               std::vector<ASTNodeExpression *> const &args,
			               TypePtr literal_hint ) {
				// A function with a pack is made for the number of arguments, with
				// a parameter for each.  It is then chosen and made for their types
				// as any function is
				for( auto &c : candidates ) {
					if( not c->params.empty( ) and c->params.back( )->is_pack ) {
						c = expand_pack(
						  *c, std::vector<ASTNodeExpression *>( args.begin( ) + static_cast<std::ptrdiff_t>(
						                                                         c->params.size( ) - 1 ),
						                                       args.end( ) ) );
					}
				}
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
					auto const why = unmet_where( *chosen, arg_types );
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
							// an untyped one.  T[] is better than T
							auto const at_most = [&] {
								switch( param->deduced ) {
								case ast::Deduced::No:
									return 6;
								case ast::Deduced::Part:
									return 2;
								case ast::Deduced::Whole:
									return 1;
								}
								return 6;
							}( );
							if( param->checked_type == arg_types[n] ) {
								score += at_most;
							} else if( ( not param->is_mutable and
							             views_as( arg_types[n], param->checked_type ) ) or
							           implicitly_convertible( arg_types[n],
							                                   param->checked_type ) or
							           literal_can_be( *args[n], arg_types[n], param->checked_type ) ) {
								score += std::min( at_most, 3 );
							} else {
								score = -1;
							}
						}
						if( score < 0 or score < best_score ) {
							continue;
						}
						// A WHERE that is FALSE takes a function out of the choice, and of
						// two that match as well, one with a WHERE is chosen
						if( auto why = unmet_where( *c, arg_types ); not why.empty( ) ) {
							if( unmet.empty( ) ) {
								unmet = std::format( ".  One {} {}", kind, why );
							}
							continue;
						}
						if( kind == "FUNCTION" and chosen and score == best_score and in_prelude_file( *c ) != in_prelude_file( *chosen ) ) {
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
					         std::format( "No {} matches the arguments of {}{}", kind, name, unmet ) );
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
						auto const *root = lvalue_root( *args[n] );
						fail_if( not root or constant_root( *args[n] ),
						         std::format( "Argument {} of {} is passed to the MUTABLE "
						                      "parameter {}, so it must be a variable",
						                      n + 1, name, param->name ) );
						fail_if( param->type and arg_types[n] != param->checked_type,
						         std::format( "Argument {} of {} is passed to the MUTABLE "
						                      "parameter {}, so it must be a {}, not a {}",
						                      n + 1, name, param->name,
						                      type_name( param->checked_type ),
						                      type_name( arg_types[n] ) ) );
					} else if( param->type and not views_as( arg_types[n], param->checked_type ) ) {
						require_convertible(
						  arg_types[n], param->checked_type,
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
						fail_if( m != n and chosen->params[m]->is_mutable and
						           lvalue_root( *args[m] ) == root and not through_index( *args[m] ),
						         std::format( "Argument {} of {} is an element of an array that "
						                      "argument {} also passes to a MUTABLE parameter, "
						                      "which could change the array's size",
						                      n + 1, name, m + 1 ) );
					}
				}
				fail_if( not chosen->foreign_name.empty( ) and
				           not( ctx and ctx->function->is_unsafe ),
				         std::format( "{} is a LIB function.  Calling it is an unsafe operation, "
				                      "so it can only be done in an UNSAFE FUNCTION",
				                      name ) );
				fail_if( chosen->intrinsic == "asm" and not( ctx and ctx->function->is_unsafe ),
				         "ASM is an unsafe operation, so it can only be used in an UNSAFE FUNCTION" );
				// A system call, or an address, can reach any memory
				fail_if( ( is_one_of( chosen->intrinsic, { "syscall", "array_address" } ) or
				           chosen->intrinsic.starts_with( "llvm." ) or
				           is_one_of( chosen->intrinsic,
				                      { "handle_store", "copy_to_handle", "array_handle", "array_own_handle",
				                        "make_mutable_view" } ) or
				           is_view_function( chosen ) ) and
				           not( ctx and ctx->function->is_unsafe ),
				         std::format( "Calling {} is an unsafe operation, so it can only be done in an "
				                      "UNSAFE FUNCTION",
				                      name ) );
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
						if( is_mask( l ) ) {
							// Lane by lane, and both operands always run
							auto r = check_expr( *op.right, l );
							fail_if( r != l, std::format( "{} needs two masks of the same type, not {} and {}",
							                              name, type_name( l ), type_name( r ) ) );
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
						if( is_vector( l ) or is_vector( r ) ) {
							return check_vector_operator( name, l, r, bitwise, shift, comparison );
						}
						if( is_text_unit( l ) or is_text_unit( r ) ) {
							// Char8 and CodePoint compare with their own type, and have no
							// arithmetic
							auto const describe =
							  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
							fail_if( not comparison,
							         std::format( "{} has no arithmetic: {}.  Convert it with AS",
							                      type_name( is_text_unit( l ) ? l : r ), describe ) );
							fail_if( l != r, std::format( "Cannot compare {}.  Convert with AS", describe ) );
							return boolean;
						}
						if( ( is_enum( l ) and not class_of( r ) ) or ( is_enum( r ) and not class_of( l ) ) ) {
							// An ENUM compares with its own type, by number
							auto const describe =
							  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
							fail_if( not comparison,
							         std::format( "{} is an ENUM, which has no arithmetic: {}.  Convert it with AS",
							                      type_name( is_enum( l ) ? l : r ), describe ) );
							fail_if( l != r, std::format( "Cannot compare {}.  Convert with AS", describe ) );
							return boolean;
						}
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
					if( is_mask( r ) ) {
						return r;
					}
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
						hint = lane_type( hint );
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
					if( r and ( is_numeric( r ) or ( is_vector( r ) and not is_mask( r ) ) ) ) {
						return r;
					}
				}
				if( name == "!" ) {
					auto r = check_expr( *op.right, hint );
					if( class_of( r ) and not is_array( r ) ) {
						op.target = resolve_call( name, true, { op.right.get( ) }, hint );
						return op.target->checked_result_type;
					}
					fail_if( not r or not ( is_integer( r ) or ( is_vector( r ) and lane_is_integer( r ) ) ),
					         std::format( "! needs an integer operand, not {}", type_name( r ) ) );
					return r;
				}
				op.target = resolve_call( name, true, { op.right.get( ) }, hint );
				return op.target->checked_result_type;
			}

			TypePtr check_call( ASTNodeExpressionFunctionCall &call, TypePtr hint ) {
				fail_if( early_constant and not signatures_ready,
				         std::format( "CONST {} is used by an ALIAS or a signature, so its value cannot call anything",
				                      early_constant ? early_constant->name : std::string( ) ) );
				if( call.object_call ) {
					return check_expr( *call.object_call, hint );
				}
				if( in_contract_clause and not call.constructed and is_old( call.identifier ) ) {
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
				if( auto const dot = call.identifier.rfind( '.' );
				    dot != std::string::npos and is_integer_type_function( std::string_view( call.identifier ).substr( dot + 1 ) ) ) {
					// T.try_from( n ), of a type that T stands for
					if( auto const type = find_type( call.identifier.substr( 0, dot ), 0 ); has_integer_functions( type ) ) {
						call.object_call =
						  integer_type_call( type, std::string( call.identifier.substr( dot + 1 ) ), call.params, call );
						return check_expr( *call.object_call, hint );
					}
				}
				auto made = TypePtr( );
				if( call.constructed and call.constructed->outer ) {
					// Type.Name( ... ), whose name can be anything's
					made = resolve_type( *call.constructed );
				} else if( call.constructed ) {
					// A generic class for types, which then has the whole as its name
					fail_if( not generic_classes.contains( call.constructed->identifier ) and
					           ( is_function_name( function_alias( call.constructed->identifier ) ) or
					             ( current_class( ) and has_method( *current_class( ), call.constructed->identifier ) ) ),
					         std::format( "The types of FUNCTION {} are worked out from its arguments, so they are not given: "
					                      "{}( ... )",
					                      call.constructed->identifier, call.constructed->identifier ) );
					call.identifier = resolve_type( *call.constructed )->identifier;
				}
				if( not made and names_a_value( call.identifier ) ) {
					// A variable whose class has an OPERATOR () is called
					auto id = daw::make_unique<ASTNodeIdentifier>( call.identifier );
					id->line = call.line;
					id->file = call.file;
					auto const t = check_expr( *id, nullptr );
					if( auto *ci = t ? class_of( t ) : nullptr; ci and has_call_operator( *ci ) ) {
						fail_if( is_function_name( call.identifier ),
						         std::format( "{} is both a variable and a FUNCTION; rename one", call.identifier ) );
						call.object_call = object_call( std::move( id ), call.params, call );
						return check_expr( *call.object_call, hint );
					}
					fail_if( not is_function_name( call.identifier ) and t,
					         std::format( "{} has type {}, which cannot be called: it is not a FUNCTION, and not a "
					                      "CLASS with OPERATOR ()",
					                      call.identifier, type_name( t ) ) );
				}
				if( auto t = made ? made : find_type( call.identifier, 0 ); t ) {
					if( auto *ci = class_of( t ); ci ) {
						return check_construct( call, *ci );
					}
					if( is_vector( t ) ) {
						return check_vector_construct( call, t );
					}
					// A type name: construction, Type() or Type( value )
					fail_if( call.params.size( ) > 1,
					         std::format( "{}() takes at most one argument", type_name( t ) ) );
					if( call.params.size( ) == 1 and t == prog.types.get( "CodePoint" ) and
					    check_expr( *call.params[0], t ) == prog.string_type ) {
						// CodePoint( "a" ): the only code point of a string
						call.target =
						  resolve_call( "__CodePointOf", false, { call.params[0].get( ) }, nullptr );
						return t;
					}
					if( call.params.size( ) == 1 ) {
						require_convertible( check_expr( *call.params[0], t ), t,
						                     std::format( "{}()", type_name( t ) ) );
					} else if( auto *ci = is_fixed_array( t ) ? class_of( prog.types.in_place( t ) ) : nullptr; ci ) {
						ensure_members_for_construction( *ci );
						fail_if( not ci->has_default_constructor,
						         std::format( "{}() makes its elements, and CLASS {} has no constructor that takes no "
						                      "arguments",
						                      type_name( t ), ci->decl->name ) );
						ensure_lifetime( *ci, true );
					}
					return t;
				}
				if( function_alias( call.identifier ) == "std.simd.shuffle" ) {
					return check_shuffle( call );
				}
				if( function_alias( call.identifier ) == "std.target.has" ) {
					auto const *feature = call.params.size( ) == 1
					                        ? dynamic_cast<ASTNodeExpressionValueString *>( call.params[0].get( ) )
					                        : nullptr;
					fail_if( not feature, "std.target.has needs a feature's name, as a string literal" );
					(void)check_expr( *call.params[0], nullptr );
					auto const has = options and options->has_feature ? options->has_feature( feature->value )
					                                                  : std::optional<bool>( );
					fail_if( not has, std::format( "\"{}\" is not a feature of any CPU LLVM knows", feature->value ) );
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
				if( auto *ci = current_class( ); ci and has_method( *ci, call.identifier ) ) {
					call.target = resolve_method( *ci, call.identifier, args, call.type_args );
					return call.target->checked_result_type;
				}
				// In a lambda, on the self it captured
				if( auto *ci = current_class( ); ci and ci->is_lambda ) {
					if( auto *sc = self_class( ); sc and has_method( *sc, call.identifier ) ) {
						auto me = daw::make_unique<ASTNodeIdentifier>( "self" );
						me->line = call.line;
						me->file = call.file;
						auto mc = daw::make_unique<ASTNodeExpressionMethodCall>( std::move( me ), call.identifier,
						                                                         std::move( call.params ) );
						call.params = daw::vector<ASTNodeExpressionPtr>( );
						mc->type_args = std::move( call.type_args );
						call.type_args = daw::vector<ast::TypeArgument>( );
						mc->line = call.line;
						mc->file = call.file;
						call.object_call = std::move( mc );
						return check_expr( *call.object_call, hint );
					}
				}
				auto *target = resolve_call( call.identifier, false, args, nullptr, call.type_args );
				if( auto const known = predicate_result( *target ); known ) {
					call.constant_result = known;
					call.known_from_types = true;
				}
				call.target = specialize( *target, args );
				fail_if( call.target->intrinsic == "will_write_promise" and statement_expression != &call,
				         "std.optimization.will_write_promise must be a standalone statement" );
				return call.target->checked_result_type;
			}

			// ************************************************************
			// Arrays
			// ************************************************************
			/// The type of each lane of a vector, or the type itself for any other
			[[nodiscard]] TypePtr lane_type( TypePtr t ) {
				return t and is_vector( t ) ? prog.types.get( vector_element_name( t ) ) : t;
			}

			/// The mask a comparison of vectors of t's lanes gives
			[[nodiscard]] TypePtr mask_type( TypePtr t ) {
				return prog.types.get( std::format( "{}Booleanx{}", vector_namespace, get_type_info( t ).lanes ) );
			}

			[[nodiscard]] static bool is_mask( TypePtr t ) {
				return t and is_vector( t ) and lane_kind( t ) == TypeKind::Boolean;
			}

			/// Type( ... ) for a vector type: every lane zero, one value for every
			/// lane, a value for each lane, or Type( values, index ), the lanes from
			/// values[index] on
			/// Whether lanes can be loaded from and stored to t: an array or a fixed
			/// array with one size
			[[nodiscard]] static bool holds_lanes( TypePtr t ) {
				return ( is_array( t ) and t->rank == 1 ) or ( is_fixed_array( t ) and t->extents.size( ) == 1 );
			}

			TypePtr check_vector_construct( ASTNodeExpressionFunctionCall &call, TypePtr t ) {
				auto const lanes = get_type_info( t ).lanes;
				auto const lane = lane_type( t );
				auto const name = type_name( t );
				if( call.params.empty( ) ) {
					return t;
				}
				if( call.params.size( ) == 2 ) {
					if( auto from = check_expr( *call.params[0], nullptr ); from and ( is_array( from ) or is_fixed_array( from ) ) ) {
						// Text and bytes load as the numbers they hold
						bool const bytes = lane == prog.types.get( "UInt8" );
						auto const element = get_type_info( prog.types.element_of( from ) ).kind;
						bool const holds_bytes = element == TypeKind::Char8 or element == TypeKind::Byte;
						fail_if( ( prog.types.element_of( from ) != lane and not( bytes and holds_bytes ) ) or not holds_lanes( from ),
						         std::format( "{}( values, index ) needs a {}[]{}, not a {}", name, type_name( lane ),
						                      bytes ? ", Char8[] or Byte[]" : "", type_name( from ) ) );
						check_int64( *call.params[1], "The index" );
						return t;
					}
				}
				if( call.params.size( ) == 1 ) {
					auto value = check_expr( *call.params[0], lane );
					require_convertible( value, t, std::format( "The value of {}( )", name ) );
					return t;
				}
				fail_if( call.params.size( ) != lanes,
				         std::format( "{}( ) takes a value for each of its {} lanes, one value for "
				                      "all of them, or an array and an index; it was given {} values",
				                      name, lanes, call.params.size( ) ) );
				for( std::size_t n = 0; n < lanes; ++n ) {
					require_convertible( check_expr( *call.params[n], lane ), lane,
					                     std::format( "Lane {} of {}( )", n, name ) );
				}
				return t;
			}

			/// std.simd.shuffle( v, lanes... ) or shuffle( a, b, lanes... ): a vector of
			/// the given lanes, which are constants
			TypePtr check_shuffle( ASTNodeExpressionFunctionCall &call ) {
				fail_if( call.params.size( ) < 2,
				         "std.simd.shuffle needs a vector, or two of the same type, and the lanes to take" );
				auto const first = check_expr( *call.params[0], nullptr );
				fail_if( not first or not is_vector( first ),
				         std::format( "std.simd.shuffle needs a vector, not a {}", type_name( first ) ) );
				auto const lanes = get_type_info( first ).lanes;
				auto start = std::size_t{ 1 };
				if( auto const second = check_expr( *call.params[1], nullptr ); second and is_vector( second ) ) {
					fail_if( second != first,
					         std::format( "std.simd.shuffle takes two vectors of the same type, not {} and {}",
					                      type_name( first ), type_name( second ) ) );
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
					         std::format( "Lane {} is out of range: std.simd.shuffle of {} {} has lanes 0 to {}",
					                      static_cast<long long>( lane ), call.shuffles_two ? "two" : "a",
					                      type_name( first ), available - 1U ) );
					call.lane_order.push_back( static_cast<int>( lane ) );
				}
				auto const name =
				  std::format( "{}{}x{}", vector_namespace, vector_element_name( first ), call.lane_order.size( ) );
				auto info = type_info{ TypeKind::Boolean, 0 };
				fail_if( call.lane_order.empty( ) or not builtin_type_info( name, info ),
				         std::format( "std.simd.shuffle gives a vector, so it takes a power of two lanes, at "
				                      "least 2 and at most 512 bits; {} lanes of {} is not one",
				                      call.lane_order.size( ), vector_element_name( first ) ) );
				return prog.types.get( name );
			}

			/// An operator with a vector operand: each lane is combined with the
			/// same lane of the other operand, or with the other operand when it is
			/// a number
			TypePtr check_vector_operator( std::string const &name, TypePtr l, TypePtr r,
			                               bool bitwise, bool shift, bool comparison ) {
				auto const describe =
				  std::format( "{} {} {}", type_name( l ), name, type_name( r ) );
				if( shift ) {
					fail_if( not is_vector( l ) or not lane_is_integer( l ) or
					           not( r == l or ( not is_vector( r ) and is_integer( r ) ) ),
					         "A vector shift needs integer lanes, shifted by an integer or a vector of "
					         "the same type: " +
					           describe );
					return l;
				}
				auto common = common_type( l, r );
				fail_if( not common,
				         std::format( "Cannot combine {}.  A number combines with each lane of a "
				                      "vector its type widens to, and vectors combine with their own "
				                      "type; use AS",
				                      describe ) );
				if( is_mask( common ) ) {
					fail_if( not comparison or ( name != "=" and name != "<>" ),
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
			void check_int64( ASTNodeExpression &e, std::string_view what ) {
				auto const int64 = prog.types.get( "Int64" );
				require_convertible( check_expr( e, int64 ), int64, what );
			}

			[[nodiscard]] std::uint64_t check_alignment( ASTNodeExpression &e, std::string_view what ) {
				check_int64( e, what );
				auto const alignment = constant_extent( e );
				if( not alignment or *alignment <= 0 or ( *alignment & ( *alignment - 1 ) ) != 0 ) {
					fail( std::format( "{} must be a positive constant power of two", what ) );
				}
				return static_cast<std::uint64_t>( *alignment );
			}

			[[nodiscard]] std::optional<std::uint64_t> array_alignment_request( ASTNodeExpression const &e ) {
				auto const *arg = strip_brackets( &e );
				if( auto const *call = dynamic_cast<ASTNodeExpressionCall const *>( arg ); call and not call->object_call ) {
					arg = call->callee.get( );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( arg ); ix and ix->created_element ) {
					return ix->requested_alignment;
				}
				if( dynamic_cast<ASTNodeExpressionArrayLiteral const *>( arg ) ) {
					return 0;
				}
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( arg );
				auto const *var = id ? dynamic_cast<ASTNodeStatementVar const *>( id->declaration ) : nullptr;
				if( var and not prog.member_of.contains( var ) ) {
					return var->rhs ? array_alignment_request( *var->rhs ) : std::optional<std::uint64_t>( 0 );
				}
				return std::nullopt;
			}

			void check_array_assignment_alignment( TypePtr t, ASTNodeExpression const &left,
			                                       ASTNodeExpression const &right ) {
				if( not options->malloc_alignment ) {
					return;
				}
				auto const to = array_alignment_request( left );
				auto const from = array_alignment_request( right );
				if( to and from and *to != *from ) {
					auto const ordinary = std::max( *options->malloc_alignment,
					                                type_alignment( prog.types.element_of( t ) ) );
					auto const destination = std::max( ordinary, *to );
					auto const source = std::max( ordinary, *from );
					fail_if( destination != source,
					         std::format( "Cannot assign a {}-byte-aligned array buffer to a {}-byte-aligned array buffer",
					                      source, destination ) );
				}
			}

			/// Whether a name refers to a variable, parameter, CONST or member, which
			/// hides a type of the same name
			/// Whether a class's objects can be called: it has an OPERATOR ()
			[[nodiscard]] static bool has_call_operator( class_info const &ci ) {
				return std::any_of( ci.methods.begin( ), ci.methods.end( ),
				                    []( auto const *f ) { return f->name == "()"; } );
			}

			/// The lambda class a function belongs to, or null
			[[nodiscard]] class_info const *lambda_class_of( ASTNodeStatementFunctionUser const &f ) const {
				if( not f.owner ) {
					return nullptr;
				}
				auto const t = prog.types.find( f.owner->name, 0 );
				auto const it = t ? prog.classes.find( t ) : prog.classes.end( );
				return it != prog.classes.end( ) and it->second.is_lambda ? &it->second : nullptr;
			}

			/// The lambda class of a type, or null
			[[nodiscard]] class_info const *lambda_class_of( TypePtr t ) const {
				auto const it = t ? prog.classes.find( t ) : prog.classes.end( );
				return it != prog.classes.end( ) and it->second.is_lambda ? &it->second : nullptr;
			}

			/// Whether a value of the type refers to variables: a lambda that
			/// captures some, or an array of them.  Such a value is copied, never
			/// moved, so that only the lambda made where the variables are refers
			/// to them, and every copy has its own
			[[nodiscard]] bool holds_captures( TypePtr t ) const {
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
			TypePtr check_lambda( ASTNodeExpressionLambda &l ) {
				if( l.lambda_class ) {
					return find_type( l.lambda_class->name, 0 );
				}
				// The names its body uses and declares, found by copying it
				auto names = ast::name_collector( );
				{
					auto *saved = std::exchange( ast::collecting_names, &names );
					try {
						(void)l.function->body->clone( );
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
						                    not find_local( name ) and has_method( *sc, name );
						used.push_back( method ? std::string( "self" ) : name );
					}
					names.used = std::move( used );
				}
				auto captures = std::vector<lambda_capture>( );
				auto constants = std::vector<ASTNodeStatementConst const *>( );
				auto seen = std::set<std::string>( );
				for( auto const &name : names.used ) {
					if( not ctx or names.declared.contains( name ) or not seen.insert( name ).second ) {
						continue;
					}
					if( auto const *constant = dynamic_cast<ASTNodeStatementConst const *>( find_local( name ) ); constant ) {
						constants.push_back( constant );
						continue;
					}
					auto *ci = current_class( );
					bool const captured = is_me( name ) ? ci != nullptr or find_local( name ) != nullptr
					                                    : find_local( name ) != nullptr or
					                                        ( ci and find_member( *ci, name ) != nullptr );
					if( not captured ) {
						continue;
					}
					auto source = daw::make_unique<ASTNodeIdentifier>( name );
					source->line = l.line;
					source->file = l.file;
					auto const t = check_expr( *source, nullptr );
					fail_if( not t, std::format( "The lambda cannot capture {}, which has no value", name ) );
					auto decl = daw::make_unique<ASTNodeStatementFunctionParam>( name );
					decl->is_mutable = true;
					decl->checked_type = t;
					decl->line = l.line;
					decl->file = l.file;
					++captured_variables[source->declaration];
					captures.push_back( lambda_capture{ std::move( decl ), std::move( source ) } );
				}
				auto name = l.file == ast::SourceFile::Prelude ? std::format( "lambda at prelude line {}", l.line )
				            : ast::is_system( l.file )
				              ? std::format( "lambda at {} line {}", options->files->unit_of( l.file ).name, l.line )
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
				c->append_operator( daw::make_unique<ASTNodeStatementOperator>( clone_node( l.function ), 0U ) );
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
			[[nodiscard]] bool lambda_changes( class_info const &lc, ASTNodeStatementFunctionParam const *capture ) const {
				if( auto it = capture_changes.find( capture ); it != capture_changes.end( ) ) {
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
			[[nodiscard]] TypePtr function_object( std::string const &name, ASTNode const &where ) {
				if( auto it = function_objects.find( name ); it != function_objects.end( ) ) {
					return it->second;
				}
				// Its nodes are at the name's line, or the statement's when the name
				// has none, so that the debugger has a line for its calls
				auto const line = where.line != 0 ? where.line : impl::error_location.line;
				auto const file = where.line != 0 ? where.file
				                  : impl::error_location.file;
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
				auto call = daw::make_unique<ASTNodeExpressionFunctionCall>( name, std::move( args ) );
				locate_here( *call );
				auto ret = daw::make_unique<ASTNodeStatementReturn>( std::move( call ) );
				locate_here( *ret );
				f->body = daw::make_unique<ASTNodeBlock>( );
				f->body->append( std::move( ret ) );
				locate_here( *f );
				f->end_line = line;
				c->append_operator( daw::make_unique<ASTNodeStatementOperator>( std::move( f ), 0U ) );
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
			[[nodiscard]] bool is_function_name( std::string_view name ) const {
				return std::any_of( callables.begin( ), callables.end( ), [&]( callable const &c ) {
					return not c.is_operator and c.name == name and
					       not is_hidden( *c.function );
				} );
			}

			/// object( args ) as the method call object.()( args ), which takes the
			/// arguments
			[[nodiscard]] static ASTNodeExpressionPtr object_call( ASTNodeExpressionPtr object,
			                                                       daw::vector<ASTNodeExpressionPtr> &args,
			                                                       ASTNode const &where ) {
				auto result =
				  daw::make_unique<ASTNodeExpressionMethodCall>( std::move( object ), "()", std::move( args ) );
				args = daw::vector<ASTNodeExpressionPtr>( );
				result->line = where.line;
				result->file = where.file;
				return result;
			}

			[[nodiscard]] bool names_a_value( std::string const &name ) {
				if( find_local( name ) or find_global( name ) ) {
					return true;
				}
				auto *ci = current_class( );
				return ci and find_member( *ci, name ) != nullptr;
			}

			/// The OPERATOR [] of a class that obj[indices] calls
			[[nodiscard]] ASTNodeStatementFunctionUser *resolve_getter( class_info &ci,
			                                                            ASTNodeExpressionIndex &ix ) {
				auto args = std::vector<ASTNodeExpression *>( );
				for( auto &i : ix.indices ) {
					args.push_back( i.get( ) );
				}
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				for( auto *f : ci.getters ) {
					if( accepts_count( *f, args.size( ) ) ) {
						candidates.push_back( f );
					}
				}
				fail_if( candidates.empty( ),
				         std::format( "CLASS {} has no OPERATOR [] taking {} index{}", ci.decl->name,
				                      args.size( ), args.size( ) == 1 ? "" : "es" ) );
				auto *target =
				  resolve_among( ci.decl->name + ".[]", "OPERATOR", candidates, args, nullptr );
				check_access( target->access, ci,
				              std::format( "OPERATOR [] of {}", ci.decl->name ) );
				return target;
			}

			/// The OPERATOR []= that writes back what getter gives: the one that
			/// takes the same index types and a value of the element type.  Null
			/// when there is none
			[[nodiscard]] ASTNodeStatementFunctionUser const *
			find_setter( class_info &ci, ASTNodeStatementFunctionUser const &getter ) {
				auto types = std::vector<TypePtr>( );
				for( auto const &param : getter.params ) {
					types.push_back( param->checked_type );
				}
				types.push_back( getter.checked_result_type );
				for( auto *f : ci.setters ) {
					if( f->params.size( ) != types.size( ) ) {
						continue;
					}
					bool matches = true;
					for( std::size_t n = 0; n < types.size( ) and matches; ++n ) {
						matches = not f->params[n]->type or f->params[n]->checked_type == types[n];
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
			[[nodiscard]] static bool through_class_element( ASTNodeExpression const &e ) {
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return through_class_element( *b->expression );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e );
				    m ) {
					return through_class_element( *m->object );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
				    ix and not ix->created_element ) {
					return ix->getter or through_class_element( *ix->target );
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
					if( auto const *fe =
					      dynamic_cast<ASTNodeStatementLoopForEach const *>( id->declaration );
					    fe ) {
						return fe->getter or
						       ( fe->group_is_variable and through_class_element( *fe->group ) );
					}
				}
				return false;
			}

			/// Type[count] creates an array, otherwise array[index] is an element.
			/// with_args is set when the creation is followed by constructor
			/// arguments, Type[count]( args )
			TypePtr check_index( ASTNodeExpressionIndex &ix, bool with_args ) {
				{
					if( auto element = named_type( *ix.target ); element ) {
						if( ix.alignment ) {
							ix.requested_alignment = check_alignment( *ix.alignment, "Array alignment" );
						}
						for( auto &count : ix.indices ) {
							check_int64( *count, "The number of elements" );
						}
						if( auto *ci = class_of( prog.types.in_place( element ) ); ci and not with_args ) {
							ensure_members_for_construction( *ci );
							fail_if( not ci->has_default_constructor,
							         std::format( "{}[] needs constructor arguments, as CLASS {} has "
							                      "no constructor that takes no arguments",
							                      ci->decl->name, ci->decl->name ) );
							ensure_lifetime( *ci, true );
						}
						ix.created_element = element;
						if( dynamic_cast<ASTNodeExpressionTypeName const *>( ix.target.get( ) ) ) {
							// A generic class for types, which has the whole as its name
							ix.target = daw::make_unique<ASTNodeIdentifier>( element->display_name( ) );
						}
						return prog.types.get( element->display_name( ),
						                       static_cast<unsigned>( ix.indices.size( ) ) );
					}
				}
				fail_if( static_cast<bool>( ix.alignment ), "ALIGN can only follow a dynamic array creation" );
				auto t = check_expr( *ix.target, nullptr );
				if( auto *ci = t ? class_of( t ) : nullptr; ci ) {
					ix.getter = resolve_getter( *ci, ix );
					auto element = ix.getter->checked_result_type;
					fail_if( not element, std::format( "OPERATOR [] of CLASS {} needs a result",
					                                   ci->decl->name ) );
					ix.setter = find_setter( *ci, *ix.getter );
					return element;
				}
				if( t and is_vector( t ) ) {
					// A lane
					auto const lanes = get_type_info( t ).lanes;
					fail_if( ix.indices.size( ) != 1, std::format( "A {} takes 1 index, its lane", type_name( t ) ) );
					check_int64( *ix.indices[0], "A lane" );
					if( auto const k = constant_value( *ix.indices[0] ); k and std::holds_alternative<__int128>( *k ) ) {
						auto const lane = std::get<__int128>( *k );
						fail_if( lane < 0 or lane >= static_cast<__int128>( lanes ),
						         std::format( "Lane {} is out of range: a {} has lanes 0 to {}",
						                      static_cast<long long>( lane ), type_name( t ), lanes - 1U ) );
					}
					return lane_type( t );
				}
				if( t and is_fixed_array( t ) ) {
					// One index for each size, each checked when it is a constant
					auto const dims = t->extents.size( );
					fail_if( ix.indices.size( ) != dims,
					         std::format( "A {} takes {} index{}, one for each size", type_name( t ), dims,
					                      dims == 1 ? "" : "es" ) );
					for( std::size_t n = 0; n < dims; ++n ) {
						check_int64( *ix.indices[n], "An index" );
						if( auto const k = constant_extent( *ix.indices[n] ); k ) {
							fail_if( *k < 0 or *k >= t->extents[n],
							         std::format( "Index {} is out of range: {} of a {} goes from 0 to {}",
							                      static_cast<long long>( *k ),
							                      dims == 1 ? std::string( "the index" )
							                                : std::format( "index {}", n + 1 ),
							                      type_name( t ), t->extents[n] - 1 ) );
						}
					}
					return prog.types.element_of( t );
				}
				fail_if( not t or not is_array( t ),
				         std::format( "A {} cannot be indexed, as it is not an array and has no "
				                      "OPERATOR []",
				                      type_name( t ) ) );
				fail_if( ix.indices.size( ) != t->rank,
				         std::format( "A {} takes {} index{}", type_name( t ), t->rank,
				                      t->rank == 1 ? "" : "es, one for each dimension" ) );
				for( auto &index : ix.indices ) {
					check_int64( *index, "An index" );
				}
				auto element = prog.types.element_of( t );
				return element;
			}

			/// Whether callee( args ) is Type[count]( args ), which makes an array,
			/// rather than a call of an object
			[[nodiscard]] bool creates_array( ASTNodeExpressionCall const &c ) {
				auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( c.callee.get( ) );
				return ix and named_type( *ix->target );
			}

			/// Type[count]( args ): each element is made with args
			TypePtr check_array_call( ASTNodeExpressionCall &c ) {
				auto *ix = dynamic_cast<ASTNodeExpressionIndex *>( c.callee.get( ) );
				fail_if( not ix, "Only a FUNCTION, a type or an array creation can be called" );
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
				fail_if( args.size( ) > 1,
				         std::format( "{}() takes at most one argument", type_name( element ) ) );
				if( args.size( ) == 1 ) {
					auto const given = check_expr( *args[0], element );
					if( is_aggregate( element ) ) {
						// Each element is a copy of it
						fail_if( given != element, std::format( "Each element is a {}, not a {}", type_name( element ),
						                                        given ? type_name( given ) : "value that is not there" ) );
						fail_if( not type_copyable( element ),
						         std::format( "Each element is a copy, and a {} cannot be copied", type_name( element ) ) );
						c.copies = true;
						return t;
					}
					require_convertible( given, element, std::format( "{}()", type_name( element ) ) );
				}
				return t;
			}

			/// {element, element...}: the elements must have one type after
			/// widening.  A hint of an array type gives the element type
			TypePtr check_array_literal( ASTNodeExpressionArrayLiteral &a, TypePtr hint ) {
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
					fail_if( not c,
					         std::format( "The elements of an array literal must have one type "
					                      "after widening, not {} and {}",
					                      type_name( common ), type_name( t ) ) );
					common = c;
				};
				// Elements that are not literals decide the type literals take, and the
				// type of an empty array literal
				auto takes_type = []( ASTNodeExpression const &e ) {
					auto const *array = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( strip_brackets( &e ) );
					return is_untyped_literal( e ) or ( array and array->elements.empty( ) );
				};
				for( auto &e : a.elements ) {
					if( not takes_type( *e ) ) {
						merge( check_expr( *e, element_hint ) );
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
				                   kind == TypeKind::Char8 or kind == TypeKind::Byte or kind == TypeKind::Enum;
				if( plain and not a.elements.empty( ) and
				    std::all_of( a.elements.begin( ), a.elements.end( ),
				                 [&]( auto const &e ) { return constant_element( *e ); } ) ) {
					a.read_only = true;
					prog.borrowed_arrays.insert( result );
				}
				return result;
			}

			/// {{element, element...}, {element...}...} as a multidimensional array:
			/// a literal for each index of a dimension, all of the same size
			TypePtr check_shaped_literal( ASTNodeExpressionArrayLiteral &a, TypePtr t ) {
				auto const element = prog.types.element_of( t );
				auto const rank = static_cast<std::size_t>( t->rank );
				a.shape.assign( rank, 0 );
				auto seen = std::vector<bool>( rank, false );
				auto walk = [&]( auto const &self, ASTNodeExpressionArrayLiteral &part, std::size_t dimension ) -> void {
					auto const count = part.elements.size( );
					fail_if( seen[dimension] and a.shape[dimension] != count,
					         std::format( "Every row of a {} needs the same number of elements, not {} and {}.  An "
					                      "array of arrays can have rows of different sizes",
					                      type_name( t ), a.shape[dimension], count ) );
					seen[dimension] = true;
					a.shape[dimension] = count;
					for( auto &e : part.elements ) {
						if( dimension + 1 == rank ) {
							require_convertible( check_expr( *e, element ), element, "An element of the array literal" );
							continue;
						}
						auto *row = dynamic_cast<ASTNodeExpressionArrayLiteral *>( e.get( ) );
						fail_if( not row, std::format( "A literal of a {} needs {} levels of braces, such as {}", type_name( t ),
						                               rank, rank == 2 ? "{ { 1, 2 }, { 3, 4 } }" : "{ { { 1 }, { 2 } } }" ) );
						row->shape.clear( );
						row->read_only = false;
						row->checked_type = prog.types.get( t->identifier, static_cast<unsigned>( rank - dimension - 1 ) );
						self( self, *row, dimension + 1 );
					}
				};
				walk( walk, a, 0 );
				auto const leaves = a.leaves( );
				a.read_only = plain_element( element ) and not leaves.empty( ) and
				              std::all_of( leaves.begin( ), leaves.end( ),
				                           []( auto const *e ) { return constant_element( *e ); } );
				if( a.read_only ) {
					prog.borrowed_arrays.insert( t );
				}
				return t;
			}

			/// {element, element...} as a fixed array: one element for each, in
			/// order with the last index changing fastest, each converted to the
			/// element type
			TypePtr check_fixed_literal( ASTNodeExpressionArrayLiteral &a, TypePtr t ) {
				auto const element = prog.types.element_of( t );
				auto const count = fixed_count( t );
				fail_if( std::cmp_not_equal( a.elements.size( ), count ),
				         std::format( "A {} needs {} element{}, but the array literal has {}", type_name( t ),
				                      count, count == 1 ? "" : "s", a.elements.size( ) ) );
				for( auto &e : a.elements ) {
					require_convertible( check_expr( *e, element ), element,
					                     "An element of the array literal" );
				}
				auto const kind = get_type_info( element ).kind;
				bool const plain = is_numeric( element ) or kind == TypeKind::Boolean or
				                   kind == TypeKind::Char8 or kind == TypeKind::Byte or kind == TypeKind::Enum;
				a.read_only = plain and std::all_of( a.elements.begin( ), a.elements.end( ),
				                                     [&]( auto const &e ) { return constant_element( *e ); } );
				return t;
			}

			// ************************************************************
			// Compile-time evaluation
			// ************************************************************
			/// The value of arithmetic on integer literals, or nothing when a step of
			/// it divides by zero or does not fit its type
			[[nodiscard]] static std::optional<__int128> literal_value( ASTNodeExpression const &e ) {
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return literal_value( *b->expression );
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( not op ) {
					auto const c = constant_value( e );
					auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
					return v ? std::optional( *v ) : std::nullopt;
				}
				auto const left = op->left ? literal_value( *op->left ) : std::optional<__int128>( 0 );
				auto const right = literal_value( *op->right );
				if( not left or not right or not e.checked_type or not is_integer( e.checked_type ) ) {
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
					if( *right == 0 or __builtin_sub_overflow( __int128{ 0 }, *left, &result ) or
					    not integer_fits( result, e.checked_type ) ) {
						return std::nullopt;
					}
					result = op->identifier == "/" ? result : 0;
				} else {
					result = op->identifier == "/" ? *left / *right : *left % *right;
				}
				return too_big or not integer_fits( result, e.checked_type ) ? std::nullopt : std::optional( result );
			}

			/// Whether an untyped literal has a value: arithmetic on integers can
			/// divide by zero or not fit, which running it while compiling reports
			[[nodiscard]] static bool literal_has_value( ASTNodeExpression const &e ) {
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return literal_has_value( *b->expression );
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( not op or ( not op->left and not dynamic_cast<ASTNodeExpressionOperatorCall const *>( op->right.get( ) ) ) ) {
					// A literal, or a negative one, was checked to fit
					return true;
				}
				if( e.checked_type and is_integer( e.checked_type ) ) {
					return literal_value( e ).has_value( );
				}
				return ( not op->left or literal_has_value( *op->left ) ) and literal_has_value( *op->right );
			}

			/// Whether a CONST's value is a constant already, so it is not worked out
			/// while compiling: a literal, a CONST of one, or AS of one
			[[nodiscard]] bool plain_constant( ASTNodeExpression const &e ) const {
				if( is_untyped_literal( e ) ) {
					return literal_has_value( e );
				}
				if( dynamic_cast<ASTNodeExpressionValue const *>( &e ) or
				    constant_value( e ) or constant_condition( e ) ) {
					return true;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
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
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( &e ); cv ) {
					return plain_constant( *cv->expression );
				}
				if( operand ) {
					return plain_constant( *operand );
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					return plain_constant( *r->value );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c and plain_constant( value_of( c ) );
				}
				return false;
			}

			/// Whether a value is an array literal whose elements are constants
			[[nodiscard]] static bool constant_array_literal( ASTNodeExpression const &e ) {
				auto const *literal = &e;
				while( true ) {
					if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( literal ); b ) {
						literal = b->expression.get( );
					} else if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( literal ); cv ) {
						literal = cv->expression.get( );
					} else {
						break;
					}
				}
				auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( literal );
				if( not a ) {
					return false;
				}
				auto const leaves = a->leaves( );
				return std::all_of( leaves.begin( ), leaves.end( ),
				                    []( auto const *element ) { return constant_element( *element ); } );
			}

			/// The classes that cannot be part of an evaluation now, as their members
			/// are being checked
			void find_incomplete( ) {
				prog.incomplete.clear( );
				for( auto &[t, ci] : prog.classes ) {
					if( not is_complete( ci ) ) {
						prog.incomplete.insert( t );
					}
				}
			}

			/// What code generation needs of the program so far, so that what has
			/// been checked can run: every class complete, and the analyses of the
			/// functions checked.  They run again, on the whole program, at the end
			void prepare_evaluation( ) {
				// Nothing to do when no function or class has been checked since
				auto const state = preparation_state( );
				if( state == prepared_for ) {
					// Only an evaluation's own list of these is gone
					find_incomplete( );
					return;
				}
				auto *saved = std::exchange( ctx, nullptr );
				auto complete = [&]( TypePtr t ) {
					return not prog.incomplete.contains( t );
				};
				// Checking functions can make more copies of generic classes, which
				// need the same
				for( auto known = std::size_t{ 0 }; known != prog.classes.size( ); ) {
					known = prog.classes.size( );
					find_incomplete( );
					for( auto &[t, ci] : prog.classes ) {
						if( complete( t ) ) {
							ensure_members( ci );
						}
					}
					find_string_functions( );
					for( auto &[t, ci] : prog.classes ) {
						for( auto *f : class_functions( ci ) ) {
							if( complete( t ) and not ci.decl->generic and not f->is_generic( ) ) {
								ensure_checked( *f );
							}
						}
					}
				}
				// Checking functions can also have worked out something else, which
				// ends with none
				find_incomplete( );
				for( auto &[t, ci] : prog.classes ) {
					if( complete( t ) ) {
						(void)compute_needs_destroy( ci );
					}
				}
				for( auto &[t, ci] : prog.classes ) {
					if( complete( t ) ) {
						(void)compute_copyable( ci );
					}
				}
				check_all_invariants( );
				analyse_throws( );
				analyse_changes( );
				restrict_lambda_copies( );
				validate_contracts( );
				analyse_moves( );
				mark_all_changed_elements( );
				ctx = saved;
				prepared_for = preparation_state( );
			}

			/// What prepare_evaluation depends on: how many functions are checked, how
			/// many classes there are, and how many have their members
			[[nodiscard]] std::array<std::size_t, 3> preparation_state( ) const {
				auto complete = std::size_t{ 0 };
				for( auto const &[ci, st] : member_states ) {
					complete += st == CheckState::Done ? 1U : 0U;
				}
				return { prog.functions.size( ), prog.classes.size( ), complete };
			}
			std::array<std::size_t, 3> prepared_for{ };

			/// What makes a CONST's value its constant, once worked out: a String's
			/// literal, or an array's read-only data
			void finish_constant( ASTNodeStatementConst *p, TypePtr t, bool evaluated ) {
				// A String constant is a literal, which is made where it is used.  One
				// built from others becomes the literal of its text
				if( t == prog.string_type and
				    not dynamic_cast<ASTNodeExpressionValueString const *>( p->value.get( ) ) ) {
					fail_if( not constant_text( *p->value ),
					         std::format( "CONST {} needs text the compiler can work out: literals, other "
					                      "String CONSTs, and + of them",
					                      p->name ) );
					auto text = daw::make_unique<ASTNodeExpressionValueString>( *constant_text( *p->value ) );
					text->escaped = false;
					text->line = p->line;
					text->file = p->file;
					(void)check_expr( *text, nullptr );
					p->value = std::move( text );
				}
				if( evaluated and ( is_array( t ) or is_fixed_array( t ) ) and
				    not plain_element( prog.types.element_of( t ) ) ) {
					// Strings or objects, which are not read-only data: the array is
					// made where it is used
					fail_if( is_fixed_array( t ),
					         std::format( "CONST {} cannot be a fixed array of {} yet", p->name,
					                      type_name( prog.types.element_of( t ) ) ) );
				} else if( is_array( t ) or is_fixed_array( t ) ) {
					t = check_constant_array( *p, t );
				}
				fail_if( ( is_aggregate( t ) or is_class( t ) ) and not is_fixed_array( t ) and not evaluated and
				           not dynamic_cast<ASTNodeExpressionValueString const *>( p->value.get( ) ),
				         "Class constants are not supported yet" );
			}

			/// Whether CONSTs to work out wait, as the classes are not complete
			bool defer_evaluation = false;

			/// A CONST to work out: when its value is needed, or with the others at
			/// the end.  The function it is in, and where, are for its errors
			struct pending_constant {
				ASTNodeStatementConst *c;
				TypePtr t;
				ASTNodeStatementFunctionUser const *function;
				impl::source_location where;
			};
			std::vector<pending_constant> pending_constants{ };
			/// The checker running, for value_of
			inline static checker *active = nullptr;

			/// A CONST's value, worked out first if it is waiting to be
			[[nodiscard]] static ASTNodeExpression const &value_of( ASTNodeStatementConst const *c ) {
				if( active ) {
					active->force( *c );
				}
				return *c->value;
			}

			void force( ASTNodeStatementConst const &c ) {
				if( defer_evaluation ) {
					return;
				}
				auto it = std::find_if( pending_constants.begin( ), pending_constants.end( ),
				                        [&]( pending_constant const &p ) { return p.c == &c; } );
				if( it == pending_constants.end( ) ) {
					return;
				}
				auto const p = *it;
				pending_constants.erase( it );
				evaluate_pending( { p } );
			}

			/// Works out CONSTs, all at once, and makes their values literals
			void evaluate_pending( std::vector<pending_constant> const &constants ) {
				if( constants.empty( ) ) {
					return;
				}
				prepare_evaluation( );
				auto expressions = std::vector<ASTNode const *>( );
				for( auto const &p : constants ) {
					expressions.push_back( p.c->value.get( ) );
				}
				auto const results = options->evaluate( prog, expressions );
				prog.incomplete.clear( );
				for( std::size_t n = 0; n < constants.size( ); ++n ) {
					auto const &p = constants[n];
					// In the CONST's function, at the CONST
					auto *const saved_ctx = ctx;
					auto saved_context = function_context{ };
					if( p.function and ( not ctx or ctx->function != p.function ) ) {
						saved_context.function = const_cast<ASTNodeStatementFunctionUser *>( p.function );
						ctx = &saved_context;
					}
					auto const here = impl::location_scope( p.where.line, p.where.file );
					daw_fail_if( n >= results.size( ), "Unexpected missing evaluation" );
					auto const what = std::format( "CONST {}", p.c->name );
					auto value = decode_evaluation( results[n], *p.c->value, p.t, what, false );
					p.c->value = std::move( *value );
					(void)check_expr( *p.c->value, p.t );
					finish_constant( p.c, p.c->value->checked_type, true );
					ctx = saved_ctx;
				}
			}

			/// The variable a checked expression uses, if any: what has no value
			/// while compiling.  Constants and functions do
			[[nodiscard]] std::string variable_used( ASTNodeExpression const &e ) {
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
					auto const *decl = names.declared.contains( name ) ? nullptr : find_local( name );
					if( decl and not dynamic_cast<ASTNodeStatementConst const *>( decl ) ) {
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
			[[nodiscard]] std::optional<ASTNodeExpressionPtr> evaluate_value( ASTNodeExpression const &e, TypePtr t,
			                                                                  std::string const &what, bool may_not ) {
				if( not evaluable( e, t, what, may_not ) ) {
					return std::nullopt;
				}
				prepare_evaluation( );
				auto const results = options->evaluate( prog, { &e } );
				prog.incomplete.clear( );
				daw_fail_if( results.empty( ), "Unexpected missing evaluation" );
				return decode_evaluation( results.front( ), e, t, what, may_not );
			}

			/// Whether an expression can be worked out while compiling as far as
			/// can be told without running it.  When not, it is an error, or with
			/// may_not, false
			[[nodiscard]] bool evaluable( ASTNodeExpression const &e, TypePtr t, std::string const &what, bool may_not ) {
				if( auto const name = variable_used( e ); not name.empty( ) ) {
					fail_if( not may_not, std::format( "{} is worked out while compiling, so it cannot use {}, which is a "
					                                   "variable.  It can use constants and call functions",
					                                   what, name ) );
					return false;
				}
				if( auto const why = not_constant_type( t ); not why.empty( ) ) {
					fail_if( not may_not, std::format( "{} cannot be worked out while compiling, as its value is a {}: {}",
					                                   what, type_name( t ), why ) );
					return false;
				}
				fail_if( not options or not options->evaluate,
				         std::format( "{} cannot be worked out while compiling here", what ) );
				return true;
			}

			/// The literal of what an evaluation gives, or why not as for
			/// evaluate_value
			[[nodiscard]] std::optional<ASTNodeExpressionPtr> decode_evaluation( evaluation const &result,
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
				         std::format( "{} cannot be worked out while compiling: {}", what, result.error ) );
				auto at = std::size_t{ 0 };
				auto value = decode_constant( result.data, at, t, e );
				fail_if( at != result.data.size( ), "Unexpected end of an evaluation" );
				return value;
			}

			/// std.compile_error's message, as an error.  In a function made for a
			/// CONST parameter's value, it is at the call that made it, and in turn
			/// at the program's own call when that is in the prelude
			[[noreturn]] void compile_error( std::string const &message ) {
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

			// ************************************************************
			// CONST parameters
			// ************************************************************
			/// For a function made for CONST parameters' values: the call that made
			/// it, and the function that call is in
			std::map<ASTNodeStatementFunctionUser const *,
			         std::pair<impl::source_location, ASTNodeStatementFunctionUser const *>>
			  specialized_at{ };
			std::map<std::string, ASTNodeStatementFunctionUser *> specializations{ };

			/// A literal of a constant argument, which can be a CONST's value in
			/// another function, or empty when the argument is not a constant
			[[nodiscard]] std::optional<ASTNodeExpressionPtr> constant_argument( ASTNodeExpression const &e, TypePtr t ) {
				auto locate = [&]( auto node ) {
					node->line = e.line;
					node->file = e.file;
					return ASTNodeExpressionPtr( std::move( node ) );
				};
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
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
				auto const number = kind == TypeKind::SignedInteger or kind == TypeKind::UnsignedInteger ? constant_value( e )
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
				if( auto const *f = dynamic_cast<ASTNodeExpressionValueFloat const *>( &e ); f and is_float( t ) ) {
					return locate( daw::make_unique<ASTNodeExpressionConvert>(
					  locate( daw::make_unique<ASTNodeExpressionValueFloat>( f->value ) ),
					  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U ) ) );
				}
				// A CONST worked out while compiling, or of a literal: its value
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration ); c ) {
						auto const *value = &value_of( c );
						if( dynamic_cast<ASTNodeExpressionConstantObject const *>( value ) or
						    dynamic_cast<ASTNodeExpressionArrayLiteral const *>( value ) or
						    dynamic_cast<ASTNodeExpressionValueFloat const *>( value ) ) {
							if( c->value->checked_type == t ) {
								return clone_node( c->value );
							}
							return std::nullopt;
						}
						return constant_argument( *c->value, t );
					}
				}
				// Anything else that uses no variables is worked out, when it can be
				if( dynamic_cast<ASTNodeIdentifier const *>( &e ) or not variable_used( e ).empty( ) or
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
			[[nodiscard]] static ASTNodeExpressionPtr typed_number( ASTNodeExpressionPtr literal, TypePtr t ) {
				auto const line = literal->line;
				auto const file = literal->file;
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( std::move( literal ) );
				auto result = daw::make_unique<ASTNodeExpressionFunctionCall>( t->identifier, std::move( args ) );
				result->line = line;
				result->file = file;
				return result;
			}

			/// What a checked x AS Type or Type( x ) of a built in number type
			/// converts, or null when e is neither
			[[nodiscard]] static ASTNodeExpression const *converted_number( ASTNodeExpression const &e ) {
				if( not e.checked_type or not is_numeric( e.checked_type ) ) {
					return nullptr;
				}
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( &e ); cv ) {
					return cv->expression.get( );
				}
				auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				if( call and not call->target and not call->object_call and call->params.size( ) == 1 and
				    call->identifier == e.checked_type->identifier ) {
					return call->params[0].get( );
				}
				return nullptr;
			}

			/// A call of a function with CONST parameters, whose arguments for them
			/// are constants, calls a version made for those values, where the
			/// parameters are CONSTs.  The function itself is for other calls
			[[nodiscard]] ASTNodeStatementFunctionUser *specialize( ASTNodeStatementFunctionUser &f,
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
				auto cloned = f.clone( );
				auto *typed = dynamic_cast<ASTNodeStatementFunctionUser *>( cloned.get( ) );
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
						auto c = daw::make_unique<ASTNodeStatementConst>( p.name, std::move( value ) );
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
				specialized_at[result] = { impl::error_location, ctx ? ctx->function : nullptr };
				// A member function is only found through its class
				if( not f.owner ) {
					callables.push_back( callable{ f.name, is_operator( f ), result } );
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
			[[nodiscard]] std::string not_constant_type( TypePtr t ) {
				auto seen = std::set<TypePtr>( );
				return not_constant_type( t, seen );
			}

			[[nodiscard]] std::string not_constant_type( TypePtr t, std::set<TypePtr> &seen ) {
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
						return "a lambda cannot be a constant";
					}
					if( ci.decl->layout == ClassLayout::Union ) {
						return std::format( "CLASS {} is LAYOUT UNION, which cannot be a constant", type_name( t ) );
					}
					if( ci.decl->generic ) {
						ensure_signed( ci );
						ensure_members_for_construction( ci );
					}
					if( ci.destructor or ci.copy_constructor ) {
						return std::format( "CLASS {} has a destructor or copy constructor", type_name( t ) );
					}
					for( auto const *m : ci.members ) {
						if( auto why = not_constant_type( m->checked_type, seen ); not why.empty( ) ) {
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

			[[nodiscard]] static ASTNodeExpressionPtr unsigned_literal( daw::uint128_t v, ASTNode const &where ) {
				auto literal = v <= std::numeric_limits<std::uint64_t>::max( )
				                 ? ASTNodeExpressionPtr( daw::make_unique<ASTNodeExpressionValueUInt64>( static_cast<std::uint64_t>( v ) ) )
				                 : ASTNodeExpressionPtr( daw::make_unique<ASTNodeExpressionValueUInt128>( v ) );
				literal->line = where.line;
				literal->file = where.file;
				return literal;
			}

			/// An integer literal of a value.  A negative one is - applied to its
			/// magnitude, as the program writes it
			[[nodiscard]] static ASTNodeExpressionPtr integer_literal( __int128 v, ASTNode const &where ) {
				auto literal = unsigned_literal( v < 0 ? daw::uint128_t{ 0 } - static_cast<daw::uint128_t>( v )
				                                       : static_cast<daw::uint128_t>( v ),
				                                 where );
				if( v >= 0 ) {
					return literal;
				}
				auto negative = ASTNodeExpressionPtr( daw::make_unique<ASTNodeExpressionOperatorCall>( "-", 0U, std::move( literal ) ) );
				negative->line = where.line;
				negative->file = where.file;
				return negative;
			}

			/// A literal of a value an evaluation gives: a token, then its bytes.
			/// i and u are 64 bit integers, I and U 128 bit ones as their low then
			/// high halves, f a double, t a length and that many units, and [ a count
			/// and that many values
			[[nodiscard]] ASTNodeExpressionPtr decode_constant( std::string const &data, std::size_t &at, TypePtr t,
			                                                    ASTNode const &where ) {
				auto read = [&]( auto &into ) {
					fail_if( at + sizeof( into ) > data.size( ), "Unexpected end of an evaluation" );
					std::memcpy( &into, data.data( ) + at, sizeof( into ) );
					at += sizeof( into );
				};
				auto token = [&]( char expected ) {
					fail_if( at >= data.size( ) or data[at] != expected, "Unexpected value from an evaluation" );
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
					return enum_literal( t, lane_is_signed( t ) ? __int128{ static_cast<std::int64_t>( v ) } : __int128{ v },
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
						return locate( daw::make_unique<ASTNodeExpressionValueBoolean>( v != 0 ) );
					}
					// v AS UInt8 AS Byte, and v AS Char8 or CodePoint
					auto literal = locate( daw::make_unique<ASTNodeExpressionValueUInt64>( v ) );
					auto via = info.kind == TypeKind::Byte
					             ? ASTNodeExpressionPtr( locate( daw::make_unique<ASTNodeExpressionConvert>(
					                 std::move( literal ), daw::make_unique<ASTNodeExpressionTypeName>( "UInt8", 0U ) ) ) )
					             : ASTNodeExpressionPtr( std::move( literal ) );
					return locate( daw::make_unique<ASTNodeExpressionConvert>(
					  std::move( via ), daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U ) ) );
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
					         "A CONST worked out while compiling cannot be a multidimensional array yet" );
					token( '[' );
					auto count = std::uint64_t{ };
					read( count );
					auto const element = prog.types.element_of( t );
					auto elements = daw::vector<ASTNodeExpressionPtr>( );
					for( std::uint64_t n = 0; n < count; ++n ) {
						elements.push_back( decode_constant( data, at, element, where ) );
					}
					return locate( daw::make_unique<ASTNodeExpressionArrayLiteral>( std::move( elements ) ) );
				}
				case TypeKind::Class:
					if( t != prog.string_type ) {
						token( 'o' );
						auto values = daw::vector<ASTNodeExpressionPtr>( );
						auto const &ci = prog.classes.at( t );
						for( auto const *m : ci.members ) {
							if( ci.is_boxed ) {
								// Whether there is a value comes first
								auto const full = decode_constant( data, at, prog.types.get( "Boolean" ), where );
								auto const *present = dynamic_cast<ASTNodeExpressionValueBoolean const *>( full.get( ) );
								daw_fail_if( not present, "Unexpected value of __Boxed" );
								if( not present->value ) {
									break;
								}
							} else if( m == ci.maybe ) {
								auto const *present = dynamic_cast<ASTNodeExpressionValueBoolean const *>( values[0].get( ) );
								daw_fail_if( not present, "Unexpected value of __Maybe" );
								if( not present->value ) {
									// There is no value, so it is left out
									break;
								}
							}
							values.push_back( decode_constant( data, at, m->checked_type, where ) );
						}
						return locate( daw::make_unique<ASTNodeExpressionConstantObject>( t->identifier, std::move( values ) ) );
					}
					{
						token( 't' );
						auto size = std::uint64_t{ };
						read( size );
						fail_if( at + size > data.size( ), "Unexpected end of an evaluation" );
						auto text = locate( daw::make_unique<ASTNodeExpressionValueString>(
						  daw::string_view( data.data( ) + at, static_cast<std::size_t>( size ) ) ) );
						text->escaped = false;
						at += static_cast<std::size_t>( size );
						return text;
					}
				case TypeKind::Handle:
				case TypeKind::Any:
				case TypeKind::Vector:
					break;
				}
				fail( std::format( "A CONST worked out while compiling cannot be a {} yet", type_name( t ) ) );
			}

			/// CONST name = {...}: a fixed array, Type[const n], whose elements are
			/// constants.  {...} AS Type[] gives the element type
			TypePtr check_constant_array( ASTNodeStatementConst &c, TypePtr t ) {
				// The literal, without brackets or an AS that gives its type
				auto *literal = c.value.get( );
				while( true ) {
					if( auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( literal ); b ) {
						literal = b->expression.get( );
					} else if( auto *cv = dynamic_cast<ASTNodeExpressionConvert *>( literal );
					           cv and dynamic_cast<ASTNodeExpressionArrayLiteral *>( cv->expression.get( ) ) ) {
						literal = cv->expression.get( );
					} else {
						break;
					}
				}
				auto *a = dynamic_cast<ASTNodeExpressionArrayLiteral *>( literal );
				fail_if( not a, std::format( "CONST {} needs an array literal, such as {{ 1, 2, 3 }}", c.name ) );
				auto const element = prog.types.element_of( t );
				bool const plain = plain_element( element );
				auto const leaves = a->leaves( );
				fail_if( not plain or not std::all_of( leaves.begin( ), leaves.end( ),
				                                       []( auto const *e ) { return constant_element( *e ); } ),
				         std::format( "CONST {} needs elements the compiler can work out: numbers, Booleans, "
				                      "Char8s or Bytes, as literals or CONSTs",
				                      c.name ) );
				// Its size can never change, so the size is part of its type
				auto sizes = std::vector<std::int64_t>( a->shape.begin( ), a->shape.end( ) );
				if( sizes.empty( ) ) {
					sizes.push_back( static_cast<std::int64_t>( a->elements.size( ) ) );
				}
				fail_if( sizes.size( ) > 1 and leaves.empty( ),
				         std::format( "CONST {} needs at least one element", c.name ) );
				auto const fixed = is_fixed_array( t ) ? t : prog.types.get_fixed( element->identifier, sizes );
				a->checked_type = fixed;
				a->read_only = true;
				for( auto *e = c.value.get( ); e != a; ) {
					e->checked_type = fixed;
					if( auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( e ); b ) {
						e = b->expression.get( );
					} else {
						e = dynamic_cast<ASTNodeExpressionConvert *>( e )->expression.get( );
					}
				}
				return fixed;
			}

			/// Whether an array CONST of the type can be read-only data: numbers,
			/// Booleans, Char8s and Bytes
			[[nodiscard]] static bool plain_element( TypePtr element ) {
				auto const kind = get_type_info( element ).kind;
				return is_numeric( element ) or kind == TypeKind::Boolean or kind == TypeKind::Char8 or
				       kind == TypeKind::Byte or kind == TypeKind::Enum;
			}

			/// Whether an array literal's element is a constant: a literal, or a
			/// CONST of one
			[[nodiscard]] static bool constant_element( ASTNodeExpression const &e ) {
				if( is_untyped_literal( e ) or dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e ) or
				    dynamic_cast<ASTNodeExpressionValueEnum const *>( &e ) ) {
					return true;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_element( *b->expression );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c and constant_element( value_of( c ) );
				}
				return false;
			}

			/// obj[indices] = value for a class calls its OPERATOR []=.  Null when
			/// the target is not an element of a class
			TypePtr check_element_assignment( ASTNodeExpressionOperatorBuiltinAssignment &a ) {
				auto *left = a.left.get( );
				while( auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( left ) ) {
					left = b->expression.get( );
				}
				auto *ix = dynamic_cast<ASTNodeExpressionIndex *>( left );
				if( not ix ) {
					return nullptr;
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( ix->target.get( ) );
				    id and not names_a_value( id->identifier_name ) and
				    find_type( id->identifier_name, 0 ) ) {
					// Type[count], which is not assignable
					return nullptr;
				}
				auto t = check_expr( *ix->target, nullptr );
				auto *ci = t ? class_of( t ) : nullptr;
				if( not ci ) {
					return nullptr;
				}
				auto args = std::vector<ASTNodeExpression *>( );
				for( auto &i : ix->indices ) {
					args.push_back( i.get( ) );
				}
				args.push_back( a.right.get( ) );
				auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
				for( auto *f : ci->setters ) {
					if( accepts_count( *f, args.size( ) ) ) {
						candidates.push_back( f );
					}
				}
				fail_if( candidates.empty( ),
				         std::format( "CLASS {} has no OPERATOR []= taking {} index{} and a value, "
				                      "so its elements cannot be assigned",
				                      ci->decl->name, ix->indices.size( ),
				                      ix->indices.size( ) == 1 ? "" : "es" ) );
				auto *setter =
				  resolve_among( ci->decl->name + ".[]=", "OPERATOR", candidates, args, nullptr );
				check_access( setter->access, *ci, std::format( "OPERATOR []= of {}", ci->decl->name ) );
				auto const *root = lvalue_root( *ix->target );
				fail_if( not root, "Only a variable, or a member or element of one, can be "
				                   "assigned to" );
				ix->setter = setter;
				ix->assigned = true;
				auto element = setter->params.back( )->checked_type;
				for( auto *l = a.left.get( ); l; ) {
					l->checked_type = element;
					auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( l );
					l = b ? b->expression.get( ) : nullptr;
				}
				return element;
			}

			/// Whether a constructor can be called with one argument of type from,
			/// for AS.  generic is set when its parameter has no type
			[[nodiscard]] bool converts_from( ASTNodeStatementFunctionUser const &f,
			                                         TypePtr from, bool literal, bool generic ) {
				if( not accepts_count( f, 1 ) or f.params[0]->is_mutable or missing_names.contains( &f ) ) {
					return false;
				}
				auto const &param = *f.params[0];
				if( not param.type ) {
					return generic;
				}
				return not generic and ( implicitly_convertible( from, param.checked_type ) or
				                         ( literal and is_numeric( param.checked_type ) ) );
			}

			/// value AS Type, for a conversion that is not built in: the value's
			/// OPERATOR AS Type, or else a constructor of Type that takes the
			/// value.  A constructor with an untyped parameter is used only when
			/// nothing else converts
			TypePtr check_conversion( ASTNodeExpressionConvert &c, TypePtr from, TypePtr to ) {
				auto const describe =
				  std::format( "conversion from {} to {}", type_name( from ), type_name( to ) );
				if( auto *source = class_of( from ); source ) {
					for( auto *f : source->conversions ) {
						if( f->checked_result_type == to ) {
							check_access( f->access, *source,
							              std::format( "OPERATOR AS {} of {}", type_name( to ),
							                           source->decl->name ) );
							ensure_checked( *f );
							c.target = f;
						}
					}
				}
				auto *target = class_of( to );
				bool const literal = is_untyped_literal( *c.expression );
				auto typed = std::vector<ASTNodeStatementFunctionUser *>( );
				auto generic = std::vector<ASTNodeStatementFunctionUser *>( );
				if( target ) {
					for( auto *f : target->constructors ) {
						if( not f->type_params.empty( ) ) {
							auto why = std::string( );
							auto *bound = candidate( *f, { c.expression.get( ) }, daw::vector<ast::TypeArgument>( ), why );
							// One for any T that its WHERE does not allow this T for is not a
							// conversion from it.  When only a part of the type is worked out,
							// what the WHERE needs is the reason to give
							bool const other_types = bound and bound->where and not bound->params.empty( ) and
							                         bound->params[0]->deduced == ast::Deduced::Whole and
							                         not unmet_where( *bound, { from } ).empty( );
							if( bound and not other_types and not bound->params[0]->is_mutable ) {
								generic.push_back( bound );
							}
						} else if( converts_from( *f, from, literal, false ) ) {
							typed.push_back( f );
						} else if( converts_from( *f, from, literal, true ) ) {
							generic.push_back( f );
						}
					}
				}
				fail_if( c.target and not typed.empty( ),
				         std::format( "For the {}, CLASS {} has OPERATOR AS {} and CLASS {} has a "
				                      "constructor taking a {}.  Declare it once",
				                      describe, type_name( from ), type_name( to ), type_name( to ),
				                      type_name( from ) ) );
				if( c.target ) {
					return to;
				}
				auto const &candidates = typed.empty( ) ? generic : typed;
				if( candidates.empty( ) ) {
					auto how = std::vector<std::string>( );
					if( class_of( from ) ) {
						how.push_back(
						  std::format( "OPERATOR AS {} in CLASS {}", type_name( to ), type_name( from ) ) );
					}
					if( target ) {
						how.push_back( std::format( "a constructor {}( value AS {} )", type_name( to ),
						                            type_name( from ) ) );
					}
					fail_if( how.empty( ), std::format( "There is no {}.  Write a FUNCTION for it",
					                                    describe ) );
					fail( std::format( "There is no {}.  Declare {}", describe,
					                   how.size( ) == 1 ? how[0] : how[0] + ", or " + how[1] ) );
				}
				ensure_members_for_construction( *target );
				c.constructor = resolve_among( target->decl->name, "constructor", candidates,
				                               { c.expression.get( ) }, nullptr );
				check_access( c.constructor->access, *target,
				              std::format( "This constructor of {}", target->decl->name ) );
				return to;
			}

			struct array_method_info {
				std::string_view name;
				ArrayMethod method;
				std::size_t min_args;
				std::size_t max_args;
			};

			static constexpr array_method_info array_methods[] = {
			  { "size", ArrayMethod::Size, 0, 1 },
			  { "is_empty", ArrayMethod::IsEmpty, 0, 0 },
			  { "rank", ArrayMethod::Rank, 0, 0 },
			  { "append", ArrayMethod::Append, 1, 1 },
			  { "append_all", ArrayMethod::AppendAll, 1, 1 },
			  { "insert", ArrayMethod::Insert, 2, 2 },
			  { "remove", ArrayMethod::Remove, 1, 2 },
			  { "pop", ArrayMethod::Pop, 0, 0 },
			  { "resize", ArrayMethod::Resize, 1, std::numeric_limits<std::size_t>::max( ) },
			  { "clear", ArrayMethod::Clear, 0, 0 },
			  { "reserve", ArrayMethod::Reserve, 1, 1 },
			  { "fill", ArrayMethod::Fill, 1, 1 },
			  { "reverse", ArrayMethod::Reverse, 0, 0 },
			  { "slice", ArrayMethod::Slice, 1, 2 } };

			/// Whether only one dimensional arrays have the method
			[[nodiscard]] static bool one_dimensional( ArrayMethod m ) {
				switch( m ) {
				case ArrayMethod::Append:
				case ArrayMethod::AppendAll:
				case ArrayMethod::Insert:
				case ArrayMethod::Remove:
				case ArrayMethod::Pop:
				case ArrayMethod::Reserve:
				case ArrayMethod::Reverse:
				case ArrayMethod::Slice:
					return true;
				case ArrayMethod::None:
				case ArrayMethod::Size:
				case ArrayMethod::IsEmpty:
				case ArrayMethod::Rank:
				case ArrayMethod::Resize:
				case ArrayMethod::Clear:
				case ArrayMethod::Fill:
					return false;
				}
				return false;
			}

			/// The methods a fixed array has: none that change its size
			void check_fixed_method( ASTNodeExpressionMethodCall const &m, TypePtr t ) {
				auto const dims = t->extents.size( );
				switch( m.array_method ) {
				case ArrayMethod::Size:
					if( m.params.size( ) == 1 ) {
						if( auto const k = constant_extent( *m.params[0] ); k ) {
							fail_if( *k < 0 or *k >= static_cast<__int128>( dims ),
							         std::format( "size( {} ) is out of range: a {} has dimensions 0 to {}",
							                      static_cast<long long>( *k ), type_name( t ), dims - 1 ) );
						}
					}
					return;
				case ArrayMethod::IsEmpty:
				case ArrayMethod::Rank:
				case ArrayMethod::Fill:
					return;
				case ArrayMethod::Reverse:
				case ArrayMethod::Slice:
					fail_if( dims != 1, std::format( "{}( ) needs a one dimensional array, not a {}",
					                                 m.method, type_name( t ) ) );
					return;
				case ArrayMethod::Append:
				case ArrayMethod::AppendAll:
				case ArrayMethod::Insert:
				case ArrayMethod::Remove:
				case ArrayMethod::Pop:
				case ArrayMethod::Resize:
				case ArrayMethod::Clear:
				case ArrayMethod::Reserve:
					fail( std::format( "{}( ) changes the size of an array, and a {} has a fixed size; "
					                   "use an array whose size can change, {}",
					                   m.method, type_name( t ), type_name( prog.types.dynamic_of( t ) ) ) );
				case ArrayMethod::None:
					break;
				}
			}

			/// The methods of arrays that are functions of the prelude, which are
			/// called with the array and the arguments
			static constexpr std::string_view prelude_array_methods[] = { "find", "contains", "find_any", "matches_at",
			                                                              "sort", "unstable_sort" };

			[[nodiscard]] static bool is_prelude_array_method( std::string_view name ) {
				return std::find( std::begin( prelude_array_methods ), std::end( prelude_array_methods ), name ) !=
				       std::end( prelude_array_methods );
			}

			/// What a predicate of the prelude says about types
			[[nodiscard]] bool prelude_predicate( std::string_view name, std::initializer_list<TypePtr> types ) {
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				for( auto const t : types ) {
					args.push_back( daw::make_unique<ASTNodeExpressionTypeName>( t->display_name( ) ) );
				}
				auto call = ASTNodeExpressionFunctionCall( name, std::move( args ) );
				(void)check_expr( call, nullptr );
				daw_fail_if( not call.constant_result, "Expected a predicate about types" );
				return *call.constant_result;
			}

			TypePtr check_prelude_array_method( ASTNodeExpressionMethodCall &m, TypePtr t ) {
				bool const searches = m.method == "find" or m.method == "contains";
				bool const finds_any = m.method == "find_any";
				bool const matches = m.method == "matches_at";
				auto const n = m.params.size( );
				fail_if( n < ( matches ? 2U : searches or finds_any ? 1U : 0U ) or
				           n > ( m.method == "find" or finds_any or matches ? 2U : 1U ),
				         std::format( "{}() of an array does not take {} argument{}", m.method, n, n == 1 ? "" : "s" ) );
				fail_if( m.method != "contains" and std::max<std::size_t>( t->rank, t->extents.size( ) ) != 1,
				         std::format( "{}( ) needs a one dimensional array, not a {}", m.method, type_name( t ) ) );
				auto const element = prog.types.element_of( t );
				auto name = "__array_" + m.method;
				// Text and bytes can be searched for the units of a String
				auto const kind = get_type_info( element ).kind;
				bool const has_text = kind == TypeKind::Char8 or kind == TypeKind::Byte;
				if( finds_any or matches ) {
					if( matches ) {
						check_int64( *m.params[0], "The index of matches_at()" );
					}
					auto &other = *m.params[matches ? 1 : 0];
					auto const given = check_expr( other, prog.types.dynamic_of( t ) );
					if( has_text and given == prog.string_type ) {
						name += "_text";
					} else {
						fail_if( not given or not( is_array( given ) or is_fixed_array( given ) ) or
						           std::max<std::size_t>( given->rank, given->extents.size( ) ) != 1 or
						           prog.types.element_of( given ) != element,
						         std::format( "{}() of a {} needs a {}[]{}, not a {}", m.method, type_name( t ), type_name( element ),
						                      has_text ? " or a String" : "", type_name( given ) ) );
						fail_if( not prelude_predicate( "__can_find", { element } ),
						         std::format( "{}( ) needs an OPERATOR = for {}", m.method, type_name( element ) ) );
					}
				} else if( searches ) {
					// A value to look for, or a function that tests an element
					auto const given = check_expr( *m.params[0], element );
					auto const *ci = given and given != element ? class_of( given ) : nullptr;
					if( ci and has_call_operator( *ci ) ) {
						name += "_if";
						fail_if( not prelude_predicate( "__tests", { given, element } ),
						         std::format( "The function given to {}( ) has to take a {} and give a Boolean", m.method,
						                      type_name( element ) ) );
					} else if( has_text and given == prog.string_type ) {
						fail_if( std::max<std::size_t>( t->rank, t->extents.size( ) ) != 1,
						         std::format( "{}( ) of a String needs a one dimensional array, not a {}", m.method, type_name( t ) ) );
						name += "_text";
					} else {
						fail_if( not prelude_predicate( "__can_find", { element } ),
						         std::format( "{0}( ) needs an OPERATOR = for {1}, or a function that takes a {1} and gives "
						                      "a Boolean",
						                      m.method, type_name( element ) ) );
						require_convertible( given, element, std::format( "The value of {}()", m.method ) );
						if( given != element or is_untyped_literal( *m.params[0] ) ) {
							auto const line = m.params[0]->line;
							auto const file = m.params[0]->file;
							m.params[0] = daw::make_unique<ASTNodeExpressionConvert>(
							  std::move( m.params[0] ), daw::make_unique<ASTNodeExpressionTypeName>( element->display_name( ) ) );
							m.params[0]->line = line;
							m.params[0]->file = file;
						}
					}
				} else {
					if( auto const *constant = constant_root( *m.object ); constant ) {
						fail( std::format( "{}( ) changes the array, and a CONST cannot be changed; change a copy, such "
						                   "as VAR copy = {}",
						                   m.method, constant->name ) );
					}
					if( n == 0 ) {
						fail_if( not prelude_predicate( "__has_less", { element } ),
						         std::format( "{0}( ) needs an OPERATOR < for {1}, or a function that takes two of them and "
						                      "gives whether the first comes before the second",
						                      m.method, type_name( element ) ) );
					} else {
						name += "_by";
						auto const given = check_expr( *m.params[0], nullptr );
						auto const *ci = given ? class_of( given ) : nullptr;
						fail_if( not ci or not has_call_operator( *ci ) or
						           not prelude_predicate( "__orders", { given, element } ),
						         std::format( "{}( ) needs a function that takes two {} values and gives a Boolean: whether "
						                      "the first comes before the second",
						                      m.method, type_name( element ) ) );
					}
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( std::move( m.object ) );
				for( auto &p : m.params ) {
					args.push_back( std::move( p ) );
				}
				m.params = daw::vector<ASTNodeExpressionPtr>( );
				m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>( name, std::move( args ) );
				m.object_call->line = m.line;
				m.object_call->file = m.file;
				return check_expr( *m.object_call, nullptr );
			}

			/// What a member function of an integer is given
			enum class IntegerArgument { None, SameType, Count };
			/// The integers that have it
			enum class IntegerSign { Either, Signed, Unsigned };

			struct integer_method_info {
				IntegerArgument argument;
				IntegerSign sign;
				/// Vectors of integers have it too, and it works lane by lane
				bool of_vectors;
			};

			/// The member functions of integers: an operation, which can say what it
			/// does when its result does not fit
			[[nodiscard]] static std::optional<integer_method_info> integer_method( std::string_view name ) {
				enum : unsigned { Plain = 1, Checked = 2, Wrapped = 4, Saturated = 8, Overflowing = 16, Try = 32, Modes = 62 };
				struct entry {
					std::string_view operation;
					unsigned forms;
					IntegerArgument argument;
					IntegerSign sign;
					bool only_numbers = false;
				};
				using enum IntegerArgument;
				using enum IntegerSign;
				static constexpr entry operations[] = { { "add", Modes, SameType, Either },
				                                        { "sub", Modes, SameType, Either },
				                                        { "mul", Modes, SameType, Either },
				                                        { "div", Modes, SameType, Either },
				                                        { "rem", Modes, SameType, Either },
				                                        { "negate", Modes, None, Signed },
				                                        { "div_euclid", Plain | Modes, SameType, Either },
				                                        { "rem_euclid", Plain | Modes, SameType, Either },
				                                        { "pow", Plain | Modes, Count, Either },
				                                        { "abs", Plain | Modes, None, Signed },
				                                        { "shl", Checked | Wrapped | Overflowing | Try, Count, Either },
				                                        { "shr", Checked | Wrapped | Overflowing | Try, Count, Either },
				                                        { "unsigned_abs", Plain, None, Signed },
				                                        { "abs_diff", Plain, SameType, Either },
				                                        { "signum", Plain, None, Signed },
				                                        { "is_positive", Plain, None, Signed },
				                                        { "is_negative", Plain, None, Signed },
				                                        { "as_unsigned", Plain | Try, None, Signed },
				                                        { "as_exact_unsigned", Plain, None, Signed },
				                                        { "as_signed", Plain | Try, None, Unsigned },
				                                        { "as_exact_signed", Plain, None, Unsigned },
				                                        { "count_ones", Plain, None, Either },
				                                        { "count_zeros", Plain, None, Either },
				                                        { "count_leading_ones", Plain, None, Either },
				                                        { "count_leading_zeros", Plain, None, Either },
				                                        { "count_trailing_ones", Plain, None, Either },
				                                        { "count_trailing_zeros", Plain, None, Either },
				                                        { "rotate_left", Plain, Count, Either },
				                                        { "rotate_right", Plain, Count, Either },
				                                        { "reverse_bits", Plain, None, Either },
				                                        { "swap_bytes", Plain, None, Either },
				                                        { "to_bytes_le", Plain, None, Either, true },
				                                        { "to_bytes_be", Plain, None, Either, true },
				                                        { "ilog2", Plain | Try, None, Either },
				                                        { "is_power_of_two", Plain, None, Unsigned },
				                                        { "next_power_of_two", Plain | Try, None, Unsigned } };
				auto known = [&]( std::string_view operation, unsigned form ) -> std::optional<integer_method_info> {
					for( auto const &e : operations ) {
						if( e.operation == operation and ( e.forms & form ) != 0U ) {
							return integer_method_info{ e.argument, e.sign,
							                            ( form & ( Try | Overflowing ) ) == 0U and not e.only_numbers };
						}
					}
					return std::nullopt;
				};
				if( name.starts_with( "try_" ) ) {
					return known( name.substr( 4 ), Try );
				}
				constexpr std::pair<std::string_view, unsigned> endings[] = { { "_checked", Checked },
				                                                              { "_wrapped", Wrapped },
				                                                              { "_saturated", Saturated },
				                                                              { "_overflowing", Overflowing } };
				for( auto const &[ending, form] : endings ) {
					if( name.ends_with( ending ) ) {
						return known( name.substr( 0, name.size( ) - ending.size( ) ), form );
					}
				}
				return known( name, Plain );
			}

			[[nodiscard]] static bool has_sign( TypePtr t, IntegerSign sign ) {
				switch( sign ) {
				case IntegerSign::Either:
					return true;
				case IntegerSign::Signed:
					return lane_is_signed( t );
				case IntegerSign::Unsigned:
					return not lane_is_signed( t );
				}
				return false;
			}

			/// Whether a type has the member function of integers called name
			[[nodiscard]] static bool has_integer_method( TypePtr t, std::string_view name ) {
				auto const info = integer_method( name );
				if( not info or not t or not( is_integer( t ) or ( is_vector( t ) and lane_is_integer( t ) ) ) ) {
					return false;
				}
				return ( info->of_vectors or not is_vector( t ) ) and has_sign( t, info->sign );
			}

			/// Int32.try_from( n ), and so on: functions of an integer type, which are
			/// functions of the prelude given the type
			[[nodiscard]] static bool is_integer_type_function( std::string_view name ) {
				return is_one_of( name, { "try_from", "from_checked", "from_wrapped", "from_saturated", "from_overflowing",
				                          "from_bytes_le", "from_bytes_be" } );
			}

			/// How many lanes a vector has, and 0 for a number
			[[nodiscard]] static std::size_t lanes_of( TypePtr t ) {
				return is_vector( t ) ? static_cast<std::size_t>( get_type_info( t ).lanes ) : 0U;
			}

			/// An integer, or a vector of integers
			[[nodiscard]] static bool has_integer_functions( TypePtr t ) {
				return t and ( is_integer( t ) or ( is_vector( t ) and lane_is_integer( t ) ) );
			}

			[[nodiscard]] ASTNodeExpressionPtr integer_type_call( TypePtr t, std::string_view name,
			                                                      daw::vector<ASTNodeExpressionPtr> &params,
			                                                      ASTNode const &where ) {
				bool const bytes = name.starts_with( "from_bytes_" );
				fail_if( is_vector( t ) and ( bytes or name == "try_from" or name == "from_overflowing" ),
				         std::format( "{} is a function of integers, not of the vector {}", name, type_name( t ) ) );
				auto const n = params.size( );
				fail_if( n < 1U or n > ( bytes ? 2U : 1U ),
				         std::format( "{}.{}() takes {}, not {}", type_name( t ), name,
				                      bytes ? "bytes and where to start" : "1 argument", n ) );
				if( not bytes ) {
					auto const given = check_expr( *params[0], nullptr );
					fail_if( is_vector( t ) and ( not has_integer_functions( given ) or lanes_of( given ) != lanes_of( t ) ),
					         std::format( "{}.{}() needs a vector of {} integers, not a {}", type_name( t ), name, lanes_of( t ),
					                      type_name( given ) ) );
					fail_if( not is_vector( t ) and not is_integer( given ),
					         std::format( "{}.{}() needs an integer, not a {}", type_name( t ), name, type_name( given ) ) );
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( daw::make_unique<ASTNodeExpressionTypeName>( t->display_name( ) ) );
				for( auto &p : params ) {
					args.push_back( std::move( p ) );
				}
				params = daw::vector<ASTNodeExpressionPtr>( );
				auto result = daw::make_unique<ASTNodeExpressionFunctionCall>( std::format( "__{}_{}", is_vector( t ) and name == "from_saturated" ? "vector" : "integer", name ), std::move( args ) );
				result->line = where.line;
				result->file = where.file;
				return result;
			}

			/// x.algebraic_add( y ), and so on, of floating point numbers and vectors
			/// of them, which are functions of the prelude called with x and y
			TypePtr check_float_method( ASTNodeExpressionMethodCall &m, TypePtr t ) {
				fail_if( not is_one_of( m.method, { "algebraic_add", "algebraic_subtract", "algebraic_multiply",
				                                    "algebraic_divide" } ),
				         std::format( "{} has no member function {}.  It has algebraic_add, algebraic_subtract, "
				                      "algebraic_multiply and algebraic_divide",
				                      type_name( t ), m.method ) );
				fail_if( m.params.size( ) != 1U,
				         std::format( "{}() of a {} takes 1 argument, not {}", m.method, type_name( t ), m.params.size( ) ) );
				auto &p = m.params[0];
				auto given = check_expr( *p, t );
				auto const what = std::format( "The value of {}()", m.method );
				// Either side can be a number that is used for every lane, or the
				// narrower of the two
				auto const common = [&] {
					if( is_vector( t ) or not given or not( is_float( given ) or is_vector( given ) ) ) {
						return t;
					}
					if( is_vector( given ) or ( is_untyped_literal( *m.object ) and not is_untyped_literal( *p ) ) ) {
						return given;
					}
					bool const wider = given == prog.types.get( "Float64" ) and not is_untyped_literal( *p );
					return wider ? given : t;
				}( );
				auto const convert = [&]( ASTNodeExpressionPtr &e, TypePtr from ) {
					auto const line = e->line;
					auto const file = e->file;
					if( is_vector( common ) and from and not is_vector( from ) ) {
						auto value = daw::vector<ASTNodeExpressionPtr>( );
						value.push_back( std::move( e ) );
						e = daw::make_unique<ASTNodeExpressionFunctionCall>( common->display_name( ), std::move( value ) );
					} else {
						if( not is_untyped_literal( *e ) ) {
							require_convertible( from, common, what );
						}
						if( from == common and not is_untyped_literal( *e ) ) {
							return;
						}
						e = daw::make_unique<ASTNodeExpressionConvert>(
						  std::move( e ), daw::make_unique<ASTNodeExpressionTypeName>( common->display_name( ) ) );
					}
					e->line = line;
					e->file = file;
				};
				convert( p, given );
				if( common != t ) {
					convert( m.object, t );
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( std::move( m.object ) );
				args.push_back( std::move( p ) );
				m.params = daw::vector<ASTNodeExpressionPtr>( );
				m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>( "__float_" + m.method, std::move( args ) );
				m.object_call->line = m.line;
				m.object_call->file = m.file;
				return check_expr( *m.object_call, nullptr );
			}

			/// n.add_wrapped( m ), and so on, which are functions of the prelude called
			/// with the number and the argument
			TypePtr check_integer_method( ASTNodeExpressionMethodCall &m, TypePtr t ) {
				fail_if( m.method.starts_with( "algebraic_" ),
				         std::format( "{} and alg_add alg_sub alg_mul alg_div are for floating point numbers, not {}", m.method,
				                      type_name( t ) ) );
				auto const info = integer_method( m.method );
				fail_if( not info, std::format( "{} has no member function {}.  Those for arithmetic say what they do when the "
				                                "result does not fit, such as add_checked, add_wrapped, add_saturated, "
				                                "add_overflowing and try_add",
				                                type_name( t ), m.method ) );
				fail_if( not has_sign( t, info->sign ),
				         std::format( "{} needs {} integer, not a {}", m.method,
				                      info->sign == IntegerSign::Signed ? "a signed" : "an unsigned", type_name( t ) ) );
				fail_if( is_vector( t ) and not info->of_vectors,
				         std::format( "{} needs a number, not the vector {}", m.method, type_name( t ) ) );
				auto const n = m.params.size( );
				bool const takes_one = info->argument != IntegerArgument::None;
				fail_if( n != ( takes_one ? 1U : 0U ),
				         std::format( "{}() of a {} takes {}, not {}", m.method, type_name( t ),
				                      takes_one ? "1 argument" : "no arguments", n ) );
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( std::move( m.object ) );
				if( takes_one ) {
					auto &p = m.params[0];
					// How far to shift or rotate, or a power, can be any integer
					bool is_count = info->argument == IntegerArgument::Count;
					auto wanted = is_count ? prog.types.get( "Int64" ) : t;
					auto const given = check_expr( *p, wanted );
					if( is_count and is_vector( t ) and given == t and not m.method.starts_with( "pow" ) ) {
						// Each lane is moved by its own count
						is_count = false;
						wanted = t;
					}
					fail_if( is_count and not is_integer( given ),
					         std::format( "The value of {}() needs an integer, not a {}", m.method, type_name( given ) ) );
					if( not is_count and is_vector( t ) and given and is_integer( given ) ) {
						// A number is used for every lane
						auto const line = p->line;
						auto const file = p->file;
						auto value = daw::vector<ASTNodeExpressionPtr>( );
						value.push_back( std::move( p ) );
						p = daw::make_unique<ASTNodeExpressionFunctionCall>( t->display_name( ), std::move( value ) );
						p->line = line;
						p->file = file;
						args.push_back( std::move( p ) );
					} else {
						if( not is_count ) {
							require_convertible( given, t, std::format( "The value of {}()", m.method ) );
						}
						if( given != wanted or is_untyped_literal( *p ) ) {
							auto const line = p->line;
							auto const file = p->file;
							p = daw::make_unique<ASTNodeExpressionConvert>(
							  std::move( p ), daw::make_unique<ASTNodeExpressionTypeName>( wanted->display_name( ) ) );
							p->line = line;
							p->file = file;
						}
						args.push_back( std::move( p ) );
					}
				}
				m.params = daw::vector<ASTNodeExpressionPtr>( );
				m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>( "__integer_" + m.method, std::move( args ) );
				m.object_call->line = m.line;
				m.object_call->file = m.file;
				return check_expr( *m.object_call, nullptr );
			}

			TypePtr check_array_method( ASTNodeExpressionMethodCall &m, TypePtr t ) {
				if( is_prelude_array_method( m.method ) ) {
					return check_prelude_array_method( m, t );
				}
				array_method_info const *info = nullptr;
				for( auto const &am : array_methods ) {
					if( am.name == m.method ) {
						info = &am;
					}
				}
				fail_if( not info, std::format( "Arrays have no method {}", m.method ) );
				auto const n = m.params.size( );
				fail_if( n < info->min_args or n > info->max_args,
				         std::format( "{}() of an array does not take {} argument{}", m.method, n,
				                      n == 1 ? "" : "s" ) );
				m.array_method = info->method;
				if( is_fixed_array( t ) ) {
					check_fixed_method( m, t );
					// An array CONST is in read-only memory
					auto const *constant = constant_root( *m.object );
					if( constant and ( info->method == ArrayMethod::Fill or info->method == ArrayMethod::Reverse ) ) {
						fail( std::format( "{}( ) changes the array, and a CONST cannot be changed; change a "
						                   "copy, such as VAR copy = {}",
						                   m.method, constant->name ) );
					}
				}
				fail_if( is_array( t ) and t->rank > 1 and one_dimensional( info->method ),
				         std::format( "{}( ) needs a one dimensional array, not a {}", m.method, type_name( t ) ) );
				fail_if( is_array( t ) and info->method == ArrayMethod::Resize and n != t->rank,
				         std::format( "resize( ) of a {} takes {} count{}, not {}", type_name( t ), t->rank,
				                      t->rank == 1 ? "" : "s, one for each dimension", n ) );
				auto const element = prog.types.element_of( t );
				auto what = [&]( std::string_view arg ) {
					return std::format( "The {} of {}()", arg, m.method );
				};
				auto check_element = [&]( ASTNodeExpression &e ) {
					require_convertible( check_expr( e, element ), element, what( "value" ) );
				};
				switch( info->method ) {
				case ArrayMethod::Size:
					if( n == 1 ) {
						check_int64( *m.params[0], what( "dimension" ) );
					}
					return prog.types.get( "Int64" );
				case ArrayMethod::IsEmpty:
					return prog.types.get( "Boolean" );
				case ArrayMethod::Rank:
					return prog.types.get( "Int64" );
				case ArrayMethod::None:
					break;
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
				case ArrayMethod::Slice:
					// These copy, make or destroy elements
					break;
				}
				switch( info->method ) {
				case ArrayMethod::Append:
				case ArrayMethod::Fill:
					check_element( *m.params[0] );
					return nullptr;
				case ArrayMethod::AppendAll:
					require_convertible( check_expr( *m.params[0], t ), t, what( "values" ) );
					return nullptr;
				case ArrayMethod::Insert:
					check_int64( *m.params[0], what( "index" ) );
					check_element( *m.params[1] );
					return nullptr;
				case ArrayMethod::Remove:
					check_int64( *m.params[0], what( "index" ) );
					if( n == 2 ) {
						check_int64( *m.params[1], what( "count" ) );
					}
					return nullptr;
				case ArrayMethod::Pop:
					return element;
				case ArrayMethod::Resize:
					if( auto *ci = class_of( prog.types.in_place( element ) ); ci ) {
						ensure_members_for_construction( *ci );
						fail_if( not ci->has_default_constructor,
						         std::format( "resize() adds default constructed elements, and CLASS "
						                      "{} has no constructor that takes no arguments",
						                      ci->decl->name ) );
						ensure_lifetime( *ci, true );
					}
					for( auto &count : m.params ) {
						check_int64( *count, what( "count" ) );
					}
					return nullptr;
				case ArrayMethod::Reserve:
					check_int64( *m.params[0], what( "count" ) );
					return nullptr;
				case ArrayMethod::Clear:
				case ArrayMethod::Reverse:
					return nullptr;
				case ArrayMethod::Slice:
					check_int64( *m.params[0], what( "start" ) );
					if( n == 2 ) {
						check_int64( *m.params[1], what( "count" ) );
					}
					// A fixed array's slice is an array of its elements
					return is_fixed_array( t ) ? prog.types.dynamic_of( t ) : t;
				case ArrayMethod::None:
				case ArrayMethod::Size:
				case ArrayMethod::IsEmpty:
				case ArrayMethod::Rank:
					break;
				}
				impl::do_error( "Unexpected array method" );
			}

			/// The UTF-8 units of a string literal, with its escapes replaced
			[[nodiscard]] std::string literal_units( std::string_view text ) const {
				auto result = std::string( );
				auto digits = [&]( std::size_t &n, unsigned base, std::size_t max ) {
					std::uint32_t value = 0;
					std::size_t count = 0;
					for( ; count < max and n < text.size( ); ++count, ++n ) {
						auto const c = text[n];
						auto const d = c >= '0' and c <= '9'   ? static_cast<unsigned>( c - '0' )
						               : c >= 'a' and c <= 'f' ? static_cast<unsigned>( c - 'a' ) + 10U
						               : c >= 'A' and c <= 'F' ? static_cast<unsigned>( c - 'A' ) + 10U
						                                       : base;
						if( d >= base ) {
							break;
						}
						value = value * base + d;
					}
					fail_if( count == 0, "A string literal has \\x, \\u or \\U without digits" );
					return std::pair{ value, count };
				};
				for( std::size_t n = 0; n < text.size( ); ) {
					char const c = text[n++];
					if( c != '\\' ) {
						result += c;
						continue;
					}
					// The lexer makes sure something follows a backslash
					char const escape = text[n++];
					switch( escape ) {
					case 'a': result += '\a'; break;
					case 'b': result += '\b'; break;
					case 'f': result += '\f'; break;
					case 'n': result += '\n'; break;
					case 'r': result += '\r'; break;
					case 't': result += '\t'; break;
					case 'v': result += '\v'; break;
					case '\\':
					case '"':
					case '\'':
					case '?': result += escape; break;
					case 'x':
						// A unit
						result += static_cast<char>( digits( n, 16U, 2U ).first );
						break;
					case 'u':
					case 'U': {
						// A code point
						unsigned const want = escape == 'u' ? 4U : 8U;
						auto const [cp, count] = digits( n, 16U, want );
						fail_if( count != want,
						         std::format( "\\{} in a string literal needs {} digits", escape, want ) );
						fail_if( cp > 0x10FFFFU or ( cp >= 0xD800U and cp <= 0xDFFFU ),
						         std::format( "\\{}{} is not a Unicode scalar value", escape,
						                      text.substr( n - count, count ) ) );
						append_utf8( result, cp );
						break;
					}
					default: {
						fail_if( escape < '0' or escape > '7',
						         std::format( "Unknown escape \\{} in a string literal", escape ) );
						// Up to 3 octal digits, a unit
						--n;
						auto const value = digits( n, 8U, 3U ).first;
						fail_if( value > 0xFFU, "An octal escape in a string literal is too large" );
						result += static_cast<char>( value );
						break;
					}
					}
				}
				fail_if( not is_valid_utf8( result ), "A string literal is not valid UTF-8" );
				return result;
			}

			TypePtr check_expr_impl( ASTNodeExpression &e, TypePtr hint ) {
				if( auto *p = dynamic_cast<ASTNodeExpressionReflection *>( &e ); p ) {
					return check_reflection( *p );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionPackForward *>( &e ); p ) {
					// Copying a function for a call replaces its own pack's
					fail( std::format( "...{} passes on a pack, but {} is not the pack of this "
					                   "function",
					                   p->pack, p->pack ) );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionBracketed *>( &e ); p ) {
					return check_expr( *p->expression, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionValueInteger *>( &e ); p ) {
					// A literal for a vector is a value of its lanes' type
					hint = lane_type( hint );
					auto t = hint and is_integer( hint ) ? hint : prog.types.get( "Int64" );
					fail_if( not literal_fits( p->raw_value( ), t ),
					         std::format( "The literal does not fit in {}", type_name( t ) ) );
					return t;
				}
				if( dynamic_cast<ASTNodeExpressionValueFloat *>( &e ) ) {
					hint = lane_type( hint );
					return hint and is_float( hint ) ? hint : prog.types.get( "Float64" );
				}
				if( dynamic_cast<ASTNodeExpressionValueBoolean *>( &e ) ) {
					return prog.types.get( "Boolean" );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionValueEnum *>( &e ); p ) {
					auto const t = find_type( p->enum_name, 0 );
					fail_if( not t or not is_enum( t ), "Unexpected ENUM value" );
					p->decl = t->enum_decl;
					return t;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionValueString *>( &e ); p ) {
					p->units = p->escaped ? literal_units( p->value ) : p->value;
					p->is_ascii = p->units.find( "\r\n" ) == std::string::npos;
					for( char c : p->units ) {
						p->is_ascii = p->is_ascii and static_cast<unsigned char>( c ) < 0x80U;
					}
					return prog.string_type;
				}
				if( auto *p = dynamic_cast<ASTNodeIdentifier *>( &e ); p ) {
					auto const &name = p->identifier_name;
					if( is_me( name ) ) {
						if( auto const *decl = find_local( name ); decl ) {
							// In a lambda made in a member function: the object it captures
							p->declaration = decl;
							return decl_type( decl );
						}
						auto *ci = current_class( );
						fail_if( not ci or ci->is_lambda, "self can only be used in the functions of a CLASS" );
						// self's declaration is the member function it is in
						p->declaration = ctx->function;
						return ci->type;
					}
					if( auto const *decl = find_local( name ); decl ) {
						p->declaration = decl;
						if( auto const *param = dynamic_cast<ASTNodeStatementFunctionParam const *>( decl );
						    param ) {
							param->is_used = true;
						}
						return decl_type( decl );
					}
					// Inside a member function, a member's name is self.name
					if( auto *ci = current_class( ); ci ) {
						if( auto *m = find_member( *ci, name ); m ) {
							ensure_members( *ci );
							p->declaration = m;
							check_union_access( *ci, e, name );
							return m->checked_type;
						}
					}
					// A number given to a class or worked out for a function, or T.N for the
					// N of the class that T is
					if( auto const *number = number_named( name ); number ) {
						p->declaration = number;
						return decl_type( number );
					}
					// In a class, or a CONST or member variable of one, its CONSTs by name
					auto const owner = current_class( ) ? constants_of( *current_class( )->decl ) : const_owner;
					auto const *decl = find_global( name );
					if( not owner.empty( ) ) {
						if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>(
						      find_global( owner + "." + name ) );
						    c ) {
							decl = c;
						}
					}
					if( not decl ) {
						// A FUNCTION's name as a value: an object that calls it
						if( auto const target = function_alias( name ); is_function_name( target ) ) {
							auto const t = function_object( target, *p );
							p->declaration = prog.classes.at( t ).decl;
							return t;
						}
					}
					fail_if( not decl, std::format( "{} is not declared", name ) );
					if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( decl );
					    c and c->access == Access::Private ) {
						fail_if( c->owner != owner,
						         std::format( "CONST {} is PRIVATE to CLASS {}", c->name, c->owner ) );
					}
					p->declaration = decl;
					return decl_type( decl );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment *>( &e );
				    p ) {
					note_assigned( p->left.get( ) );
					if( auto t = check_element_assignment( *p ); t ) {
						return t;
					}
					auto t = check_expr( *p->left, nullptr );
					auto const *root = lvalue_root( *p->left );
					fail_if( not root, "Only a variable, or a member of one, can be assigned to" );
					fail_if( dynamic_cast<ASTNodeStatementConst const *>( root ),
					         "A CONST cannot be assigned to" );
					if( auto const *c = constant_root( *p->left ); c ) {
						fail( std::format( "The elements of CONST {} cannot be changed", c->name ) );
					}
					require_convertible( check_expr( *p->right, t ), t, "The assignment" );
					if( is_array( t ) ) {
						check_array_assignment_alignment( t, *p->left, *p->right );
					}
					return t;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionMemberAccess *>( &e ); p ) {
					if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( p->object.get( ) );
					    id and not find_local( id->identifier_name ) and not find_global( id->identifier_name ) and
					    not( current_class( ) and find_member( *current_class( ), id->identifier_name ) ) ) {
						// Class.name, for a CONST the class does not have
						auto const t = find_type( id->identifier_name, 0 );
						fail_if( t and class_of( t ),
						         std::format( "CLASS {} has no CONST {}", id->identifier_name, p->member ) );
						if( t and is_enum( t ) ) {
							// An ALIAS of the ENUM, or a type parameter, does not have its values
							fail_if( find_global( t->identifier + "." + p->member ) != nullptr,
							         std::format( "{0} is another name for ENUM {1}, whose values are only named with "
							                      "its own: use {1}.{2}",
							                      id->identifier_name, type_name( t ), p->member ) );
							fail( std::format( "ENUM {} has no value {}", type_name( t ), p->member ) );
						}
					}
					auto t = check_expr( *p->object, nullptr );
					auto *ci = t ? class_of( t ) : nullptr;
					fail_if( not ci, std::format( "A {} has no member variables, so .{} is not "
					                              "valid",
					                              type_name( t ), p->member ) );
					ensure_members( *ci );
					auto *m = find_member( *ci, p->member );
					fail_if( not m and has_method( *ci, p->member ),
					         std::format( "{} is a member function of CLASS {}; call it with ( )",
					                      p->member, ci->decl->name ) );
					fail_if( not m and find_global( constants_of( *ci->decl ) + "." + p->member ),
					         std::format( "{0} is a CONST of CLASS {1}, not of each object; use {1}.{0}",
					                      p->member, constants_of( *ci->decl ) ) );
					fail_if( not m, std::format( "CLASS {} has no member {}", ci->decl->name,
					                             p->member ) );
					check_access( m->access, *ci,
					              std::format( "The member variable {}.{}", ci->decl->name,
					                           p->member ) );
					p->declaration = m;
					check_union_access( *ci, e, p->member );
					return m->checked_type;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionMethodCall *>( &e ); p ) {
					if( p->object_call ) {
						return check_expr( *p->object_call, hint );
					}
					if( class_alias_names.contains( p->method ) ) {
						// Type.Name( ... ), which makes one of what an ALIAS in a class is
						if( auto outer = written_type( *p->object ); outer and type_member( resolve_type( *outer ), p->method ) ) {
							auto type = daw::make_unique<ASTNodeExpressionTypeName>( p->method );
							type->outer = std::move( outer );
							type->line = p->line;
							type->file = p->file;
							auto call = daw::make_unique<ASTNodeExpressionFunctionCall>( type->display_name( ), std::move( p->params ) );
							call->constructed = std::move( type );
							call->line = p->line;
							call->file = p->file;
							p->object_call = std::move( call );
							return check_expr( *p->object_call, hint );
						}
					}
					if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( p->object.get( ) );
					    id and is_integer_type_function( p->method ) and not names_a_value( id->identifier_name ) ) {
						// Int32.try_from( n ), or that of an ALIAS of it
						if( auto const type = find_type( id->identifier_name, 0 ); has_integer_functions( type ) ) {
							p->object_call = integer_type_call( type, p->method, p->params, *p );
							return check_expr( *p->object_call, hint );
						}
					}
					auto t = check_expr( *p->object, nullptr );
					if( t and ( p->method == "view" or p->method == "mutable_view" ) ) {
						bool const is_mut_req = p->method == "mutable_view";
						auto *obj_ci = class_of( t );
						bool const is_already_view = obj_ci and obj_ci->is_view;
						bool const has_own_method = obj_ci and not is_already_view and has_method( *obj_ci, p->method );
						std::size_t const arr_rank = is_array( t ) ? t->rank : is_fixed_array( t ) ? t->extents.size( ) : 0U;
						bool const is_multi_d = arr_rank >= 2;
						bool const is_1d_array = arr_rank == 1;
						bool const is_viewable_class =
						  obj_ci and not has_own_method and has_method( *obj_ci, "size" ) and not obj_ci->getters.empty( );
						bool const arg_count_ok = is_multi_d ? ( p->params.size( ) == arr_rank - 1 )
						                                     : ( p->params.size( ) <= 2 );
						if( ( is_already_view or is_multi_d or is_1d_array or is_viewable_class ) and arg_count_ok ) {
							auto const int64 = prog.types.get( "Int64" );
							for( auto &arg : p->params ) {
								require_convertible( check_expr( *arg, int64 ), int64, p->method );
							}
							if( is_already_view ) {
								fail_if( is_mut_req and not obj_ci->is_mutable_view,
								         "Cannot make a MutableView from a read-only View" );
							} else {
								fail_if( not is_lasting( p->object.get( ) ),
								         "Cannot make a View of a temporary value; store it in a VAR first" );
								if( is_mut_req ) {
									auto const *root = lvalue_root( *p->object );
									fail_if( not root or dynamic_cast<ASTNodeStatementConst const *>( root ) or
									           constant_root( *p->object ),
									         "Cannot make a MutableView of a CONST value" );
									if( auto const *param = dynamic_cast<ASTNodeStatementFunctionParam const *>( root );
									    param and not param->is_mutable ) {
										fail( std::format( "Cannot make a MutableView of read-only parameter {}", param->name ) );
									}
									fail_if( view_call( p->object.get( ) ),
									         "Cannot make a MutableView of std.sys.view" );
								}
								// Reject viewing a private cache var directly
								auto const *cur = strip_brackets( p->object.get( ) );
								while( cur ) {
									if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( cur ); id ) {
										if( auto const *vd = dynamic_cast<ASTNodeStatementVar const *>( id->declaration );
										    vd and vd->is_cache ) {
											fail( "Cannot make a View of a CACHE VAR" );
										}
										break;
									}
									if( auto const *ma = dynamic_cast<ASTNodeExpressionMemberAccess const *>( cur ); ma ) {
										if( ma->declaration and ma->declaration->is_cache ) {
											fail( "Cannot make a View of a CACHE VAR" );
										}
										cur = strip_brackets( ma->object.get( ) );
									} else if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( cur ); ix ) {
										cur = strip_brackets( ix->target.get( ) );
									} else {
										break;
									}
								}
							}
							auto const viewed_t = is_already_view ? obj_ci->viewed_type : t;
							auto const result_type = instantiate_class( is_mut_req ? "MutableView" : "View", { viewed_t } );
							p->is_view_create = true;
							p->is_mutable_view_create = is_mut_req;
							p->checked_type = result_type;
							return result_type;
						}
					}
					if( t and ( is_array( t ) or is_fixed_array( t ) ) ) {
						return check_array_method( *p, t );
					}
					if( t and ( is_integer( t ) or ( is_vector( t ) and lane_is_integer( t ) ) ) ) {
						return check_integer_method( *p, t );
					}
					if( t and ( is_float( t ) or ( is_vector( t ) and lane_is_float( t ) ) ) ) {
						return check_float_method( *p, t );
					}
					auto *ci = t ? class_of( t ) : nullptr;
					fail_if( not ci, std::format( "Member functions of {} are not supported yet",
					                              type_name( t ) ) );
					if( p->method != "()" and find_member( *ci, p->method ) ) {
						// A member variable whose class has an OPERATOR () is called.  A
						// member variable and a member function cannot share a name
						auto member = daw::make_unique<ASTNodeExpressionMemberAccess>( std::move( p->object ), p->method );
						member->line = p->line;
						member->file = p->file;
						p->object = std::move( member );
						p->method = "()";
						t = check_expr( *p->object, nullptr );
						ci = t ? class_of( t ) : nullptr;
						fail_if( not ci or not has_call_operator( *ci ),
						         std::format( "The member variable {} has type {}, which cannot be called: it is "
						                      "not a CLASS with OPERATOR ()",
						                      static_cast<ASTNodeExpressionMemberAccess const &>( *p->object ).member,
						                      type_name( t ) ) );
					}
					fail_if( p->method == "()" and not has_call_operator( *ci ),
					         std::format( "A {} cannot be called, as CLASS {} has no OPERATOR ()", type_name( t ),
					                      ci->decl->name ) );
					take_type_args( p->params, p->type_args );
					auto args = std::vector<ASTNodeExpression *>( );
					for( auto &a : p->params ) {
						args.push_back( a.get( ) );
					}
					p->target = resolve_method( *ci, p->method, args, p->type_args );
					return p->target->checked_result_type;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionOperatorCall *>( &e ); p ) {
					return check_operator( *p, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionFunctionCall *>( &e ); p ) {
					return check_call( *p, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionIsType *>( &e ); p ) {
					auto const *asked = dynamic_cast<ASTNodeExpressionReflection const *>( p->expression.get( ) );
					bool is_value = asked and asked->query == "value";
					if( auto const named = is_value ? nullptr : type_argument( *p->expression ); named ) {
						// T is Int32: whether a value of type T is
						auto params = daw::vector<ASTNodeExpressionPtr>( );
						auto type = daw::make_unique<ASTNodeExpressionTypeName>( named->identifier, named->rank );
						if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( p->expression.get( ) ); id ) {
							type = daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
						} else {
							type->extents = named->extents;
						}
						params.push_back( std::move( type ) );
						p->expression = daw::make_unique<ASTNodeExpressionReflection>( "value", std::move( params ) );
						p->expression->line = p->line;
						p->expression->file = p->file;
						is_value = true;
					}
					any_allowed = p->expression.get( );
					auto t = is_value ? resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>(
					                      *dynamic_cast<ASTNodeExpressionReflection &>( *p->expression ).params[0] ) )
					                  : check_expr( *p->expression, nullptr );
					p->expression->checked_type = t;
					fail_if( not t, "IS needs an expression with a value" );
					auto const tested = resolve_type( *p->type );
					if( is_any( t ) ) {
						// Tested when the program runs, by the error's type
						p->any_variable = any_variable( *p->expression );
						p->tested = tested;
						return prog.types.get( "Boolean" );
					}
					p->result = t == tested;
					return prog.types.get( "Boolean" );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionIndex *>( &e ); p ) {
					return check_index( *p, false );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionLambda *>( &e ); p ) {
					return check_lambda( *p );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionCall *>( &e ); p ) {
					if( not p->object_call and not creates_array( *p ) ) {
						// Calling an object: its OPERATOR ()
						p->object_call = object_call( std::move( p->callee ), p->params, *p );
					}
					if( p->object_call ) {
						return check_expr( *p->object_call, hint );
					}
					return check_array_call( *p );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionArrayLiteral *>( &e ); p ) {
					return check_array_literal( *p, hint );
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionConstantObject *>( &e ); p ) {
					// Only made by compile-time evaluation, with a value for each member
					auto const t = find_type( p->class_name, 0 );
					auto const &ci = prog.classes.at( t );
					daw_fail_if( ci.members.size( ) != p->values.size( ) and not ci.maybe, "Unexpected constant object" );
					for( std::size_t n = 0; n < p->values.size( ); ++n ) {
						(void)check_expr( *p->values[n], ci.members[n]->checked_type );
					}
					return t;
				}
				if( auto *p = dynamic_cast<ASTNodeExpressionConvert *>( &e ); p ) {
					auto to = resolve_type( *p->type );
					auto const *inner = p->expression.get( );
					while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( inner ) ) {
						inner = b->expression.get( );
					}
					if( ( is_array( to ) or is_fixed_array( to ) ) and
					    dynamic_cast<ASTNodeExpressionArrayLiteral const *>( inner ) ) {
						// {...} AS Type[] gives an array literal its type
						require_convertible( check_expr( *p->expression, to ), to, "The array literal" );
						return to;
					}
					auto from = check_expr( *p->expression, nullptr );
					fail_if( not from, "AS needs a value to convert" );
					if( views_as( from, to ) ) {
						// A fixed array's elements copied into an array whose size can
						// change
						return to;
					}
					if( is_vector( from ) and to == prog.string_type ) {
						// Its lanes, as (1.0, 2.0)
						p->function = resolve_call( "__VectorText", false, { p->expression.get( ) }, nullptr );
						return to;
					}
					// The conversions between numeric types are built in, and a value
					// converts to its own type
					if( is_enum( to ) and is_integer( from ) ) {
						auto const c = constant_value( *p->expression );
						auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
						if( v and not enum_index( to, *v ) ) {
							fail( std::format( "{} is not the number of a value of ENUM {}", number_text( *v ),
							                   type_name( to ) ) );
						}
					}
					if( is_enum( from ) and to == prog.string_type ) {
						p->function = enum_text( from );
						return to;
					}
					if( builtin_conversion( from, to ) ) {
						return to;
					}
					return check_conversion( *p, from, to );
				}
				if( auto const *p = dynamic_cast<ASTNodeExpressionTypeName const *>( &e ); p ) {
					fail( std::format( "{} is a type, not a value", p->display_name( ) ) );
				}
				fail( std::format( "A {} is not supported yet", node_kind( e ) ) );
			}

			/// What an expression checked as, in a function context with a hint.
			/// Choosing an overload checks its arguments again, and each of them
			/// its own, so without this a chain like a + b + c + ... takes time
			/// exponential in its length.  It holds within one statement
			struct checked_expression {
				function_context const *context;
				TypePtr result;
			};
			std::map<std::pair<ASTNodeExpression const *, TypePtr>, checked_expression> checked_expressions{ };

			TypePtr check_expr( ASTNodeExpression &e, TypePtr hint ) {
				auto const *any_allowed_here = std::exchange( any_allowed, nullptr );
				auto t = [&] {
					auto const key = std::pair{ static_cast<ASTNodeExpression const *>( &e ), hint };
					if( auto it = checked_expressions.find( key );
					    it != checked_expressions.end( ) and it->second.context == ctx and
					    e.checked_type == it->second.result ) {
						// Its checked_type is what the last check gave, whatever its hint
						return it->second.result;
					}
					auto result = check_expr_impl( e, hint );
					checked_expressions[key] = checked_expression{ ctx, result };
					return result;
				}( );
				fail_if( is_any( t ) and &e != any_allowed_here,
				         "An Any can only be thrown again with THROW, tested with IS, or be the "
				         "value of a SWITCH whose CASEs are types" );
				e.checked_type = t;
				require_unsafe_for( t );
				if( e.is_noinline_call ) {
					mark_noinline_call( e );
				}
				return t;
			}

			/// std.optimization.noinline( e ): e has to call a function, and the
			/// mark moves to the node that makes the call
			void mark_noinline_call( ASTNodeExpression &e ) {
				auto *node = &e;
				ASTNodeStatementFunction const *target = nullptr;
				while( node ) {
					if( auto *b = dynamic_cast<ASTNodeExpressionBracketed *>( node ); b ) {
						node = b->expression.get( );
					} else if( auto *f = dynamic_cast<ASTNodeExpressionFunctionCall *>( node ); f ) {
						if( not f->object_call ) {
							target = f->is_contract_old ? nullptr : f->target;
							break;
						}
						node = f->object_call.get( );
					} else if( auto *m = dynamic_cast<ASTNodeExpressionMethodCall *>( node ); m ) {
						if( not m->object_call ) {
							target = m->target;
							break;
						}
						node = m->object_call.get( );
					} else if( auto *call = dynamic_cast<ASTNodeExpressionCall *>( node ); call ) {
						node = call->object_call.get( );
					} else {
						break;
					}
				}
				fail_if( not target or target->intrinsic.starts_with( "llvm." ),
				         "std.optimization.noinline needs a call of a function or a lambda.  This is not one, "
				         "or is built into the compiler" );
				fail_if( target->is_macro, "std.optimization.noinline cannot call a MACRO, which is always expanded" );
				node->is_noinline_call = true;
			}

			/// A Handle is unsafe: it can only be used in an UNSAFE function
			void require_unsafe_for( TypePtr t ) const {
				fail_if( t and is_handle( t ) and ctx and not ctx->function->is_unsafe,
				         "A Handle can only be used in an UNSAFE FUNCTION" );
			}

			// ************************************************************
			// Statements
			// ************************************************************
			void check_return( ASTNodeStatementReturn &r ) {
				fail_if( not ctx, "RETURN outside of a function" );
				auto &f = *ctx->function;
				fail_if( r.expression and ( f.is_constructor or f.is_destructor ),
				         "A constructor or destructor cannot RETURN a value" );
				fail_if( r.expression and not f.owner and f.name == "Main" and not f.result_type,
				         "Main has no result.  Write FUNCTION Main( ) AS Int32 to RETURN an exit code" );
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
					if( not t ) {
						// RETURN Call( ) of a call that gives no value: the function
						// gives none either
						fail_if( not dynamic_cast<ASTNodeExpressionFunctionCall const *>( r.expression.get( ) ) and
						           not dynamic_cast<ASTNodeExpressionMethodCall const *>( r.expression.get( ) ) and
						           not dynamic_cast<ASTNodeExpressionCall const *>( r.expression.get( ) ),
						         "RETURN needs a value" );
						r.gives_nothing = true;
						ctx->saw_return_without_value = true;
						return;
					}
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
					return c and is_constant_integer( value_of( c ) );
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

			/// Whether e is a reflection query that gave a value
			[[nodiscard]] static bool is_reflection( ASTNodeExpression const &e ) {
				auto const *x = &e;
				while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( x ) ) {
					x = b->expression.get( );
				}
				auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( x );
				return r and r->value;
			}

			/// The value of a checked Boolean expression when it is known from types
			/// alone: IS, and NOT, AND, OR and XOR whose value IS decides
			[[nodiscard]] static std::optional<bool>
			known_from_types( ASTNodeExpression const &e ) {
				if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( &e ); is ) {
					if( is->any_variable ) {
						return std::nullopt;
					}
					return is->result;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return known_from_types( *b->expression );
				}
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    call and call->known_from_types ) {
					return call->constant_result;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					// std.refl.hasmember
					auto const *v = dynamic_cast<ASTNodeExpressionValueBoolean const *>( r->value.get( ) );
					return v ? std::optional<bool>( v->value ) : std::nullopt;
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				    op ) {
					if( op->static_value ) {
						return op->static_value;
					}
					// A comparison with a reflection query, such as
					// std.refl.typename( x ) = "Point"
					if( op->left and op->right and is_one_of( op->identifier, { "=", "<>", "<", "<=", ">", ">=" } ) and
					    ( is_reflection( *op->left ) or is_reflection( *op->right ) ) ) {
						if( auto const v = constant_value( e ); v ) {
							return std::get<bool>( *v );
						}
					}
				}
				return std::nullopt;
			}

			/// A value the compiler works out: a Boolean, an integer or text
			using constant = std::variant<bool, __int128, std::string>;

			/// The value of a checked expression when it is a constant: literals,
			/// The literal of an array CONST that e names, or null
			[[nodiscard]] static ASTNodeExpressionArrayLiteral const *constant_array( ASTNodeExpression const &e ) {
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e );
				auto const *c = id ? dynamic_cast<ASTNodeStatementConst const *>( id->declaration ) : nullptr;
				if( c ) {
					(void)value_of( c );
				}
				if( not c or not c->value->checked_type or not is_fixed_array( c->value->checked_type ) ) {
					return nullptr;
				}
				auto const *v = c->value.get( );
				while( true ) {
					if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( v ); b ) {
						v = b->expression.get( );
					} else if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( v ); cv ) {
						v = cv->expression.get( );
					} else {
						break;
					}
				}
				return dynamic_cast<ASTNodeExpressionArrayLiteral const *>( v );
			}

			/// CONSTs, and comparisons of them.  Boolean operators are in
			/// constant_condition
			[[nodiscard]] static std::optional<constant>
			constant_value( ASTNodeExpression const &e ) {
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e ); v ) {
					return constant( v->value );
				}
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e );
				    call and call->constant_result ) {
					return constant( *call->constant_result );
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueInteger const *>( &e );
				    v and ( v->size( ) < 128 or v->is_signed( ) or v->raw_value( ) >> 127U == 0 ) ) {
					// A constant holds up to the highest Int128
					auto const raw = v->raw_value( );
					// raw_value is sign extended for signed types
					return constant( v->is_signed( ) ? static_cast<__int128>( raw )
					                                 : static_cast<__int128>( raw & ~daw::uint128_t( 0 ) ) );
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueString const *>( &e ); v ) {
					// Text is compared by Unicode's canonical equivalence, which for
					// ASCII is comparing the bytes.  Other text is compared when the
					// program runs
					if( not v->is_ascii ) {
						return std::nullopt;
					}
					return constant( v->units );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_value( *b->expression );
				}
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueEnum const *>( &e ); v and v->decl and active ) {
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
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					return constant_value( *r->value );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration ); c ) {
						return constant_value( value_of( c ) );
					}
					return std::nullopt;
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e ); ix ) {
					// An element of an array CONST at constant indices
					if( auto const *a = constant_array( *ix->target ); a ) {
						auto const t = a->checked_type;
						auto flat = __int128{ 0 };
						for( std::size_t n = 0; n < ix->indices.size( ) and n < t->extents.size( ); ++n ) {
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
						return constant_value( *a->leaves( )[static_cast<std::size_t>( flat )] );
					}
					return std::nullopt;
				}
				if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( &e );
				    mc and mc->array_method == ArrayMethod::Size and mc->params.empty( ) and
				    mc->object->checked_type and is_fixed_array( mc->object->checked_type ) ) {
					// A fixed array's size is part of its type
					return constant( static_cast<__int128>( fixed_count( mc->object->checked_type ) ) );
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( op and not op->left and not op->target and op->identifier == "-" and op->checked_type and
				    is_integer( op->checked_type ) ) {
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
					if( not result and x.checked_type and x.checked_type->display_name( ) == "Int64" ) {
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
			[[nodiscard]] std::optional<std::string> constant_text( ASTNodeExpression const &e ) const {
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueString const *>( &e ); v ) {
					return v->units;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_text( *b->expression );
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					return constant_text( *r->value );
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c ? constant_text( value_of( c ) ) : std::nullopt;
				}
				auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( &e );
				if( op and op->identifier == "+" and op->left and op->right and
				    op->left->checked_type == prog.string_type and op->right->checked_type == prog.string_type ) {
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
			[[nodiscard]] static std::optional<bool>
			constant_condition( ASTNodeExpression const &e ) {
				if( auto const *v = dynamic_cast<ASTNodeExpressionValueBoolean const *>( &e );
				    v ) {
					return v->value;
				}
				if( auto const *i = dynamic_cast<ASTNodeIdentifier const *>( &e ); i ) {
					auto const *c = dynamic_cast<ASTNodeStatementConst const *>( i->declaration );
					return c ? constant_condition( value_of( c ) ) : std::nullopt;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					return constant_condition( *b->expression );
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( &e ); r and r->value ) {
					return constant_condition( *r->value );
				}
				if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( &e ); call ) {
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
					message = std::format( "{}: {}", context_label( *ctx->function ), message );
				}
				for( auto const &w : prog.warnings ) {
					if( w.message == message ) {
						return;
					}
				}
				prog.warnings.push_back( warning{ std::move( message ), impl::error_location } );
			}

			/// A statement that is a call, whose result nothing takes.  Each is warned
			/// of once, however many copies of a generic function have it
			void warn_ignored_result( ASTNodeExpression const &e ) {
				if( e.is_discarded or in_prelude_file( e ) ) {
					return;
				}
				auto const *call = &e;
				while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( call ) ) {
					call = b->expression.get( );
				}
				auto name = std::string( );
				if( auto const *f = dynamic_cast<ASTNodeExpressionFunctionCall const *>( call ); f ) {
					name = f->identifier;
				} else if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( call ); m ) {
					name = m->method;
				} else if( not dynamic_cast<ASTNodeExpressionCall const *>( call ) ) {
					return;
				}
				auto message = std::format( "The result of {} is ignored.  Write _ = in front of the call if that is meant",
				                            name.empty( ) ? std::string( "this call" ) : name );
				auto const where = impl::error_location;
				for( auto const &w : prog.warnings ) {
					if( w.where.file == where.file and w.where.line == where.line and w.message == message ) {
						return;
					}
				}
				prog.warnings.push_back( warning{ std::move( message ), where } );
			}

			/// A CASE value in a SWITCH on types
			[[nodiscard]] TypePtr case_type( ASTNodeSwitchCaseValue &v ) {
				fail_if( static_cast<bool>( v.last ), "A CASE of types cannot be a range" );
				if( auto *name = dynamic_cast<ASTNodeExpressionTypeName *>( v.first.get( ) ); name ) {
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
			void check_switch_typeof( ASTNodeStatementSwitch &sw ) {
				auto const t = check_expr( *sw.expression, nullptr );
				fail_if( not t, "TYPEOF needs an expression with a value" );
				sw.chosen = sw.cases.size( );
				auto seen = std::set<TypePtr>( );
				for( std::size_t n = 0; n < sw.cases.size( ); ++n ) {
					for( auto &v : sw.cases[n]->values ) {
						auto const ct = case_type( *v );
						fail_if( not seen.insert( ct ).second,
						         std::format( "{} is in more than one CASE", type_name( ct ) ) );
						if( ct == t ) {
							sw.chosen = n;
						}
					}
				}
				auto chosen = sw.chosen < sw.cases.size( ) ? std::move( sw.cases[sw.chosen]->body )
				                                           : std::move( sw.default_body );
				sw.cases.clear( );
				sw.default_body = std::move( chosen );
				if( sw.default_body ) {
					check_stmt( *sw.default_body );
				}
			}

			/// SWITCH on an Any: the CASEs are types, and a CASE with one type sees the
			/// variable as that type
			void check_switch_any( ASTNodeStatementSwitch &sw ) {
				sw.any_variable = any_variable( *sw.expression );
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( sw.expression.get( ) );
				fail_if( not sw.any_variable or not id, "Unexpected Any that is not a CATCH variable" );
				auto seen = std::set<TypePtr>( );
				for( auto &c : sw.cases ) {
					for( auto &v : c->values ) {
						v->type = case_type( *v );
						fail_if( not seen.insert( v->type ).second,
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
			[[nodiscard]] ASTNodeStatementFunctionUser const *
			switch_operator( std::string const &name, ASTNodeExpression *left,
			                 ASTNodeExpression *right, TypePtr t ) {
				auto *f = resolve_call( name, true, { left, right }, nullptr );
				fail_if( f->checked_result_type != prog.types.get( "Boolean" ),
				         std::format( "SWITCH on a {} needs OPERATOR {} to give a Boolean", type_name( t ),
				                      name ) );
				return f;
			}

			/// SWITCH on an ENUM: without a DEFAULT, the CASEs must have all of its
			/// values, so that adding one shows each SWITCH that needs it
			void check_switch_enum( ASTNodeStatementSwitch &sw, TypePtr t ) {
				auto const &decl = *t->enum_decl;
				number_enum( decl );
				auto seen = std::vector<bool>( decl.values.size( ), false );
				bool all_constant = true;
				auto number_of = [&]( ASTNodeExpression &e ) -> std::optional<__int128> {
					require_convertible( check_expr( e, t ), t, "A CASE value" );
					auto const c = constant_value( e );
					all_constant = all_constant and c.has_value( );
					return c ? std::optional<__int128>( std::get<__int128>( *c ) ) : std::nullopt;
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
							fail_if( seen[n], std::format( "{}.{} is in more than one CASE", decl.name, decl.values[n].name ) );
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
							missing += std::format( "{}{}.{}", missing.empty( ) ? "" : ", ", decl.name, decl.values[n].name );
						}
					}
					fail_if( not missing.empty( ),
					         std::format( "SWITCH on ENUM {} has no CASE for {}.  Add {}, or a DEFAULT", decl.name, missing,
					                      std::count( seen.begin( ), seen.end( ), false ) == 1 ? "it" : "them" ) );
					sw.exhaustive = true;
				}
				sw.constant_cases = all_constant;
				choose_constant_case( sw );
			}

			void check_switch( ASTNodeStatementSwitch &sw ) {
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
				if( not is_numeric( t ) and not is_boolean( t ) ) {
					// Compared with its OPERATOR =, and a range with OPERATOR <=
					for( auto &c : sw.cases ) {
						for( auto &v : c->values ) {
							fail_if( not check_expr( *v->first, t ), "A CASE value needs a value" );
							v->equals = switch_operator( "=", sw.expression.get( ), v->first.get( ), t );
							if( v->last ) {
								fail_if( not check_expr( *v->last, t ), "A CASE value needs a value" );
								v->at_least = switch_operator( "<=", v->first.get( ), sw.expression.get( ), t );
								v->at_most = switch_operator( "<=", sw.expression.get( ), v->last.get( ), t );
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
			void choose_constant_case( ASTNodeStatementSwitch &sw ) {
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
						if( chosen == sw.cases.size( ) and *first <= *value and *value <= *last ) {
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
			void check_foreach_class( ASTNodeStatementLoopForEach &fe, class_info &ci ) {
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
				auto const needs = std::format( "FOREACH over CLASS {} needs FUNCTION size( ) AS "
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
					if( not getter and
					    ( not param.type or implicitly_convertible( int64, param.checked_type ) ) ) {
						getter = f;
					}
				}
				fail_if( not getter, needs );
				check_access( getter->access, ci, std::format( "OPERATOR [] of {}", name ) );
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

			void check_var( ASTNodeStatementVar &v ) {
				auto const &name = v.identifier->identifier_name;
				TypePtr t = v.type ? resolve_type( *v.type ) : nullptr;
				if( v.alignment ) {
					v.requested_alignment = check_alignment( *v.alignment, "Local alignment" );
				}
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
				if( auto *ci = class_of( prog.types.in_place( t ) ); ci ) {
					ensure_members( *ci );
					fail_if( not v.rhs and not ci->has_default_constructor,
					         std::format( "VAR {} needs a value, as CLASS {} has no constructor "
					                      "that takes no arguments",
					                      name, ci->decl->name ) );
					ensure_lifetime( *ci, not v.rhs );
				}
				v.checked_type = t;
				require_unsafe_for( t );
				declare( name, &v );
			}

			/// Whether n has a RETURN, or a BREAK or CONTINUE that is not inside a
			/// loop in n, which would leave a FINALLY.  With value_only, only a RETURN
			/// of a value counts, when in_loop is set
			[[nodiscard]] static bool leaves( ASTNode const *n, bool in_loop, bool value_only = false ) {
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
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					return leaves( i->true_block.get( ), in_loop, value_only ) or leaves( i->false_block.get( ), in_loop, value_only );
				}
				if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					return leaves( l->loop_body.get( ), true, value_only ) or leaves( l->step_body.get( ), true, value_only );
				}
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					return leaves( fe->loop_body.get( ), true, value_only );
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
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
					return leaves( t->body.get( ), in_loop, value_only ) or leaves( t->finally_body.get( ), in_loop, value_only );
				}
				return false;
			}

			void check_try( ASTNodeStatementTry &t ) {
				check_stmt( *t.body );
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
						fail_if( not seen.insert( ct ).second,
						         std::format( "There are two CATCH blocks for {}", type_name( ct ) ) );
						c->checked_type = ct;
						c->variable_type = ct;
					} else {
						// Without a type, or AS Any, it catches anything, and its variable
						// is an Any
						catches_all = true;
						c->variable_type = prog.types.get( "Any" );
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
					fail_if( leaves( t.finally_body.get( ), false ),
					         "A FINALLY cannot RETURN, or BREAK or CONTINUE out of it, as it also "
					         "runs while an error leaves" );
					// THROW without a value in a FINALLY has no error to throw
					auto saved = std::exchange( ctx->catches, { } );
					check_stmt( *t.finally_body );
					ctx->catches = std::move( saved );
				}
			}

			void check_throw( ASTNodeStatementThrow &t ) {
				if( not t.value ) {
					fail_if( ctx->catches.empty( ), "THROW without a value is only allowed inside a CATCH" );
					t.rethrows = ctx->catches.back( );
					return;
				}
				any_allowed = t.value.get( );
				auto const thrown = check_expr( *t.value, nullptr );
				fail_if( not thrown, "THROW needs a value" );
				fail_if( holds_captures( thrown ),
				         "A lambda that captures variables cannot be thrown, as it refers to them" );
				if( is_any( thrown ) ) {
					// The original error, with its type, as THROW without a value in
					// its CATCH
					t.rethrows = dynamic_cast<ASTNodeCatch const *>( any_variable( *t.value ) );
					fail_if( not t.rethrows, "Unexpected Any that is not a CATCH variable" );
					return;
				}
				auto &types = prog.thrown_types;
				if( std::find( types.begin( ), types.end( ), thrown ) == types.end( ) ) {
					types.push_back( thrown );
				}
			}

			ASTNodeExpression const *statement_expression = nullptr;

			// Only the declaration immediately before this statement may defer
			// initialization.  No expression evaluating a bound may read an element
			// or run user code while the prefix and suffix are still uninitialized.
			void check_write_promise( ASTNodeExpressionFunctionCall const &call, ASTNode const *previous ) {
				auto const *var = dynamic_cast<ASTNodeStatementVar const *>( previous );
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( call.params[0].get( ) );
				auto *create = var ? dynamic_cast<ASTNodeExpressionIndex *>( var->rhs.get( ) ) : nullptr;
				fail_if( not create or not create->created_element or not id or id->declaration != var,
				         "std.optimization.will_write_promise must immediately follow VAR of the same array made with T[count]" );
				for( auto n : { 1U, 2U } ) {
					auto const *arg = call.params[n].get( );
					auto const *method = dynamic_cast<ASTNodeExpressionMethodCall const *>( arg );
					auto const *object = method ? dynamic_cast<ASTNodeIdentifier const *>( method->object.get( ) ) : nullptr;
					fail_if( not is_untyped_literal( *arg ) and not dynamic_cast<ASTNodeIdentifier const *>( arg ) and
					           not( object and object->declaration == var and method->array_method == ArrayMethod::Size and
					                method->params.empty( ) ),
					         "A will_write_promise bound must be an integer literal, a name or the array's size()" );
				}
				create->deferred_initialization = true;
			}

			void check_stmt( ASTNode &n, ASTNode const *preceding = nullptr ) {
				checked_expressions.clear( );
				auto const here = impl::location_scope( n.line, n.file );
				if( auto *p = dynamic_cast<ASTNodeBlock *>( &n ); p ) {
					ctx->scopes.emplace_back( );
					ASTNode const *previous = nullptr;
					for( auto &item : p->body ) {
						auto const at_item = impl::location_scope( item->line, item->file );
						if( auto *fe = dynamic_cast<ASTNodeStatementLoopForEach *>( item.get( ) ); fe ) {
							if( auto *r = dynamic_cast<ASTNodeExpressionReflection *>( fe->group.get( ) );
							    r and ( r->query == "members" or r->query == "member_functions" ) ) {
								// Copies of the body, one per member, replace the loop
								auto copies = unroll_reflection( *fe, *r );
								copies->line = item->line;
								copies->file = item->file;
								item = std::move( copies );
							}
						}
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
						check_stmt( *item, previous );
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
					                                    "not {}{}",
					                                    type_name( c ),
					                                    is_mask( c ) ? ".  std.simd.any and std.simd.all "
					                                                   "test a mask's lanes"
					                                                 : "" ) );
					auto const *test = p->condition.get( );
					while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( test ) ) {
						test = b->expression.get( );
					}
					if( auto const *is = dynamic_cast<ASTNodeExpressionIsType const *>( test );
					    is and is->any_variable ) {
						// IF e IS T, where e is an Any: e has type T in the true branch
						auto const *id = dynamic_cast<ASTNodeIdentifier const *>( is->expression.get( ) );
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
						         std::format( "FOREACH needs an array, or a CLASS with FUNCTION size( ) "
						                      "AS Int64 and OPERATOR []( index AS Int64 ), not a {}",
						                      type_name( t ) ) );
						// Every element, with the last index changing fastest
						p->element_type = prog.types.element_of( t );
					}
					// A group reached through an element of a class is a copy, so the
					// loop keeps it
					auto const *root = lvalue_root( *p->group );
					p->group_is_variable = root and
					                       not dynamic_cast<ASTNodeStatementConst const *>( root ) and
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
					auto &s = ctx ? ctx->scopes.back( ) : globals;
					auto const *named = dynamic_cast<ASTNodeExpressionTypeName const *>( p->aliased_to.get( ) );
					if( named and named->rank == 0 and not named->element and not named->outer and not named->computed and named->type_args.empty( ) and
					    not find_type( named->identifier, 0 ) ) {
						// Not a type, so a function.  At the top level, the functions are
						// not known yet, so it is checked once they are
						s.function_aliases.emplace_back( p->identifier->identifier,
						                                 function_alias( named->identifier ) );
						if( ctx ) {
							check_function_alias( p->identifier->identifier, s.function_aliases.back( ).second );
						}
						return;
					}
					auto t = resolve_type( *p->aliased_to );
					s.aliases.emplace_back( p->identifier->identifier, t );
					return;
				}
				if( auto *p = dynamic_cast<ASTNodeStatementConst *>( &n ); p ) {
					// A class's CONST can use the class's others by name
					auto saved_owner = std::exchange( const_owner, p->owner.empty( ) ? const_owner : p->owner );
					auto t = check_expr( *p->value, nullptr );
					const_owner = std::move( saved_owner );
					fail_if( not t, std::format( "CONST {} needs a value", p->name ) );
					if( t == prog.types.get( "Int64" ) and not plain_constant( *p->value ) ) {
						if( auto const known = constant_extent( *p->value ); known ) {
							// Simple enough to not need code
							auto literal = daw::make_unique<ast::ASTNodeExpressionValueInt64>( static_cast<std::int64_t>( *known ) );
							literal->checked_type = t;
							literal->line = p->value->line;
							literal->file = p->value->file;
							p->value = std::move( literal );
						}
					}
					// A value that is not already a constant is worked out now
					bool const constant = t == prog.string_type            ? constant_text( *p->value ).has_value( )
					                      : is_array( t ) or is_fixed_array( t ) ? constant_array_literal( *p->value )
					                                                             : plain_constant( *p->value );
					if( not constant and options and options->evaluate ) {
						// Worked out when its value is needed, or with the others at the
						// end.  What stops it is an error now
						(void)evaluable( *p->value, t, std::format( "CONST {}", p->name ), false );
						pending_constants.push_back(
						  pending_constant{ p, t, ctx ? ctx->function : nullptr, impl::error_location } );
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
					if( auto const *call = dynamic_cast<ASTNodeExpressionFunctionCall const *>( p );
					    call and call->target and call->target->intrinsic == "will_write_promise" ) {
						check_write_promise( *call, preceding );
					}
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
				fail_if( static_cast<bool>( m.where ), "Main cannot have a WHERE" );
				fail_if( m.is_macro, "Main cannot be a MACRO, as it is where the program starts" );
				// Main( ) takes no arguments, and can leave out its result to exit
				// with 0
				bool const params_ok =
				  m.params.empty( ) or
				  ( m.params.size( ) == 1 and m.params[0]->type and
				    m.params[0]->checked_type == prog.types.get( "String", 1 ) and
				    not m.params[0]->is_mutable );
				bool const result_ok =
				  m.checked_result_type == prog.types.get( "Int32" ) or
				  ( m.params.empty( ) and not m.result_type );
				fail_if( not params_ok or not result_ok,
				         "Main must be FUNCTION Main( ) or FUNCTION Main( args AS String[] ) AS Int32" );
				prog.main = &m;
			}

			/// Only some of what a LIB declaration can say is supported so far
			void check_lib_declaration( ASTNodeStatementDeclare const &d ) const {
				auto unsupported = [&]( bool condition, std::string_view what ) {
					fail_if( condition, std::format( "DECLARE FUNCTION {}: {} not supported yet",
					                                 d.name, what ) );
				};
				auto is_named = []( auto const &type, std::string_view name ) {
					return type and type->identifier == name;
				};
				bool const c_string_result = is_named( d.result_type, "CString" );
				fail_if( c_string_result and not d.result_length.empty( ),
				         std::format( "DECLARE FUNCTION {}: a CString result ends at its 0, so it "
				                      "has no LENGTH",
				                      d.name ) );
				fail_if( d.result_type and d.result_type->rank > 0 and d.result_length.empty( ),
				         std::format( "DECLARE FUNCTION {}: an array result needs LENGTH and the "
				                      "parameter that has its number of elements",
				                      d.name ) );
				fail_if( ( not d.result_type or d.result_type->rank == 0 ) and
				           not c_string_result and
				           ( not d.result_length.empty( ) or not d.free_function.empty( ) ),
				         std::format( "DECLARE FUNCTION {}: LENGTH and FREE only apply to an array "
				                      "or CString result",
				                      d.name ) );
				auto check_type = [&]( auto const &type ) {
					unsupported( is_named( type, "WString" ), "WString is" );
				};
				check_type( d.result_type );
				for( auto const &p : d.params ) {
					check_type( p->type );
					bool const c_string = is_named( p->type, "CString" );
					unsupported( c_string and p->type->rank > 0, "arrays of CString are" );
					fail_if( c_string and p->is_mutable and p->capacity_param.empty( ),
					         std::format( "DECLARE FUNCTION {}: the MUTABLE CString {} needs CAPACITY "
					                      "and the parameter with the number of units C can write",
					                      d.name, p->name ) );
					fail_if( not p->capacity_param.empty( ) and not( c_string and p->is_mutable ),
					         std::format( "DECLARE FUNCTION {}: CAPACITY only applies to a MUTABLE "
					                      "CString, not {}",
					                      d.name, p->name ) );
					fail_if( not p->length_param.empty( ) and c_string and p->is_mutable,
					         std::format( "DECLARE FUNCTION {}: the MUTABLE CString {} has a CAPACITY, "
					                      "not a LENGTH",
					                      d.name, p->name ) );
					fail_if( not p->length_param.empty( ) and not c_string and
					           ( not p->type or p->type->rank == 0 ),
					         std::format( "DECLARE FUNCTION {}: LENGTH applies to an array or CString, "
					                      "not {}",
					                      d.name, p->name ) );
				}
			}

			/// A DECLAREd function as a function with no body, so that calls,
			/// generic instances and code generation treat it like any other
			[[nodiscard]] ASTNodeStatementFunctionUser *
			make_declared( ASTNodeStatementDeclare const &d ) {
				bool const is_lib = d.source == DeclareSource::Lib;
				if( is_lib ) {
					check_lib_declaration( d );
				}
				auto f = daw::make_unique<ASTNodeStatementFunctionUser>( d.name );
				f->line = d.line;
				f->file = d.file;
				auto extra = declared_extra{ d.result_length, d.free_function, { }, { } };
				// A parameter that is another's LENGTH is filled in, so callers do
				// not pass it
				auto lengths = std::map<std::string, std::string>( );
				for( auto const &p : d.params ) {
					if( not p->length_param.empty( ) ) {
						fail_if( lengths.contains( p->length_param ),
						         std::format( "DECLARE FUNCTION {}: {} is the LENGTH of two parameters",
						                      d.name, p->length_param ) );
						lengths[p->length_param] = p->name;
					}
					if( not p->capacity_param.empty( ) ) {
						extra.capacities.emplace_back( p->name, p->capacity_param );
					}
				}
				for( std::size_t position = 0; position < d.params.size( ); ++position ) {
					auto const &p = d.params[position];
					if( auto it = lengths.find( p->name ); it != lengths.end( ) ) {
						fail_if( p->is_mutable,
						         std::format( "DECLARE FUNCTION {}: the LENGTH parameter {} cannot be "
						                      "MUTABLE",
						                      d.name, p->name ) );
						extra.lengths.push_back( { position, p->name, it->second, clone_node( p->type ) } );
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
						fail_if( not is_lib or p->is_mutable or p->by_value or p->default_value,
						         std::format( "DECLARE FUNCTION {}: CFUNCTION is a read-only parameter of a LIB "
						                      "function with no default value, not {}",
						                      d.name, p->name ) );
						param->callback = p->callback->clone( );
						f->params.push_back( std::move( param ) );
						continue;
					}
					fail_if( p->by_value and ( not is_lib or p->is_mutable or not p->type or
					                           p->type->rank > 0 ),
					         std::format( "DECLARE FUNCTION {}: BYVALUE applies to a read-only class "
					                      "parameter of a LIB function, not {}",
					                      d.name, p->name ) );
					if( is_lib and param->type->identifier == "CString" ) {
						param->type = daw::make_unique<ASTNodeExpressionTypeName>( "String", 0U );
						param->is_c_string = true;
					}
					f->params.push_back( std::move( param ) );
				}
				fail_if( not lengths.empty( ),
				         std::format( "DECLARE FUNCTION {}: there is no parameter {} to be the LENGTH "
				                      "of {}",
				                      d.name, lengths.empty( ) ? "" : lengths.begin( )->first,
				                      lengths.empty( ) ? "" : lengths.begin( )->second ) );
				f->result_type = clone_node( d.result_type );
				if( is_lib and f->result_type and f->result_type->identifier == "CString" ) {
					f->result_type = daw::make_unique<ASTNodeExpressionTypeName>( "String", 0U );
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

			// ************************************************************
			// What functions change
			// ************************************************************
			/// The variable an expression refers to, for working out what a
			/// function changes.  A member's name inside a member function is self,
			/// which is the function itself
			[[nodiscard]] ASTNode const *changed_root( ASTNodeExpression const *e,
			                                         ASTNodeStatementFunctionUser const &self ) const {
				if( not e ) {
					return nullptr;
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
					if( prog.member_of.contains( id->declaration ) ) {
						// Changing a CACHE VAR does not change its object
						if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( id->declaration );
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
					return id->declaration;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); m ) {
					if( m->declaration and m->declaration->is_cache ) {
						return nullptr;
					}
					return changed_root( m->object.get( ), self );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e );
				    ix and not ix->created_element ) {
					return changed_root( ix->target.get( ), self );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ); b ) {
					return changed_root( b->expression.get( ), self );
				}
				return nullptr;
			}

			template<typename Args>
			[[nodiscard]] bool passes_mutable( ASTNodeStatementFunctionUser const *target,
			                                   Args const &args, ASTNode const *root,
			                                   ASTNodeStatementFunctionUser const &self ) const {
				if( not target ) {
					return false;
				}
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
					// A Handle that is worked out from one of root is to its memory too
					if( of_memory ? target->params[n]->changes_memory and handle_of( &*args[n], root, self )
					              : target->params[n]->is_mutable and changed_root( &*args[n], self ) == root ) {
						return true;
					}
				}
				return false;
			}

			/// Whether calling f changes the object it is called on, or, for
			/// of_memory, memory that it refers to
			[[nodiscard]] bool changes_self( ASTNodeStatementFunctionUser const *f ) const {
				return f and ( of_memory ? f->changes_memory : f->mutates_me );
			}

			using node_set = std::set<ASTNode const *>;

			/// The variables that a Handle, or an object with one in it, is of or is
			/// worked out from
			[[nodiscard]] node_set handle_roots( ASTNodeExpression const *e,
			                                     ASTNodeStatementFunctionUser const &self ) const {
				e = strip_brackets( e );
				if( not e ) {
					return { };
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( e ); c ) {
					if( c->object_call ) {
						return handle_roots( c->object_call.get( ), self );
					}
					if( c->constructs and not c->target ) {
						// The implicit copy
						return c->params.size( ) == 1 ? copied_roots( c->params.front( ).get( ), self ) : node_set{ };
					}
					if( not c->target ) {
						return { };
					}
					if( c->constructs ) {
						return handles_out( *c->target, objects_from, { }, c->params, self );
					}
					if( is_one_of( c->target->intrinsic, { "handle_offset", "array_handle", "array_own_handle", "take_value" } ) ) {
						return handle_roots( c->params.front( ).get( ), self );
					}
					return handles_out( *c->target, results_from, own_object( *c, self ), c->params, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( e ); c ) {
					if( c->object_call ) {
						return handle_roots( c->object_call.get( ), self );
					}
					if( c->array_method == ArrayMethod::Slice ) {
						return copied_roots( c->object.get( ), self );
					}
					auto const object = handle_roots( c->object.get( ), self );
					// Other methods of an array, such as pop, give its elements
					return c->target ? handles_out( *c->target, results_from, object, c->params, self ) : object;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( e ); c ) {
					if( c->object_call ) {
						return handle_roots( c->object_call.get( ), self );
					}
					// An array, each element of which is made from the arguments
					if( c->constructor ) {
						return handles_out( *c->constructor, objects_from, { }, c->params, self );
					}
					return c->params.size( ) == 1 ? copied_roots( c->params.front( ).get( ), self ) : node_set{ };
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( e ); op ) {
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
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( e ); cv ) {
					auto const args = std::vector<ASTNodeExpression const *>{ cv->expression.get( ) };
					if( cv->target ) {
						return handles_out( *cv->target, results_from, handle_roots( args.front( ), self ),
						                    std::vector<ASTNodeExpression const *>( ), self );
					}
					if( cv->function ) {
						return handles_out( *cv->function, results_from, { }, args, self );
					}
					if( cv->constructor ) {
						return handles_out( *cv->constructor, objects_from, { }, args, self );
					}
					return copied_roots( args.front( ), self );
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( e ); a ) {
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
			[[nodiscard]] static node_set own_object( ASTNodeExpressionFunctionCall const &c,
			                                          ASTNodeStatementFunctionUser const &self ) {
				return c.target and c.target->owner and not c.constructs ? node_set{ &self } : node_set{ };
			}

			/// What a call of f gives out the Handles of, through what out has for
			/// place, in terms of the caller's variables: object is what f is called
			/// on
			template<typename Args>
			[[nodiscard]] node_set handles_out( ASTNodeStatementFunctionUser const &f,
			                                    std::map<ASTNode const *, node_set> const &out, node_set const &object,
			                                    Args const &args, ASTNodeStatementFunctionUser const &self,
			                                    ASTNode const *place = nullptr ) const {
				auto result = node_set( );
				auto const found = out.find( place ? place : &f );
				if( found == out.end( ) ) {
					return result;
				}
				for( auto const *v : handle_sources( found->second ) ) {
					if( v == &f ) {
						result.insert( object.begin( ), object.end( ) );
					} else if( capture_sources.contains( v ) ) {
						result.insert( v );
					}
					for( std::size_t n = 0; n < args.size( ) and n < f.params.size( ); ++n ) {
						if( v == f.params[n].get( ) and v != place ) {
							result.merge( handle_roots( &*args[n], self ) );
						}
					}
				}
				return result;
			}

			/// Whether a Handle is one of root, or is worked out from one, also
			/// through other variables and functions.  The order that variables are
			/// given values in does not matter
			[[nodiscard]] bool handle_of( ASTNodeExpression const *e, ASTNode const *root,
			                              ASTNodeStatementFunctionUser const &self ) const {
				return handle_sources( handle_roots( e, self ) ).contains( root );
			}

			/// Variables, and all those whose Handles they can hold
			[[nodiscard]] node_set handle_sources( node_set const &variables ) const {
				auto result = node_set( );
				auto next = std::vector<ASTNode const *>( variables.begin( ), variables.end( ) );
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
			[[nodiscard]] node_set copied_roots( ASTNodeExpression const *value,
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
					if( not id or not dynamic_cast<ASTNodeStatementVar const *>( changed_root( id, self ) ) ) {
						return { };
					}
				}
				return handle_roots( value, self );
			}

			/// Finds what the variables in n are given Handles from, and what self
			/// returns them from.  Returns whether it found more than before
			bool find_handles( ASTNode const *n, ASTNodeStatementFunctionUser const &self ) {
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
				auto call = [&]( ASTNodeStatementFunctionUser const *target, ASTNode const *on, node_set const &object,
				                 auto const &args ) {
					if( target and target->intrinsic == "swap" and args.size( ) == 2 ) {
						given( changed_root( &*args[0], self ), handle_roots( &*args[1], self ) );
						given( changed_root( &*args[1], self ), handle_roots( &*args[0], self ) );
						return;
					}
					if( target and on ) {
						given( on, handles_out( *target, objects_from, object, args, self ) );
					}
					for( std::size_t p = 0; target and p < args.size( ) and p < target->params.size( ); ++p ) {
						if( target->params[p]->is_mutable ) {
							given( changed_root( &*args[p], self ),
							       handles_out( *target, handles_from, object, args, self, target->params[p].get( ) ) );
						}
					}
				};
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					for( auto const &item : b->body ) {
						visit( item );
					}
				} else if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					visit( v->rhs );
					given( v, copied_roots( v->rhs.get( ), self ) );
				} else if( auto const *a = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n ); a ) {
					visit( a->right );
					given( changed_root( a->left.get( ), self ), copied_roots( a->right.get( ), self ) );
				} else if( auto const *ret = dynamic_cast<ASTNodeStatementReturn const *>( n ); ret ) {
					visit( ret->expression );
					add( results_from, &self, copied_roots( ret->expression.get( ), self ) );
				} else if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					visit( i->condition );
					if( not i->static_condition or *i->static_condition ) {
						visit( i->true_block );
					}
					if( not i->static_condition or not *i->static_condition ) {
						visit( i->false_block );
					}
				} else if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					visit( l->loop_body );
					visit( l->step_body );
				} else if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					visit( fe->group );
					visit( fe->loop_body );
				} else if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
					visit( sw->expression );
					for( auto const &c : sw->cases ) {
						visit( c->body );
					}
					visit( sw->default_body );
				} else if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					visit( t->body );
					for( auto const &c : t->catches ) {
						visit( c->body );
					}
					visit( t->finally_body );
				} else if( auto const *br = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); br ) {
					visit( br->expression );
				} else if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
					visit( op->left );
					visit( op->right );
				} else if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); fc ) {
					if( fc->object_call ) {
						visit( fc->object_call );
					} else {
						for( auto const &p : fc->params ) {
							visit( p );
						}
						auto const object = own_object( *fc, self );
						call( fc->target, object.empty( ) ? nullptr : &self, object, fc->params );
					}
				} else if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); mc ) {
					if( mc->object_call ) {
						visit( mc->object_call );
					} else {
						visit( mc->object );
						for( auto const &p : mc->params ) {
							visit( p );
							if( changes_array( mc->array_method ) ) {
								// Such as append
								given( changed_root( mc->object.get( ), self ), copied_roots( p.get( ), self ) );
							}
						}
						call( mc->target, changed_root( mc->object.get( ), self ),
						      handle_roots( mc->object.get( ), self ), mc->params );
					}
				} else if( auto const *oc = dynamic_cast<ASTNodeExpressionCall const *>( n ); oc ) {
					visit( oc->object_call );
					for( auto const &p : oc->params ) {
						visit( p );
					}
				}
				return more;
			}

			/// Whether a type is a Handle or has one in it, and whether it, or
			/// anything in it, has a copy constructor
			[[nodiscard]] std::pair<bool, bool> handle_facts( TypePtr t ) const {
				auto const [it, is_new] = handle_types.try_emplace( t );
				if( is_new ) {
					// The members of every type are known by now, so nothing is changed
					auto &checker = const_cast<std::remove_cvref_t<decltype( *this )> &>( *this );
					it->second = { checker.any_held( t, []( TypePtr held, class_info const * ) { return is_handle( held ); } ),
					               checker.any_held( t, []( TypePtr, class_info const *ci ) {
						               return ci and ci->copy_constructor;
					               } ) };
				}
				return it->second;
			}

			/// Whether a call writes to the memory that a Handle of root refers to:
			/// storing and copying to it, and a C function with no result, such as
			/// free, that is given it.  One with a result may only read it
			[[nodiscard]] bool writes_memory( ASTNodeExpressionFunctionCall const &c, ASTNode const *root,
			                                  ASTNodeStatementFunctionUser const &self ) const {
				if( not c.target ) {
					return false;
				}
				auto const is_store = c.target->intrinsic == "handle_store";
				auto const is_copy = c.target->intrinsic == "copy_to_handle";
				if( is_store or is_copy ) {
					auto const dest = is_store ? 0UL : 1UL;
					return dest < c.params.size( ) and handle_of( c.params[dest].get( ), root, self );
				}
				if( c.target->foreign_name.empty( ) or c.target->checked_result_type ) {
					return false;
				}
				return std::any_of( c.params.begin( ), c.params.end( ), [&]( auto const &p ) {
					return p->checked_type and is_handle( p->checked_type ) and handle_of( p.get( ), root, self );
				} );
			}

			/// Whether n moves the variable of the slice being looked at, or has a
			/// lambda in it that changes the variable, wherever that was made
			[[nodiscard]] bool ends_slice( ASTNode const &n ) const {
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
							if( c.source->declaration == slice_source and prog.moves.contains( c.source.get( ) ) ) {
								return true;
							}
						}
					}
				}
				if( slice_lambdas.empty( ) ) {
					return false;
				}
				auto const found = prog.lambdas_in( e->checked_type );
				return std::any_of( found.begin( ), found.end( ),
				                    [&]( auto const *lc ) { return slice_lambdas.contains( lc ); } );
			}

			/// Whether n can change root: by assigning to it or a member of it,
			/// passing it as a MUTABLE argument, or calling a member function on it
			/// that changes self
			[[nodiscard]] bool changes( ASTNode const *n, ASTNode const *root,
			                            ASTNodeStatementFunctionUser const &self ) const {
				if( not n ) {
					return false;
				}
				if( slice_source and ends_slice( *n ) ) {
					return true;
				}
				if( dynamic_cast<ASTNodeIdentifier const *>( n ) or dynamic_cast<ASTNodeExpressionLambda const *>( n ) ) {
					// A lambda made in this function changes the variables its function
					// changes, wherever it is called
					auto const *e = static_cast<ASTNodeExpression const *>( n );
					if( auto const *lc = lambda_class_of( e->checked_type ); lc ) {
						auto const it = lambda_made_in.find( lc->decl );
						if( it != lambda_made_in.end( ) and it->second == &self ) {
							for( auto const &c : lc->captures ) {
								auto const is_of_root = of_memory ? handle_of( c.source.get( ), root, self )
								                                  : changed_root( c.source.get( ), self ) == root;
								if( is_of_root and lambda_changes( *lc, c.decl.get( ) ) ) {
									return true;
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
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					if( i->static_condition ) {
						return changes( *i->static_condition ? i->true_block.get( )
						                                     : i->false_block.get( ),
						                root, self );
					}
					return changes( i->condition.get( ), root, self ) or
					       changes( i->true_block.get( ), root, self ) or
					       changes( i->false_block.get( ), root, self );
				}
				if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					return changes( l->loop_body.get( ), root, self ) or
					       changes( l->step_body.get( ), root, self );
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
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
					return ( not of_memory and changed_root( a->left.get( ), self ) == root ) or
					       ( of_memory and changes( a->left.get( ), root, self ) ) or
					       changes( a->right.get( ), root, self );
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
					auto args = std::vector<ASTNodeExpression const *>( );
					if( op->left ) {
						args.push_back( op->left.get( ) );
					}
					args.push_back( op->right.get( ) );
					return changes( op->left.get( ), root, self ) or
					       changes( op->right.get( ), root, self ) or
					       passes_mutable( op->target, args, root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c and c->object_call ) {
					return changes( c->object_call.get( ), root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); c and c->object_call ) {
					return changes( c->object_call.get( ), root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c and c->object_call ) {
					return changes( c->object_call.get( ), root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c ) {
					// A member function called by name runs on self
					bool const on_me = c->target and c->target->owner and not c->constructs and
					                   changes_self( c->target ) and root == &self;
					return on_me or ( of_memory and writes_memory( *c, root, self ) ) or any( c->params ) or
					       passes_mutable( c->target, c->params, root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); c ) {
					bool const changes_object =
					  changes_self( c->target ) or ( not of_memory and changes_array( c->array_method ) );
					auto const on_root = [&] {
						return of_memory ? handle_of( c->object.get( ), root, self )
						                 : changed_root( c->object.get( ), self ) == root;
					};
					return ( changes_object and on_root( ) ) or
					       changes( c->object.get( ), root, self ) or any( c->params ) or
					       passes_mutable( c->target, c->params, root, self );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
					return changes( m->object.get( ), root, self );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); b ) {
					return changes( b->expression.get( ), root, self );
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionConvert const *>( n ); c ) {
					return changes( c->expression.get( ), root, self );
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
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
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); a ) {
					return any( a->elements );
				}
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					return changes( fe->group.get( ), root, self ) or
					       changes( fe->loop_body.get( ), root, self );
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					return changes( t->body.get( ), root, self ) or
					       std::any_of( t->catches.begin( ), t->catches.end( ),
					                    [&]( auto const &c ) { return changes( c->body.get( ), root, self ); } ) or
					       changes( t->finally_body.get( ), root, self );
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementThrow const *>( n ); t ) {
					return changes( t->value.get( ), root, self );
				}
				if( auto const *rf = dynamic_cast<ASTNodeExpressionReflection const *>( n ); rf ) {
					return changes( rf->value.get( ), root, self );
				}
				return false;
			}

			/// Whether an array method changes the array
			[[nodiscard]] static bool changes_array( ArrayMethod m ) {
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
			void analyse_memory_changes( ) {
				of_memory = true;
				find_capture_sources( );
				for( auto const &[t, ci] : prog.classes ) {
					auto const made_in = lambda_made_in.find( ci.decl );
					if( made_in != lambda_made_in.end( ) and made_in->second ) {
						for( auto const &c : ci.captures ) {
							handles_from[c.decl.get( )].insert( changed_root( c.source.get( ), *made_in->second ) );
						}
					}
				}
				// What a function gives out can depend on what those that it calls do
				bool changed = true;
				while( changed ) {
					changed = false;
					for( auto const *f : prog.functions ) {
						changed = find_handles( f->body.get( ), *f ) or changed;
					}
				}
				changed = true;
				while( changed ) {
					changed = false;
					capture_changes.clear( );
					for( auto const *cf : prog.functions ) {
						auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
						if( f.owner and not f.changes_memory and changes( f.body.get( ), &f, f ) ) {
							f.changes_memory = true;
							changed = true;
						}
						for( auto &param : f.params ) {
							if( not param->changes_memory and changes( f.body.get( ), param.get( ), f ) ) {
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
			void analyse_changes( ) {
				bool changed = true;
				while( changed ) {
					// A member function that calls one that changes self changes it too,
					// so repeat until nothing more is found
					changed = false;
					capture_changes.clear( );
					for( auto const *cf : prog.functions ) {
						auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
						if( f.owner and not f.mutates_me and changes( f.body.get( ), &f, f ) ) {
							f.mutates_me = true;
							changed = true;
						}
					}
				}
				for( auto const *cf : prog.functions ) {
					auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
					for( auto &param : f.params ) {
						// A changed private copy has no corresponding value at the call site.
						for( auto &c : f.contracts ) {
							if( c.post and not param->is_mutable and
							    std::ranges::find( c.parameters, param.get( ) ) != c.parameters.end( ) and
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

			[[nodiscard]] static bool is_allowed_contract_foreign( ASTNodeStatementFunctionUser const &fn ) {
				return ast::is_system( fn.file ) and
				       is_one_of( fn.foreign_name, { "malloc", "realloc", "free" } );
			}

			[[nodiscard]] static bool is_disallowed_contract_intrinsic( ASTNodeStatementFunctionUser const &fn ) {
				return not fn.asm_template.empty( ) or
				       is_one_of( fn.intrinsic, { "write_line", "write_units", "syscall", "task_new", "task_take" } );
			}

			template<typename OnCallee>
			void for_each_called_function( ASTNode const *n, OnCallee &&on_callee ) {
				if( not n ) {
					return;
				}
				auto recurse = [&]( ASTNode const *child ) {
					for_each_called_function( child, on_callee );
				};
				auto each = [&]( auto const &nodes ) {
					for( auto const &node : nodes ) {
						recurse( node.get( ) );
					}
				};
				auto defaults = [&]( ASTNodeStatementFunctionUser const *fn, std::size_t given ) {
					if( fn ) {
						for( std::size_t i = given; i < fn->params.size( ); ++i ) {
							recurse( fn->params[i]->default_value.get( ) );
						}
					}
				};
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					each( b->body );
					return;
				}
				if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					if( v->rhs ) {
						recurse( v->rhs.get( ) );
					} else if( auto const *ci = class_of( v->checked_type ); ci and ci->default_constructor ) {
						on_callee( ci->default_constructor );
					}
					return;
				}
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					if( i->static_condition ) {
						recurse( *i->static_condition ? i->true_block.get( ) : i->false_block.get( ) );
						return;
					}
					recurse( i->condition.get( ) );
					recurse( i->true_block.get( ) );
					recurse( i->false_block.get( ) );
					return;
				}
				if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					recurse( l->loop_body.get( ) );
					recurse( l->step_body.get( ) );
					return;
				}
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					recurse( fe->group.get( ) );
					on_callee( fe->size_function );
					on_callee( fe->has_function );
					on_callee( fe->getter );
					on_callee( fe->setter );
					recurse( fe->loop_body.get( ) );
					return;
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
					recurse( sw->expression.get( ) );
					for( auto const &sc : sw->cases ) {
						for( auto const &val : sc->values ) {
							recurse( val->first.get( ) );
							recurse( val->last.get( ) );
						}
						recurse( sc->body.get( ) );
					}
					recurse( sw->default_body.get( ) );
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
					recurse( r->expression.get( ) );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( n ); c ) {
					recurse( c->value.get( ) );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementThrow const *>( n ); t ) {
					recurse( t->value.get( ) );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					recurse( t->body.get( ) );
					for( auto const &cc : t->catches ) {
						recurse( cc->body.get( ) );
					}
					recurse( t->finally_body.get( ) );
					return;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); b ) {
					recurse( b->expression.get( ) );
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n ); a ) {
					recurse( a->left.get( ) );
					recurse( a->right.get( ) );
					return;
				}
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); fc ) {
					if( fc->object_call ) {
						recurse( fc->object_call.get( ) );
						return;
					}
					each( fc->params );
					if( fc->target ) {
						on_callee( fc->target );
						defaults( fc->target, fc->params.size( ) );
					} else if( fc->params.empty( ) ) {
						if( auto const *ci = class_of( fc->checked_type ); ci and ci->default_constructor ) {
							on_callee( ci->default_constructor );
						}
					}
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); m ) {
					if( m->object_call ) {
						recurse( m->object_call.get( ) );
						return;
					}
					recurse( m->object.get( ) );
					each( m->params );
					if( m->target ) {
						on_callee( m->target );
						defaults( m->target, m->params.size( ) );
					}
					return;
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
					recurse( op->left.get( ) );
					recurse( op->right.get( ) );
					on_callee( op->target );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
					recurse( m->object.get( ) );
					return;
				}
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n ); cv ) {
					recurse( cv->expression.get( ) );
					on_callee( cv->target );
					on_callee( cv->constructor );
					on_callee( cv->function );
					return;
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
					recurse( ix->target.get( ) );
					each( ix->indices );
					on_callee( ix->getter );
					on_callee( ix->setter );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c ) {
					if( c->object_call ) {
						recurse( c->object_call.get( ) );
						return;
					}
					recurse( c->callee.get( ) );
					each( c->params );
					if( c->constructor ) {
						on_callee( c->constructor );
						defaults( c->constructor, c->params.size( ) );
					}
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); a ) {
					each( a->elements );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( n ); t ) {
					recurse( t->expression.get( ) );
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( n ); r ) {
					recurse( r->value.get( ) );
					return;
				}
				if( auto const *l = dynamic_cast<ASTNodeExpressionLambda const *>( n ); l ) {
					if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
						for( auto const *fn : class_functions( *lc ) ) {
							on_callee( fn );
						}
					}
					return;
				}
			}

			void verify_contract_callee( ASTNodeStatementFunctionUser const *callee,
			                             std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
			                             std::set<ASTNodeStatementFunctionUser const *> &pure_visiting ) {
				if( not callee or pure_ok.contains( callee ) or pure_visiting.contains( callee ) ) {
					return;
				}
				if( auto const it = states.find( callee ); it == states.end( ) or it->second != CheckState::Done ) {
					return;
				}
				fail_if( not callee->foreign_name.empty( ) and not is_allowed_contract_foreign( *callee ),
				         std::format( "Pre and Post cannot call foreign LIB function '{}'", callee->name ) );
				fail_if( is_disallowed_contract_intrinsic( *callee ),
				         std::format( "Pre and Post cannot call '{}' because it performs I/O, system, "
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

			void validate_contract_expr( ASTNodeExpression const *e,
			                             std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
			                             std::set<ASTNodeStatementFunctionUser const *> &pure_visiting ) {
				if( not e ) {
					return;
				}
				auto check_call = [&]( ASTNodeStatementFunctionUser const *callee, bool is_method_on_existing,
				                       std::size_t given_args ) {
					if( not callee ) {
						return;
					}
					fail_if( prog.throws.contains( callee ),
					         std::format( "Pre and Post cannot call '{}' because it can throw", callee->name ) );
					fail_if( is_method_on_existing and callee->mutates_me,
					         std::format( "Pre and Post cannot call '{}' because it mutates its object",
					                      callee->name ) );
					for( auto const &p : callee->params ) {
						fail_if( p->is_mutable,
						         std::format( "Pre and Post cannot call '{}' because it takes a MUTABLE parameter",
						                      callee->name ) );
					}
					verify_contract_callee( callee, pure_ok, pure_visiting );
					for( std::size_t i = given_args; i < callee->params.size( ); ++i ) {
						if( callee->params[i]->default_value ) {
							validate_contract_expr( callee->params[i]->default_value.get( ), pure_ok, pure_visiting );
						}
					}
				};
				if( dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( e ) ) {
					fail( "Pre and Post cannot mutate variables or parameters" );
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ); b ) {
					validate_contract_expr( b->expression.get( ), pure_ok, pure_visiting );
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( e ); r ) {
					validate_contract_expr( r->value.get( ), pure_ok, pure_visiting );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); m ) {
					validate_contract_expr( m->object.get( ), pure_ok, pure_visiting );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( e ); t ) {
					validate_contract_expr( t->expression.get( ), pure_ok, pure_visiting );
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( e ); a ) {
					for( auto const &elem : a->elements ) {
						validate_contract_expr( elem.get( ), pure_ok, pure_visiting );
					}
					return;
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( e ); op ) {
					validate_contract_expr( op->left.get( ), pure_ok, pure_visiting );
					validate_contract_expr( op->right.get( ), pure_ok, pure_visiting );
					if( op->target ) {
						check_call( op->target, op->target->owner != nullptr, op->left ? 2U : 1U );
					}
					return;
				}
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( e ); cv ) {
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
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e ); ix ) {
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
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( e ); m ) {
					if( m->object_call ) {
						validate_contract_expr( m->object_call.get( ), pure_ok, pure_visiting );
						return;
					}
					fail_if( m->array_method != ArrayMethod::None and changes_array( m->array_method ),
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
				if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( e ); fc ) {
					if( fc->object_call ) {
						validate_contract_expr( fc->object_call.get( ), pure_ok, pure_visiting );
						return;
					}
					for( auto const &arg : fc->params ) {
						validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
					}
					if( fc->target ) {
						check_call( fc->target, fc->target->owner != nullptr and not fc->constructs,
						            fc->params.size( ) );
					} else if( fc->params.empty( ) ) {
						if( auto const *ci = class_of( fc->checked_type ); ci and ci->default_constructor ) {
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
				if( auto const *l = dynamic_cast<ASTNodeExpressionLambda const *>( e ); l ) {
					if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
						for( auto const &cap : lc->captures ) {
							fail_if( cap.changed, "Pre and Post cannot mutate variables or parameters" );
						}
						for( auto const *fn : class_functions( *lc ) ) {
							verify_contract_callee( fn, pure_ok, pure_visiting );
						}
					}
					return;
				}
			}

			void check_contract_cycles( ASTNodeStatementFunctionUser const *root ) {
				std::set<ASTNodeStatementFunctionUser const *> visited{ };
				std::vector<ASTNodeStatementFunctionUser const *> worklist{ };
				auto enqueue = [&]( ASTNodeStatementFunctionUser const *callee ) {
					if( not callee ) {
						return;
					}
					fail_if( callee == root,
					         std::format( "Pre and Post of '{}' cannot recursively invoke '{}'",
					                      root->name, root->name ) );
					if( visited.insert( callee ).second ) {
						if( auto const it = states.find( callee ); it != states.end( ) and it->second == CheckState::Done ) {
							worklist.push_back( callee );
						}
					}
				};
				for( auto const &c : root->contracts ) {
					auto const here = impl::location_scope( c.condition->line, c.condition->file );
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

			void validate_contracts( ) {
				std::set<ASTNodeStatementFunctionUser const *> pure_ok{ };
				std::set<ASTNodeStatementFunctionUser const *> pure_visiting{ };
				for( auto const *f : prog.functions ) {
					if( f->contracts.empty( ) ) {
						continue;
					}
					for( auto const &c : f->contracts ) {
						auto const here = impl::location_scope( c.condition->line, c.condition->file );
						validate_contract_expr( c.condition.get( ), pure_ok, pure_visiting );
						for( auto const &arg : c.message_args ) {
							validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
						}
						auto check_old_copyable = [&]( ASTNodeExpressionFunctionCall const *old_call ) {
							if( is_object( old_call->checked_type ) ) {
								fail_if( not type_copyable( old_call->checked_type ),
								         std::format( "old( ) cannot capture {} because it cannot be copied",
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
					if( not ci.decl->invariant_fn or not invariant_checked.contains( ci.decl ) ) {
						continue;
					}
					for( auto const &c : ci.decl->invariant_fn->contracts ) {
						auto const here = impl::location_scope( c.condition->line, c.condition->file );
						validate_contract_expr( c.condition.get( ), pure_ok, pure_visiting );
						for( auto const &arg : c.message_args ) {
							validate_contract_expr( arg.get( ), pure_ok, pure_visiting );
						}
					}
					check_contract_cycles( ci.decl->invariant_fn.get( ) );
				}
			}

			// Moves.  A copy of a variable that is not used again before it is given
			// a new value, or its scope ends, is a move.  Which uses are moves is
			// found by working backwards through each function, keeping the set of
			// variables whose values are still needed: those that are live

			using decl_set = std::set<ASTNode const *>;

			/// A use of a variable, and whether it is in a place that copies it.  A
			/// definition is the variable an assignment gives a whole new value
			struct variable_use {
				ASTNodeIdentifier const *identifier;
				ASTNode const *decl;
				bool copies;
				bool is_definition = false;
			};

			struct move_context {
				/// The variables that can be moved from: the function's local VARs and
				/// the parameters it could own, of class and array types
				decl_set movable{ };
				/// Those of them that a lambda captures, one lambda each.  The lambda
				/// refers to the variable, so only making the lambda can move from it
				decl_set captured{ };
				/// For each loop, innermost last, what is live after it, where BREAK
				/// goes, and at its next iteration, where CONTINUE goes
				std::vector<std::pair<decl_set, decl_set>> loops{ };
				/// Whether each use in a place that copies is a move.  Loops are worked
				/// through until nothing changes, and the last answer is kept
				std::map<ASTNodeIdentifier const *, bool> decisions{ };
				/// The variables given a whole new value by an assignment
				decl_set assigned{ };
				/// The VARs returned, and whether anything else is
				decl_set returned{ };
				bool returns_other = false;
				/// A node the analysis does not know about.  The function then has no
				/// moves, which is always correct
				bool unknown = false;
				/// Variables that a CATCH or FINALLY reads, while in the TRY.  An
				/// error can go there from any call, so they are live throughout
				decl_set pinned{ };
			};

			/// Whether a value of type t is an object.  The type of an expression in
			/// a branch that is never generated can be unknown
			[[nodiscard]] static bool object_type( TypePtr t ) {
				return t and is_object( t );
			}

			[[nodiscard]] static ASTNodeExpression const *strip_brackets( ASTNodeExpression const *e ) {
				while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ) ) {
					e = b->expression.get( );
				}
				return e;
			}

			/// The movable variable an expression is, or null
			[[nodiscard]] static ASTNode const *movable_variable( ASTNodeExpression const *e,
			                                                      move_context const &moving ) {
				auto const *id = dynamic_cast<ASTNodeIdentifier const *>( strip_brackets( e ) );
				return id and moving.movable.contains( id->declaration ) ? id->declaration : nullptr;
			}

			/// Whether an argument for parameter n of f is copied into it
			[[nodiscard]] static bool copied_into( ASTNodeStatementFunctionUser const *f,
			                                       std::size_t n ) {
				return f and n < f->params.size( ) and f->params[n]->is_owned;
			}

			/// The uses of movable variables in an expression, in the order they are
			/// evaluated, and the variables it gives a whole new value.  copies is
			/// whether the expression's value is copied into another place
			void find_uses( ASTNode const *n, bool copies, move_context &moving,
			                std::vector<variable_use> &uses, decl_set &defined ) const {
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
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( n ); id ) {
					if( moving.movable.contains( id->declaration ) ) {
						uses.push_back(
						  { id, id->declaration, copies and not moving.captured.contains( id->declaration ) } );
					}
					return;
				}
				if( auto const *l = dynamic_cast<ASTNodeExpressionLambda const *>( n ); l ) {
					// A lambda that is copied into another place takes its variables
					// with it
					if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
						for( auto const &c : lc->captures ) {
							if( moving.movable.contains( c.source->declaration ) ) {
								uses.push_back( { c.source.get( ), c.source->declaration, copies } );
							}
						}
					}
					return;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); b ) {
					find_uses( b->expression.get( ), copies, moving, uses, defined );
					return;
				}
				if( auto const *a =
				      dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
				    a ) {
					auto const *left = strip_brackets( a->left.get( ) );
					auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( left );
					bool const by_setter = ix and ix->assigned and ix->setter;
					// The value is built first, then the old one is replaced.  x = x
					// is not a move
					bool const self_assignment =
					  movable_variable( left, moving ) and
					  movable_variable( left, moving ) == movable_variable( a->right.get( ), moving );
					find_uses( a->right.get( ),
					           not self_assignment and ( by_setter ? ix->setter->params.back( )->is_owned
					                                               : object_type( a->left->checked_type ) ),
					           moving, uses, defined );
					if( auto const *v = movable_variable( left, moving ); v and moving.captured.contains( v ) ) {
						// A lambda made before sees the new value, so it needs the
						// variable
						moving.assigned.insert( v );
						uses.push_back( { dynamic_cast<ASTNodeIdentifier const *>( left ), v, false } );
					} else if( v ) {
						defined.insert( v );
						moving.assigned.insert( v );
						// It is counted, so that x = x is not a move
						uses.push_back(
						  { dynamic_cast<ASTNodeIdentifier const *>( left ), v, false, true } );
					} else if( by_setter ) {
						find_uses( ix->target.get( ), false, moving, uses, defined );
						each( ix->indices, none );
					} else {
						find_uses( left, false, moving, uses, defined );
					}
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c and c->object_call ) {
					find_uses( c->object_call.get( ), copies, moving, uses, defined );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); c and c->object_call ) {
					find_uses( c->object_call.get( ), copies, moving, uses, defined );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c and c->object_call ) {
					find_uses( c->object_call.get( ), copies, moving, uses, defined );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c ) {
					if( c->constructs and not c->target ) {
						// The implicit copy, Point( p ), or a default
						each( c->params, none );
						return;
					}
					each( c->params, [&]( std::size_t i ) { return copied_into( c->target, i ); } );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); m ) {
					find_uses( m->object.get( ), false, moving, uses, defined );
					switch( m->array_method ) {
					case ArrayMethod::None:
						each( m->params, [&]( std::size_t i ) { return copied_into( m->target, i ); } );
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
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
					auto const last = op->target ? op->target->params.size( ) - 1U : 0U;
					if( op->left ) {
						find_uses( op->left.get( ), copied_into( op->target, 0 ), moving, uses, defined );
					}
					find_uses( op->right.get( ), op->target and copied_into( op->target, last ), moving,
					           uses, defined );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
					find_uses( m->object.get( ), false, moving, uses, defined );
					return;
				}
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n ); cv ) {
					// A conversion to its own type, or {...} AS Type[], is the value
					// itself
					bool const value_copies =
					  cv->constructor ? copied_into( cv->constructor, 0 ) : cv->target ? false : copies;
					find_uses( cv->expression.get( ), value_copies, moving, uses, defined );
					return;
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
					find_uses( ix->target.get( ), false, moving, uses, defined );
					each( ix->indices, none );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c ) {
					// Type[count]( args ) uses the arguments for every element
					find_uses( c->callee.get( ), false, moving, uses, defined );
					each( c->params, none );
					return;
				}
				if( dynamic_cast<ASTNodeExpressionConstantObject const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueEnum const *>( n ) ) {
					// Only literals, which change, move and throw nothing
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); a ) {
					each( a->elements, [&]( std::size_t i ) {
						return object_type( a->elements[i]->checked_type );
					} );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( n ); t ) {
					find_uses( t->expression.get( ), false, moving, uses, defined );
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( n ) ) {
					if( r->query == "alignof" ) {
						find_uses( r->value.get( ), false, moving, uses, defined );
					}
					return;
				}
				if( dynamic_cast<ASTNodeExpressionValueInteger const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueFloat const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueBoolean const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueString const *>( n ) ) {
					return;
				}
				moving.unknown = true;
			}

			/// What is live before a full expression, given what is live after it.
			/// Decides which of its uses that copy are moves: those of a variable
			/// that is not live after it, and is used only once in it.  extra_def is
			/// a VAR the statement declares
			[[nodiscard]] decl_set expression_live( std::vector<ASTNode const *> const &nodes,
			                                        bool copies, decl_set const &after,
			                                        move_context &moving,
			                                        ASTNode const *extra_def = nullptr ) const {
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
						bool const replaced = defined.contains( u.decl ) and not moving.pinned.contains( u.decl );
						moving.decisions[u.identifier] =
						  ( replaced or not after_all.contains( u.decl ) ) and count[u.decl] == 1;
					}
					if( not u.is_definition ) {
						live.insert( u.decl );
					}
				}
				live.insert( moving.pinned.begin( ), moving.pinned.end( ) );
				return live;
			}

			/// What is live before a statement, given what is live after it
			[[nodiscard]] decl_set statement_live( ASTNode const *n, decl_set const &after,
			                                       move_context &moving ) const {
				if( not n ) {
					return after;
				}
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					auto live = after;
					for( auto it = b->body.rbegin( ); it != b->body.rend( ); ++it ) {
						live = statement_live( it->get( ), live, moving );
					}
					return live;
				}
				if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					return expression_live( { v->rhs.get( ) }, object_type( v->checked_type ), after, moving,
					                        v );
				}
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					if( i->static_condition ) {
						return statement_live(
						  *i->static_condition ? i->true_block.get( ) : i->false_block.get( ), after,
						  moving );
					}
					auto branches = statement_live( i->true_block.get( ), after, moving );
					branches.merge( statement_live( i->false_block.get( ), after, moving ) );
					return expression_live( { i->condition.get( ) }, false, branches, moving );
				}
				if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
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
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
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
					return fe->group_is_variable ? head
					                             : expression_live( { fe->group.get( ) }, false, head, moving );
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
					auto bodies = sw->default_body ? statement_live( sw->default_body.get( ), after, moving )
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
				if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
					if( auto const *v = movable_variable( r->expression.get( ), moving );
					    v and dynamic_cast<ASTNodeStatementVar const *>( v ) and not moving.captured.contains( v ) and
					    not holds_captures( static_cast<ASTNodeStatementVar const *>( v )->checked_type ) ) {
						moving.returned.insert( v );
					} else if( r->expression ) {
						moving.returns_other = true;
					}
					bool const object = r->expression and object_type( r->expression->checked_type );
					return expression_live( { r->expression.get( ) }, object, { }, moving );
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementThrow const *>( n ); t ) {
					// What reads a variable after it is a CATCH or FINALLY, whose
					// variables are pinned
					bool const object = t->value and object_type( t->value->checked_type );
					return expression_live( { t->value.get( ) }, object, { }, moving );
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					// What the handlers read, worked out on a copy, so that their
					// decisions are made again below
					auto reads = [&]( ASTNode const *handler, decl_set const &out ) {
						auto scratch = moving;
						return statement_live( handler, out, scratch );
					};
					auto const saved = moving.pinned;
					auto const finally_reads = reads( t->finally_body.get( ), { } );
					moving.pinned.insert( finally_reads.begin( ), finally_reads.end( ) );
					auto const finally_live = statement_live( t->finally_body.get( ), after, moving );
					auto catches_live = decl_set( );
					auto handler_reads = decl_set( finally_reads );
					for( auto const &c : t->catches ) {
						catches_live.merge( statement_live( c->body.get( ), finally_live, moving ) );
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
				if( dynamic_cast<ASTNodeStatementBreak const *>( n ) ) {
					return moving.loops.back( ).first;
				}
				if( dynamic_cast<ASTNodeStatementContinue const *>( n ) ) {
					return moving.loops.back( ).second;
				}
				if( dynamic_cast<ASTNodeStatementAlias const *>( n ) or
				    dynamic_cast<ASTNodeStatementConst const *>( n ) ) {
					return after;
				}
				if( dynamic_cast<ASTNodeExpression const *>( n ) ) {
					return expression_live( { n }, false, after, moving );
				}
				moving.unknown = true;
				return after;
			}

			/// The VARs declared in a block and the blocks inside it
			static void collect_vars( ASTNode const *n, decl_set &vars ) {
				if( not n ) {
					return;
				}
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					for( auto const &item : b->body ) {
						collect_vars( item.get( ), vars );
					}
				} else if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					vars.insert( v );
				} else if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					collect_vars( i->true_block.get( ), vars );
					collect_vars( i->false_block.get( ), vars );
				} else if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					collect_vars( l->loop_body.get( ), vars );
					collect_vars( l->step_body.get( ), vars );
				} else if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					collect_vars( fe->loop_body.get( ), vars );
				} else if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
					collect_vars( sw->default_body.get( ), vars );
					for( auto const &c : sw->cases ) {
						collect_vars( c->body.get( ), vars );
					}
				} else if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					collect_vars( t->body.get( ), vars );
					for( auto const &c : t->catches ) {
						collect_vars( c->body.get( ), vars );
					}
					collect_vars( t->finally_body.get( ), vars );
				}
			}

			// ************************************************************
			// Errors
			// ************************************************************
			using type_set = std::set<TypePtr>;

			/// What a THROW or a call throws gets to: the innermost TRY's CATCH
			/// blocks, which take some types out of it
			struct throw_walk {
				type_set result{ };
				/// Calls that make several objects with a constructor that throws
				std::vector<std::string> problems{ };
			};

			void add_calls( ASTNodeStatementFunctionUser const *f, type_set &out ) const {
				if( not f ) {
					return;
				}
				if( auto it = prog.throws.find( f ); it != prog.throws.end( ) ) {
					out.insert( it->second.begin( ), it->second.end( ) );
				}
			}

			/// The types n can throw, out of it.  current is the CATCH n is in, for
			/// THROW without a value
			void throws_of( ASTNode const *n, type_set &out, throw_walk &walk ) {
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
				auto defaults = [&]( ASTNodeStatementFunctionUser const *f, std::size_t given ) {
					if( f ) {
						for( auto i = given; i < f->params.size( ); ++i ) {
							throws_of( f->params[i]->default_value.get( ), out, walk );
						}
					}
				};
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					each( b->body );
					return;
				}
				if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					throws_of( v->rhs.get( ), out, walk );
					return;
				}
				if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					if( i->static_condition ) {
						throws_of( *i->static_condition ? i->true_block.get( ) : i->false_block.get( ), out,
						           walk );
						return;
					}
					throws_of( i->condition.get( ), out, walk );
					throws_of( i->true_block.get( ), out, walk );
					throws_of( i->false_block.get( ), out, walk );
					return;
				}
				if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					throws_of( l->loop_body.get( ), out, walk );
					throws_of( l->step_body.get( ), out, walk );
					return;
				}
				if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					throws_of( fe->group.get( ), out, walk );
					add_calls( fe->size_function, out );
					add_calls( fe->has_function, out );
					add_calls( fe->getter, out );
					add_calls( fe->setter, out );
					throws_of( fe->loop_body.get( ), out, walk );
					return;
				}
				if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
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
				if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
					throws_of( r->expression.get( ), out, walk );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeStatementConst const *>( n ); c ) {
					throws_of( c->value.get( ), out, walk );
					return;
				}
				if( dynamic_cast<ASTNodeStatementBreak const *>( n ) or
				    dynamic_cast<ASTNodeStatementContinue const *>( n ) or
				    dynamic_cast<ASTNodeStatementAlias const *>( n ) ) {
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementThrow const *>( n ); t ) {
					if( t->value and not t->rethrows ) {
						throws_of( t->value.get( ), out, walk );
						out.insert( t->value->checked_type );
					} else if( t->rethrows->checked_type ) {
						out.insert( t->rethrows->checked_type );
					} else {
						auto const &reaching = prog.caught[t->rethrows];
						out.insert( reaching.begin( ), reaching.end( ) );
					}
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					auto remaining = type_set( );
					throws_of( t->body.get( ), remaining, walk );
					for( auto const &c : t->catches ) {
						if( c->checked_type ) {
							remaining.erase( c->checked_type );
						} else {
							prog.caught[c.get( )] = std::exchange( remaining, { } );
						}
					}
					out.insert( remaining.begin( ), remaining.end( ) );
					for( auto const &c : t->catches ) {
						throws_of( c->body.get( ), out, walk );
					}
					auto from_finally = type_set( );
					throws_of( t->finally_body.get( ), from_finally, walk );
					if( not from_finally.empty( ) ) {
						walk.problems.push_back( std::format(
						  "A FINALLY can throw {}, but it cannot throw, as it also runs while an error "
						  "leaves.  Catch it inside",
						  type_name( *from_finally.begin( ) ) ) );
					}
					return;
				}
				// Expressions
				if( dynamic_cast<ASTNodeIdentifier const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueInteger const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueFloat const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueBoolean const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueString const *>( n ) ) {
					return;
				}
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); b ) {
					throws_of( b->expression.get( ), out, walk );
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
				    a ) {
					throws_of( a->right.get( ), out, walk );
					throws_of( a->left.get( ), out, walk );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c and c->object_call ) {
					throws_of( c->object_call.get( ), out, walk );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); c and c->object_call ) {
					throws_of( c->object_call.get( ), out, walk );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c and c->object_call ) {
					throws_of( c->object_call.get( ), out, walk );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c ) {
					each( c->params );
					add_calls( c->target, out );
					defaults( c->target, c->params.size( ) );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); m ) {
					throws_of( m->object.get( ), out, walk );
					each( m->params );
					add_calls( m->target, out );
					defaults( m->target, m->params.size( ) );
					return;
				}
				if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
					throws_of( op->left.get( ), out, walk );
					throws_of( op->right.get( ), out, walk );
					add_calls( op->target, out );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
					throws_of( m->object.get( ), out, walk );
					return;
				}
				if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n ); cv ) {
					throws_of( cv->expression.get( ), out, walk );
					add_calls( cv->target, out );
					add_calls( cv->constructor, out );
					return;
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
					throws_of( ix->target.get( ), out, walk );
					each( ix->indices );
					add_calls( ix->getter, out );
					add_calls( ix->setter, out );
					return;
				}
				if( auto const *c = dynamic_cast<ASTNodeExpressionCall const *>( n ); c ) {
					throws_of( c->callee.get( ), out, walk );
					each( c->params );
					auto made = type_set( );
					add_calls( c->constructor, made );
					if( not made.empty( ) ) {
						walk.problems.push_back( std::format(
						  "Making several {} at once with a constructor that can throw {} is not "
						  "supported yet.  Make them one at a time",
						  c->constructor->owner->name, type_name( *made.begin( ) ) ) );
					}
					return;
				}
				if( dynamic_cast<ASTNodeExpressionConstantObject const *>( n ) or
				    dynamic_cast<ASTNodeExpressionValueEnum const *>( n ) ) {
					// Only literals, which change, move and throw nothing
					return;
				}
				if( auto const *a = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); a ) {
					each( a->elements );
					return;
				}
				if( auto const *t = dynamic_cast<ASTNodeExpressionIsType const *>( n ); t ) {
					throws_of( t->expression.get( ), out, walk );
					return;
				}
				if( auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( n ) ) {
					if( r->query == "alignof" ) {
						throws_of( r->value.get( ), out, walk );
					}
					return;
				}
				if( dynamic_cast<ASTNodeExpressionLambda const *>( n ) ) {
					// Making one only records where its variables are.  Calling it is a
					// call of its OPERATOR ()
					return;
				}
				fail( std::format( "Unexpected {} while finding what can be thrown", node_kind( *n ) ) );
			}

			/// Works out the types each function can throw, which grow through the
			/// calls until nothing changes.  Then makes sure that what runs while an
			/// error leaves, or that the compiler calls on its own, cannot throw
			void analyse_throws( ) {
				if( prog.thrown_types.empty( ) ) {
					return;
				}
				auto walk = throw_walk( );
				bool changed = true;
				while( changed ) {
					changed = false;
					walk.problems.clear( );
					for( auto const *f : prog.functions ) {
						auto thrown = type_set( );
						throws_of( f->body.get( ), thrown, walk );
						if( f->intrinsic == "task_take" ) {
							// What any task with this type of result can throw
							for( auto const &[t, adapter] : task_adapters ) {
								if( adapter->checked_result_type == f->checked_result_type ) {
									add_calls( adapter, thrown );
								}
							}
						}
						if( thrown.empty( ) ) {
							continue;
						}
						auto &known = prog.throws[f];
						if( known.size( ) != thrown.size( ) ) {
							known = std::move( thrown );
							changed = true;
						}
					}
				}
				if( not walk.problems.empty( ) ) {
					fail( walk.problems.front( ) );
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
						         std::format( "A task's {} can throw {}, which cannot be given to the thread that waits "
						                      "for it: {}",
						                      type_name( t ), type_name( error ), why ) );
					}
				}
				auto cannot_throw = [&]( ASTNodeStatementFunctionUser const *f, std::string const &what,
				                         std::string const &why ) {
					if( auto it = prog.throws.find( f ); f and it != prog.throws.end( ) ) {
						fail( std::format( "{} can throw {}, but {}.  Catch it inside", what,
						                   type_name( *it->second.begin( ) ), why ) );
					}
				};
				for( auto const &[t, ci] : prog.classes ) {
					auto const &name = ci.decl->name;
					cannot_throw( ci.destructor, "The destructor of CLASS " + name,
					              "a destructor cannot throw, as it runs while an error leaves" );
					cannot_throw( ci.copy_constructor, "The copy constructor of CLASS " + name,
					              "objects are copied in places that do not look for errors" );
					cannot_throw( ci.default_constructor, "The default constructor of CLASS " + name,
					              "it is not supported yet, as arrays and member variables make objects "
					              "with it" );
					for( auto const *m : ci.members ) {
						auto thrown = type_set( );
						throws_of( m->rhs.get( ), thrown, walk );
						fail_if( not thrown.empty( ),
						         std::format( "In CLASS {}: the value of the member variable {} can throw "
						                      "{}, which is not supported yet",
						                      name, m->identifier->identifier_name,
						                      type_name( *thrown.begin( ) ) ) );
					}
				}
			}

			/// Finds the moves of one function.  Gives whether it made a parameter
			/// owned, which can make more moves in the functions that call it
			bool analyse_function_moves( ASTNodeStatementFunctionUser &f ) {
				auto moving = move_context( );
				auto vars = decl_set( );
				collect_vars( f.body.get( ), vars );
				// A variable that several lambdas refer to stays where it is, as does
				// an array of lambdas, whose elements can refer to variables
				auto add = [&]( ASTNode const *v, TypePtr t ) {
					auto const it = captured_variables.find( v );
					bool const captured = it != captured_variables.end( );
					if( not object_type( t ) or ( captured and it->second > 1U ) or
					    ( ( is_array( t ) or is_fixed_array( t ) ) and holds_captures( t ) ) ) {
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
					bool const needed = std::ranges::any_of( f.contracts, [&]( auto const &c ) {
						return c.post and
						       ( std::ranges::find( c.parameters, p.get( ) ) != c.parameters.end( ) or
						         std::ranges::find( c.message_parameters, p.get( ) ) != c.message_parameters.end( ) );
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
					auto const *id = var->rhs ? dynamic_cast<ASTNodeIdentifier const *>(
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
					if( not static_cast<ASTNodeStatementVar const *>( var )->requested_alignment and
					    not prog.shared_moves.contains( var ) ) {
						prog.result_vars[&f] = var;
					}
				}
				return owned_more;
			}

			/// Finds the moves of every function.  A function that moves a parameter
			/// on owns it, so its callers can move into it; repeat until no more
			/// parameters become owned
			void analyse_moves( ) {
				for( auto const *cf : prog.functions ) {
					for( auto &p : const_cast<ASTNodeStatementFunctionUser &>( *cf ).params ) {
						p->is_owned = p->needs_copy;
					}
				}
				bool owned_more = true;
				while( owned_more ) {
					owned_more = false;
					prog.moves.clear( );
					prog.moved_from.clear( );
					prog.shared_moves.clear( );
					prog.result_vars.clear( );
					for( auto const *cf : prog.functions ) {
						auto &f = const_cast<ASTNodeStatementFunctionUser &>( *cf );
						if( f.body and f.intrinsic.empty( ) and f.foreign_name.empty( ) ) {
							owned_more = analyse_function_moves( f ) or owned_more;
						}
					}
				}
			}

			/// The parts of the prelude's text support that the compiler calls
			void find_string_functions( ) {
				auto const units = prog.types.get( "Char8", 1 );
				for( auto const &c : callables ) {
					if( not c.is_operator and c.name == "__DecodeLossy" ) {
						prog.string_from_argument = c.function;
					}
				}
				prog.text_type = units;
				prog.string_store = find_member( *class_of( prog.string_type ), "store" );
				fail_if( not prog.string_store or not class_of( prog.string_store->checked_type ) or
				           class_of( prog.string_store->checked_type )->decl->name != "__TextStore",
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
				         "The prelude needs FUNCTION __DecodeLossy( units AS Char8[] ) AS String" );
			}

			/// An OPERATOR has no namespace, so a library's has to be for a type of
			/// its own, or two libraries could have the same one
			void check_library_operator( ASTNodeStatementFunctionUser const &f ) const {
				if( not options->files->is_library( f.file ) ) {
					return;
				}
				auto const &library = options->files->unit_of( f.file ).name;
				auto is_own = [&]( ast::ASTNodeExpressionTypeName const *t ) {
					auto const name = t ? t->display_name( ) : std::string( );
					for( auto at = name.find( library + "." ); at != std::string::npos; at = name.find( library + ".", at + 1 ) ) {
						if( at == 0 or name[at - 1] == ' ' ) {
							return true;
						}
					}
					return false;
				};
				auto const own = std::any_of( f.params.begin( ), f.params.end( ), [&]( auto const &p ) {
					return is_own( p->checked_type ? p->checked_type
					                               : dynamic_cast<ast::ASTNodeExpressionTypeName const *>( p->type.get( ) ) );
				} );
				auto const here = impl::location_scope( f.line, f.file );
				fail_if( not own, std::format( "OPERATOR {} in library {} needs a parameter of one of the library's own types",
				                               f.name, library ) );
			}

			void run( ASTNodeBlock &root ) {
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
				// Class types first, as everything else can use them
				for( auto &item : root.body ) {
					if( auto *c = dynamic_cast<ASTNodeStatementClass *>( item.get( ) ); c ) {
						register_class( *c );
					} else if( auto *e = dynamic_cast<ASTNodeStatementEnum *>( item.get( ) ); e ) {
						register_enum( *e );
					}
				}
				for( auto &[t, ci] : prog.classes ) {
					collect_class( ci );
				}
				prog.string_type = find_type( "String", 0 );
				fail_if( not prog.string_type, "The prelude has no CLASS String" );
				for( auto &item : root.body ) {
					if( auto *c = dynamic_cast<ASTNodeStatementConst *>( item.get( ) ); c ) {
						top_constants.push_back( c );
					}
				}
				early_limit = top_constants.size( );
				// Top level ALIASes next, as signatures can use them
				for( auto &item : root.body ) {
					if( auto *a = dynamic_cast<ASTNodeStatementAlias *>( item.get( ) ); a ) {
						check_stmt( *a );
					}
				}
				// The values of the ENUMs, which signatures can have as defaults.  Their
				// numbers can use other CONSTs, so they wait for those, or for a use
				auto enum_value = []( ASTNodeStatementConst const &c ) {
					return dynamic_cast<ASTNodeExpressionValueEnum *>( c.value.get( ) );
				};
				for( auto &item : root.body ) {
					if( auto *c = dynamic_cast<ASTNodeStatementConst *>( item.get( ) ); c and enum_value( *c ) ) {
						auto const here = impl::location_scope( c->line, c->file );
						(void)check_expr( *c->value, nullptr );
						declare( c->name, c );
						constants_checked_early.insert( c );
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
						callables.push_back( callable{ d->name, false, make_declared( *d ) } );
					} else if( dynamic_cast<ASTNodeStatementAlias *>( node ) or
					           dynamic_cast<ASTNodeStatementConst *>( node ) or
					           dynamic_cast<ASTNodeStatementEnum *>( node ) or
					           dynamic_cast<ASTNodeStatementClass *>( node ) ) {
						continue;
					} else {
						fail( std::format( "A top level {} is not supported yet",
						                   node_kind( *node ) ) );
					}
				}
				for( auto const &[alias, target] : globals.function_aliases ) {
					check_function_alias( alias, target );
				}
				for( auto const &c : callables ) {
					// A generic function's typed parameters are resolved too, so calls
					// can check their arguments against them
					prepare_signature( *c.function );
				}
				for( auto &[t, ci] : prog.classes ) {
					if( ci.decl->generic ) {
						// Checked as they are needed
						continue;
					}
					for( auto *f : class_functions( ci ) ) {
						prepare_signature( *f );
					}
					classify_constructors( ci );
					check_index_operators( ci );
					check_conversion_operators( ci );
				}
				for( auto const &c : callables ) {
					if( c.is_operator ) {
						check_library_operator( *c.function );
					}
				}
				signatures_ready = true;
				// The CONSTs worked out while compiling wait until the classes are
				// complete, as running code needs them
				defer_evaluation = true;
				for( auto &item : root.body ) {
					if( auto *c = dynamic_cast<ASTNodeStatementConst *>( item.get( ) ); c ) {
						if( auto const *v = enum_value( *c ); v ) {
							number_enum( *v->decl );
						} else if( not constants_checked_early.contains( c ) ) {
							check_stmt( *c );
						}
					}
				}
				defer_evaluation = false;
				for( auto &[t, ci] : prog.classes ) {
					if( not ci.decl->generic ) {
						ensure_members( ci );
					}
				}
				// Mistakes in the program's ALIASes are found even when they are not used
				auto declared = std::vector<ASTNodeStatementClass const *>( );
				for( auto const &[t, ci] : prog.classes ) {
					if( not ci.decl->generic and not options->files->is_library( ci.decl->file ) and
					    not ast::is_system( ci.decl->file ) and not ci.decl->aliases.empty( ) ) {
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
				check_main( );
				// callables grows as instances are made, so index rather than iterate
				for( std::size_t n = 0; n < callables.size( ); ++n ) {
					auto *f = callables[n].function;
					// A library's functions are checked when they are used
					if( not f->is_generic( ) and not is_excluded( *f ) and not options->files->is_library( f->file ) ) {
						ensure_checked( *f );
					}
				}
				for( auto &[t, ci] : prog.classes ) {
					if( ci.decl->generic ) {
						continue;
					}
					for( auto *f : class_functions( ci ) ) {
						if( not f->is_generic( ) and not is_excluded( *f ) ) {
							ensure_checked( *f );
						}
					}
				}
				finish_class_instances( );
				for( auto &[t, ci] : prog.classes ) {
					(void)compute_needs_destroy( ci );
				}
				// The prelude's that nothing uses are left, so that a program does not
				// wait for them.  The program's are worked out, as they can have errors
				std::erase_if( pending_constants, [&]( pending_constant const &p ) {
					return not options->files->is_program( p.c->file ) and not p.function and not looked_up.contains( p.c );
				} );
				// The CONSTs whose values nothing needed while checking, all at once
				evaluate_pending( std::exchange( pending_constants, { } ) );
				for( auto &[t, ci] : prog.classes ) {
					(void)compute_copyable( ci );
				}
				check_all_invariants( );
				analyse_throws( );
				analyse_changes( );
				restrict_lambda_copies( );
				validate_contracts( );
				analyse_moves( );
				for( auto const &[t, ci] : prog.classes ) {
					for( auto const *f : ci.conversions ) {
						fail_if( f->mutates_me,
						         std::format( "CLASS {}: OPERATOR AS {} cannot change self", ci.decl->name,
						                      type_name( f->checked_result_type ) ) );
					}
				}
				marking_slices = true;
				mark_all_changed_elements( );
				check_all_views( );
			}

			/// A lambda that changes a member of self, or self, cannot be copied: a
			/// copy has its own copy of self's members, which it could only read
			void restrict_lambda_copies( ) {
				for( auto &[t, ci] : prog.classes ) {
					if( not ci.is_lambda ) {
						continue;
					}
					for( auto &c : ci.captures ) {
						c.changed = lambda_changes( ci, c.decl.get( ) );
					}
					for( auto &c : ci.captures ) {
						auto const *source = c.source->declaration;
						bool const of_self = prog.member_of.contains( source ) or
						                     dynamic_cast<ASTNodeStatementFunctionUser const *>( source );
						c.stays = of_self and c.changed;
						if( c.stays ) {
							ci.copyable = false;
							ci.not_copyable_reason = std::format(
							  "it changes {}, which is {}, and a copy of a lambda can only read self and its members",
							  c.decl->name, is_me( c.decl->name ) ? "the object" : "a member of self" );
							break;
						}
					}
				}
			}

			/// OPERATOR [] gives an element and OPERATOR []= changes one.  Neither
			/// can change its arguments
			void check_index_operators( class_info const &ci ) {
				auto const &name = ci.decl->name;
				for( auto const *f : ci.getters ) {
					for( auto const &param : f->params ) {
						fail_if( param->is_mutable,
						         std::format( "CLASS {}: the parameters of OPERATOR [] cannot be "
						                      "MUTABLE",
						                      name ) );
					}
				}
				for( auto const *f : ci.setters ) {
					fail_if( static_cast<bool>( f->result_type ),
					         std::format( "CLASS {}: OPERATOR []= has no result", name ) );
					for( auto const &param : f->params ) {
						fail_if( param->is_mutable,
						         std::format( "CLASS {}: the parameters of OPERATOR []= cannot be "
						                      "MUTABLE",
						                      name ) );
					}
				}
			}

			/// Each OPERATOR AS Type of a class converts to a different type, which
			/// is not the class itself
			void check_conversion_operators( class_info const &ci ) {
				auto const &name = ci.decl->name;
				for( std::size_t n = 0; n < ci.conversions.size( ); ++n ) {
					auto const to = ci.conversions[n]->checked_result_type;
					fail_if( to == ci.type,
					         std::format( "CLASS {}: OPERATOR AS {} is not needed, as a value "
					                      "converts to its own type",
					                      name, name ) );
					for( std::size_t m = 0; m < n; ++m ) {
						fail_if( ci.conversions[m]->checked_result_type == to,
						         std::format( "CLASS {} has more than one OPERATOR AS {}", name,
						                      type_name( to ) ) );
					}
				}
			}

			// ************************************************************
			// Elements of classes that are changed
			// ************************************************************
			/// Marks the elements of classes that changing e changes: each is read
			/// with OPERATOR [], changed, and written back with OPERATOR []=
			void mark_changed_place( ASTNodeExpression const &e ) {
				if( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( &e ); b ) {
					mark_changed_place( *b->expression );
					return;
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( &e ); m ) {
					mark_changed_place( *m->object );
					return;
				}
				if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( &e );
				    ix and not ix->created_element ) {
					if( ix->getter and not ix->assigned ) {
						auto const &ci = class_of( ix->target->checked_type->class_decl );
						fail_if( not ix->setter,
						         std::format( "An element of CLASS {} is changed, but it has no "
						                      "OPERATOR []= taking the same indices and a {}",
						                      ci.decl->name, type_name( ix->checked_type ) ) );
						check_access( ix->setter->access, ci,
						              std::format( "OPERATOR []= of {}", ci.decl->name ) );
						prog.changed_elements.insert( ix );
					} else if( not ix->getter and not ix->assigned ) {
						prog.changed_elements.insert( ix );
					}
					mark_changed_place( *ix->target );
					return;
				}
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( &e ); id ) {
					auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( id->declaration );
					if( not fe ) {
						return;
					}
					if( fe->getter ) {
						auto const &ci = class_of( fe->group->checked_type->class_decl );
						fail_if( fe->has_function,
						         std::format( "The FOREACH element {} is read-only, as it is a copy of what CLASS {} has",
						                      fe->element, ci.decl->name ) );
						fail_if( not fe->setter,
						         std::format( "The FOREACH element {} is read-only, as CLASS {} has no "
						                      "OPERATOR []=( index AS Int64, value AS {} )",
						                      fe->element, ci.decl->name, type_name( fe->element_type ) ) );
						check_access( fe->setter->access, ci,
						              std::format( "OPERATOR []= of {}", ci.decl->name ) );
					}
					auto const here = impl::location_scope( id->line, id->file );
					fail_if( view_call( fe->group.get( ) ),
					         std::format( "The FOREACH element {} is part of what std.sys.view refers to, which can only be read",
					                      fe->element ) );
					prog.changed_elements.insert( id );
					if( fe->group_is_variable ) {
						mark_changed_place( *fe->group );
					}
				}
			}

			template<typename Args>
			void mark_mutable_arguments( ASTNodeStatementFunctionUser const *target,
			                             Args const &args ) {
				if( not target ) {
					return;
				}
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
					if( target->params[n]->is_mutable ) {
						mark_changed_place( *args[n] );
					}
				}
			}

			void find_capture_sources( ) {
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
			[[nodiscard]] ASTNode const *original_root( ASTNodeExpression const &e ) {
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
			[[nodiscard]] bool same_object( ASTNode const *a, ASTNode const *b ) const {
				if( not a or not b ) {
					return false;
				}
				auto is_self = []( ASTNode const *n ) {
					return dynamic_cast<ASTNodeStatementFunctionUser const *>( n ) != nullptr;
				};
				return a == b or ( is_self( a ) and ( is_self( b ) or prog.member_of.contains( b ) ) ) or
				       ( is_self( b ) and prog.member_of.contains( a ) );
			}

			/// Member-access chain from the root variable, stopping before any
			/// dynamic index.  Two paths with the same root are disjoint when they
			/// diverge at two different member variables before any index
			[[nodiscard]] static std::vector<ASTNodeStatementVar const *>
			member_path( ASTNodeExpression const *e ) {
				auto path = std::vector<ASTNodeStatementVar const *>( );
				auto const *cur = strip_brackets( e );
				while( cur ) {
					if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( cur ); m ) {
						path.push_back( m->declaration );
						cur = strip_brackets( m->object.get( ) );
					} else if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( cur ); ix ) {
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

			[[nodiscard]] bool expressions_may_alias( ASTNode const *root_a, ASTNodeExpression const *expr_a,
			                                          ASTNode const *root_b, ASTNodeExpression const *expr_b ) const {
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

			/// Two MUTABLE arguments (or a MUTABLE argument and the object of a
			/// member function that changes it) cannot refer to the same variable
			template<typename Args>
			void check_mutable_aliasing( ASTNode const &call, ASTNodeStatementFunctionUser const *target,
			                             ASTNodeExpression const *object, Args const &args ) {
				if( not target ) {
					return;
				}
				auto const here = impl::location_scope( call.line, call.file );
				struct mutated_entry {
					ASTNode const *root;
					ASTNodeExpression const *expr;
					bool is_self;
					bool is_index;
				};
				auto mutated = std::vector<mutated_entry>( );
				if( object and target->mutates_me ) {
					if( auto const *r = original_root( *object ); r ) {
						mutated.push_back( { r, object, true, false } );
					}
				} else if( not object and target->owner and not target->is_constructor and target->mutates_me ) {
					mutated.push_back( { target, nullptr, true, false } );
				}
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
					if( target->params[n]->is_mutable ) {
						if( auto const *r = original_root( *args[n] ); r ) {
							bool const is_index =
							  dynamic_cast<ASTNodeExpressionIndex const *>( strip_brackets( &*args[n] ) ) != nullptr;
							for( auto const &prev : mutated ) {
								if( expressions_may_alias( prev.root, prev.expr, r, &*args[n] ) ) {
									// swap( a[i], a[j] ) is an intrinsic that only swaps two elements in place
									if( target->intrinsic == "swap" and is_index and prev.is_index and not prev.is_self ) {
										continue;
									}
									fail( prev.is_self
									        ? "Cannot pass an object as MUTABLE to a member function that also changes it"
									        : "The same variable cannot be passed as MUTABLE more than once in a call" );
								}
							}
							mutated.push_back( { r, &*args[n], false, is_index } );
						}
					}
				}
			}

			/// While a function uses an object, as the one it is called on or a
			/// MUTABLE argument, a lambda it is given cannot change the object: it
			/// could free what the function refers to.  Read-only arguments are
			/// copied instead
			template<typename Args>
			void check_lambda_changes( ASTNode const &call, ASTNodeStatementFunctionUser const *target,
			                           ASTNodeExpression const *object, Args const &args ) {
				if( not target ) {
					return;
				}
				auto lambdas = std::vector<class_info const *>( );
				auto add = [&]( TypePtr t ) {
					if( t ) {
						auto const found = prog.lambdas_in( t );
						lambdas.insert( lambdas.end( ), found.begin( ), found.end( ) );
					}
				};
				if( object ) {
					add( object->checked_type );
				}
				for( auto const &a : args ) {
					add( a->checked_type );
				}
				if( lambdas.empty( ) ) {
					return;
				}
				if( not memory_analysed ) {
					// Few programs need it, so it is not done until one does
					memory_analysed = true;
					analyse_memory_changes( );
				}
				auto used = std::vector<ASTNode const *>( );
				if( object ) {
					used.push_back( original_root( *object ) );
				} else if( target->owner and not target->is_constructor ) {
					// Called by name in a member function, so on self
					used.push_back( target );
				}
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
					if( target->params[n]->is_mutable ) {
						used.push_back( original_root( *args[n] ) );
					}
				}
				auto const here = impl::location_scope( call.line, call.file );
				for( auto const *lc : lambdas ) {
					for( auto const &c : lc->captures ) {
						auto const in_memory = memory_changes.find( c.decl.get( ) );
						auto const of_handles = in_memory != memory_changes.end( ) and in_memory->second;
						if( not lambda_changes( *lc, c.decl.get( ) ) and not of_handles ) {
							continue;
						}
						auto const *root = original_root( *c.source );
						// It can hold a Handle of the object, and not be part of it
						auto const changed = of_handles ? handle_sources( { root } ) : node_set{ root };
						for( auto const *u : used ) {
							auto name = std::string_view( target->name );
							if( name.starts_with( "__array_" ) ) {
								name.remove_prefix( 8 );
								if( name.ends_with( "_by" ) ) {
									name.remove_suffix( 3 );
								}
							}
							fail_if( std::any_of( changed.begin( ), changed.end( ),
							                      [&]( auto const *v ) { return same_object( u, v ); } ),
							         std::format( "The lambda at line {} changes {} while {} uses it.  Make the "
							                      "change after the call",
							                      lc->decl->line, c.decl->name,
							                      name == "()" ? std::string_view( "the function it is called by" ) : name ) );
						}
					}
				}
			}

			/// Whether n can change, or move, the variable that source is part of
			[[nodiscard]] bool changes_source( ASTNode const *n, ASTNode const *root, ASTNodeExpression const *source,
			                                   ASTNodeStatementFunctionUser const &self ) {
				slice_source = root;
				slice_lambdas.clear( );
				auto const *original = source ? original_root( *source ) : root;
				for( auto const &[t, ci] : prog.classes ) {
					if( ci.is_lambda and std::any_of( ci.captures.begin( ), ci.captures.end( ), [&]( auto const &c ) {
						    return c.changed and same_object( original_root( *c.source ), original );
					    } ) ) {
						slice_lambdas.insert( &ci );
					}
				}
				bool const result = changes( n, root, self );
				slice_source = nullptr;
				return result;
			}

			/// e, when it is a call of an array's slice( ), or null
			[[nodiscard]] static ASTNodeExpressionMethodCall const *slice_call( ASTNodeExpression const *e ) {
				auto const *m = dynamic_cast<ASTNodeExpressionMethodCall const *>( strip_brackets( e ) );
				return m and m->array_method == ArrayMethod::Slice ? m : nullptr;
			}

			/// Whether an expression is a variable, or a part of one, that is in
			/// memory for as long as the variable is, not a copy made to read it
			[[nodiscard]] static bool is_lasting( ASTNodeExpression const *e ) {
				e = strip_brackets( e );
				if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
					if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( id->declaration ); fe ) {
						return not fe->getter;
					}
					return not dynamic_cast<ASTNodeStatementConst const *>( id->declaration ) or
					       is_fixed_array( id->checked_type );
				}
				if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); m ) {
					return is_lasting( m->object.get( ) );
				}
				auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( e );
				return ix and not ix->created_element and not ix->getter and is_lasting( ix->target.get( ) );
			}

			/// When e is a slice whose result is only read, by the call or loop that
			/// is during: has it refer to the array it is of, unless during could
			/// change that.  Every other slice is a copy
			void mark_slice( ASTNodeExpression const *e, ASTNode const &during, ASTNodeStatementLoopForEach const *loop = nullptr ) {
				if( not marking_slices or not ctx ) {
					return;
				}
				auto slices = std::vector<ASTNodeExpressionMethodCall const *>( );
				auto const *source = e;
				for( auto const *m = slice_call( e ); m; m = slice_call( source ) ) {
					slices.push_back( m );
					source = strip_brackets( m->object.get( ) );
				}
				if( slices.empty( ) or not prog.lambdas_in( source->checked_type ).empty( ) ) {
					return;
				}
				auto const &self = *ctx->function;
				if( lvalue_root( *source ) ) {
					auto const *root = changed_root( source, self );
					// Nothing says when a CACHE VAR changes
					if( not root or changes_source( &during, root, source, self ) ) {
						return;
					}
				} else if( not dynamic_cast<ASTNodeExpressionFunctionCall const *>( source ) and
				           not dynamic_cast<ASTNodeExpressionMethodCall const *>( source ) and
				           not dynamic_cast<ASTNodeExpressionArrayLiteral const *>( source ) ) {
					return;
				} else if( view_call( source ) ) {
					return;
				}
				if( loop and ( not is_lasting( source ) or changes_source( loop->loop_body.get( ), loop, nullptr, self ) ) ) {
					// It ends before the loop, or the loop changes its own elements
					return;
				}
				prog.slice_views.insert( slices.begin( ), slices.end( ) );
			}

			/// The arguments of a call that are slices and are only read
			template<typename Args>
			void mark_slice_arguments( ASTNode const &call, ASTNodeStatementFunctionUser const *target, Args const &args ) {
				if( not target or is_one_of( target->intrinsic, { "array_address", "array_handle", "array_own_handle", "asm" } ) ) {
					// Where the elements are can be kept
					return;
				}
				bool const is_c = not target->foreign_name.empty( ) and not ast::is_system( target->file );
				for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
					auto const &param = *target->params[n];
					if( is_c and is_array( param.checked_type ) and
					    get_type_info( prog.types.element_of( param.checked_type ) ).kind == TypeKind::Char8 ) {
						// C is given text that ends in a 0, which part of an array does not
						continue;
					}
					if( not param.is_mutable and not param.is_owned ) {
						mark_slice( &*args[n], call );
					}
				}
			}

			/// Finds the places changed in n: assignments, MUTABLE arguments, and
			/// objects of member functions that change them
			void mark_changed_elements( ASTNode const *n ) {
				if( not n ) {
					return;
				}
				auto all = [&]( auto const &nodes ) {
					for( auto const &item : nodes ) {
						mark_changed_elements( item.get( ) );
					}
				};
				if( auto const *b = dynamic_cast<ASTNodeBlock const *>( n ); b ) {
					all( b->body );
				} else if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( n ); v ) {
					mark_changed_elements( v->rhs.get( ) );
				} else if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
					mark_changed_elements( i->condition.get( ) );
					if( i->static_condition ) {
						mark_changed_elements( *i->static_condition ? i->true_block.get( )
						                                            : i->false_block.get( ) );
					} else {
						mark_changed_elements( i->true_block.get( ) );
						mark_changed_elements( i->false_block.get( ) );
					}
				} else if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
					mark_changed_elements( l->loop_body.get( ) );
					mark_changed_elements( l->step_body.get( ) );
				} else if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
					mark_changed_elements( sw->expression.get( ) );
					for( auto const &c : sw->cases ) {
						for( auto const &v2 : c->values ) {
							mark_changed_elements( v2->first.get( ) );
							mark_changed_elements( v2->last.get( ) );
						}
						mark_changed_elements( c->body.get( ) );
					}
					mark_changed_elements( sw->default_body.get( ) );
				} else if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
					mark_changed_elements( r->expression.get( ) );
				} else if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
					mark_changed_elements( fe->group.get( ) );
					mark_changed_elements( fe->loop_body.get( ) );
					mark_slice( fe->group.get( ), *fe, fe );
				} else if( auto const *a =
				             dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n );
				           a ) {
					mark_changed_place( *a->left );
					mark_changed_elements( a->left.get( ) );
					mark_changed_elements( a->right.get( ) );
				} else if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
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
					check_lambda_changes( *op, op->target, nullptr, args );
				} else if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); fc and fc->object_call ) {
					mark_changed_elements( fc->object_call.get( ) );
				} else if( auto const *am = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); am and am->object_call ) {
					mark_changed_elements( am->object_call.get( ) );
				} else if( auto const *oc = dynamic_cast<ASTNodeExpressionCall const *>( n ); oc and oc->object_call ) {
					mark_changed_elements( oc->object_call.get( ) );
				} else if( auto const *c = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); c ) {
					all( c->params );
					mark_mutable_arguments( c->target, c->params );
					mark_slice_arguments( *c, c->target, c->params );
					check_mutable_aliasing( *c, c->target, nullptr, c->params );
					check_lambda_changes( *c, c->target, nullptr, c->params );
				} else if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); mc ) {
					mark_changed_elements( mc->object.get( ) );
					all( mc->params );
					if( auto const *viewed = view_call( mc->object.get( ) ); viewed and changes_array( mc->array_method ) ) {
						auto const here = impl::location_scope( mc->line, mc->file );
						fail( std::format( "{} would change what std.sys.view refers to, which can only be read", mc->method ) );
					}
					if( ( mc->target and mc->target->mutates_me ) or changes_array( mc->array_method ) or
					    mc->is_mutable_view_create ) {
						mark_changed_place( *mc->object );
					}
					mark_mutable_arguments( mc->target, mc->params );
					mark_slice_arguments( *mc, mc->target, mc->params );
					check_mutable_aliasing( *mc, mc->target, mc->object.get( ), mc->params );
					if( mc->array_method == ArrayMethod::AppendAll ) {
						mark_slice( mc->params[0].get( ), *mc );
					}
					if( mc->array_method != ArrayMethod::None and not changes_array( mc->array_method ) ) {
						mark_slice( mc->object.get( ), *mc );
					}
					check_lambda_changes( *mc, mc->target, mc->object.get( ), mc->params );
				} else if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
					mark_changed_elements( m->object.get( ) );
				} else if( auto const *br = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); br ) {
					mark_changed_elements( br->expression.get( ) );
				} else if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n ); cv ) {
					mark_changed_elements( cv->expression.get( ) );
				} else if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
					mark_changed_elements( ix->target.get( ) );
					all( ix->indices );
					if( not ix->created_element and not passed_by_pointer( ix->checked_type ) ) {
						mark_slice( ix->target.get( ), *ix );
					}
				} else if( auto const *ac = dynamic_cast<ASTNodeExpressionCall const *>( n ); ac ) {
					all( ac->params );
					mark_mutable_arguments( ac->constructor, ac->params );
					mark_slice_arguments( *ac, ac->constructor, ac->params );
					check_mutable_aliasing( *ac, ac->constructor, nullptr, ac->params );
					check_lambda_changes( *ac, ac->constructor, nullptr, ac->params );
				} else if( auto const *al = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); al ) {
					all( al->elements );
				} else if( auto const *t = dynamic_cast<ASTNodeStatementTry const *>( n ); t ) {
					mark_changed_elements( t->body.get( ) );
					for( auto const &c2 : t->catches ) {
						mark_changed_elements( c2->body.get( ) );
					}
					mark_changed_elements( t->finally_body.get( ) );
				} else if( auto const *th = dynamic_cast<ASTNodeStatementThrow const *>( n ); th ) {
					mark_changed_elements( th->value.get( ) );
				} else if( auto const *rf = dynamic_cast<ASTNodeExpressionReflection const *>( n ); rf ) {
					mark_changed_elements( rf->value.get( ) );
				}
				// A constant object holds only literals
			}

			void mark_all_changed_elements( ) {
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

			[[nodiscard]] bool is_view_type( TypePtr t ) {
				if( not t ) {
					return false;
				}
				auto const *ci = class_of( t );
				return ci and ci->is_view;
			}

			[[nodiscard]] bool is_mutable_view_type( TypePtr t, std::set<TypePtr> &seen ) {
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
						if( m->checked_type and is_mutable_view_type( m->checked_type, seen ) ) {
							return true;
						}
					}
				}
				return false;
			}

			[[nodiscard]] bool is_mutable_view_type( TypePtr t ) {
				auto seen = std::set<TypePtr>( );
				return is_mutable_view_type( t, seen );
			}

			[[nodiscard]] bool is_non_escaping( TypePtr t, std::set<TypePtr> &seen ) {
				if( not t or not seen.insert( t ).second ) {
					return false;
				}
				if( is_array( t ) or is_fixed_array( t ) ) {
					return is_non_escaping( prog.types.element_of( t ), seen );
				}
				if( auto const *ci = class_of( t ); ci ) {
					if( ci->is_view ) {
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

			[[nodiscard]] bool is_non_escaping( TypePtr t ) {
				auto seen = std::set<TypePtr>( );
				return is_non_escaping( t, seen );
			}

			/// Enforces non-escaping rules, scope containment, and lexical mutation
			/// locking for View( of T ), MutableView( of T ), and any class or lambda
			/// that holds one
			void check_all_views( ) {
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
				// 2. Functions cannot return non-escaping values or take arrays of them
				for( auto const *cf : prog.functions ) {
					if( cf->owner ) {
						auto const &oci = class_of( cf->owner );
						if( oci.is_view ) {
							continue;
						}
					}
					auto const here = impl::location_scope( cf->line, cf->file );
					if( not cf->is_constructor and cf->intrinsic != "make_mutable_view" and cf->checked_result_type and
					    is_non_escaping( cf->checked_result_type ) ) {
						fail( "A View or a value that holds one cannot be returned from a function" );
					}
					for( auto const &p : cf->params ) {
						if( p->checked_type and ( is_array( p->checked_type ) or is_fixed_array( p->checked_type ) ) and
						    is_non_escaping( p->checked_type ) ) {
							fail( "An array cannot hold a View or a lambda that captures one" );
						}
					}
					if( cf->body ) {
						check_function_views( *cf );
					}
				}
			}

			void check_function_views( ASTNodeStatementFunctionUser const &f ) {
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
					if( auto const *v = dynamic_cast<ASTNodeStatementVar const *>( root ); v ) {
						return v->identifier->identifier_name;
					}
					if( auto const *p = dynamic_cast<ASTNodeStatementFunctionParam const *>( root ); p ) {
						return p->name;
					}
					if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( root ); fe ) {
						return fe->element;
					}
					if( dynamic_cast<ASTNodeStatementFunctionUser const *>( root ) ) {
						return "self";
					}
					return "the viewed variable";
				};

				std::function<std::set<ASTNode const *>( ASTNodeExpression const * )> roots_of_view_expr =
				  [&]( ASTNodeExpression const *e ) -> std::set<ASTNode const *> {
					e = strip_brackets( e );
					if( not e ) {
						return { };
					}
					if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( e ); mc and mc->is_view_create ) {
						if( is_view_type( mc->object->checked_type ) ) {
							return roots_of_view_expr( mc->object.get( ) );
						}
						if( auto const *r = original_root( *mc->object ); r ) {
							return { r };
						}
						return { };
					}
					if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e ); id ) {
						if( auto const it = view_roots.find( id->declaration ); it != view_roots.end( ) ) {
							return it->second;
						}
						return { };
					}
					if( auto const *ma = dynamic_cast<ASTNodeExpressionMemberAccess const *>( e ); ma ) {
						return roots_of_view_expr( ma->object.get( ) );
					}
					if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( e );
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
					if( auto const *lam = dynamic_cast<ASTNodeExpressionLambda const *>( e ); lam ) {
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

				auto is_locked = [&]( ASTNode const *root, ASTNode const *ignore_view = nullptr ) -> view_lock const * {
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

				auto is_exclusively_locked = [&]( ASTNode const *root, ASTNode const *ignore_view = nullptr ) -> view_lock const * {
					if( not root ) {
						return nullptr;
					}
					for( auto const &frame : active_locks ) {
						for( auto const &lock : frame ) {
							if( not lock.exclusive or ( ignore_view and lock.view_var == ignore_view ) ) {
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

				auto check_not_locked = [&]( ASTNode const *root, ASTNode const &site, ASTNode const *ignore_view = nullptr ) {
					if( auto const *lock = is_locked( root, ignore_view ); lock ) {
						auto const here = impl::location_scope( site.line, site.file );
						fail( std::format( "Cannot change {} while {} {} is active", name_of_root( root ),
						                   lock->exclusive ? "mutable view" : "view", lock->view_name ) );
					}
				};

				auto check_not_exclusively_locked = [&]( ASTNode const *root, ASTNode const &site,
				                                         ASTNode const *ignore_view = nullptr ) {
					if( auto const *lock = is_exclusively_locked( root, ignore_view ); lock ) {
						auto const here = impl::location_scope( site.line, site.file );
						fail( std::format( "Cannot access {} while mutable view {} is active", name_of_root( root ),
						                   lock->view_name ) );
					}
				};

				auto check_enclosing = [&]( ASTNode const *view_var, std::string const &view_name,
				                            std::set<ASTNode const *> const &roots, ASTNode const &site ) {
					int const vdepth = depth_of( view_var );
					for( auto const *r : roots ) {
						if( depth_of( r ) > vdepth ) {
							auto const here = impl::location_scope( site.line, site.file );
							fail( std::format( "View {} cannot refer to {}, which ends before it", view_name,
							                   name_of_root( r ) ) );
						}
					}
				};

				auto check_call_views = [&]( ASTNode const &call, ASTNodeStatementFunctionUser const *target,
				                             ASTNodeExpression const *object,
				                             std::vector<ASTNodeExpression const *> const &args,
				                             ArrayMethod array_method ) {
					auto mutated = std::vector<ASTNode const *>( );
					if( object ) {
						bool const mutates_obj =
						  ( ( target and target->mutates_me ) or changes_array( array_method ) ) and
						  not is_non_escaping( object->checked_type );
						if( mutates_obj ) {
							if( auto const *r = original_root( *object ); r ) {
								check_not_locked( r, call );
								mutated.push_back( r );
							}
						}
					} else if( target and target->owner and not target->is_constructor and target->mutates_me ) {
						check_not_locked( &f, call );
						mutated.push_back( &f );
					}
					if( target ) {
						for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
							if( target->params[n]->is_mutable and not is_non_escaping( args[n]->checked_type ) ) {
								if( auto const *r = original_root( *args[n] ); r ) {
									check_not_locked( r, call );
									mutated.push_back( r );
								}
							}
						}
					}
					// If a mutating method on a non-escaping object (or a MUTABLE non-escaping
					// parameter) is given another non-escaping argument, it may store that view,
					// so require enclosing scope and propagate its roots to the receiver's lock
					auto propagate_stored_views = [&]( ASTNode const *receiver, ASTNodeExpression const *skip_expr ) {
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
					if( object and target and target->mutates_me and is_non_escaping( object->checked_type ) ) {
						propagate_stored_views( original_root( *object ), nullptr );
					}
					if( target ) {
						for( std::size_t n = 0; n < args.size( ) and n < target->params.size( ); ++n ) {
							if( target->params[n]->is_mutable and is_non_escaping( args[n]->checked_type ) ) {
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
					// Two MutableView arguments cannot alias each other, nor any other argument
					if( not mut_view_arg_roots.empty( ) ) {
						auto const here = impl::location_scope( call.line, call.file );
						for( std::size_t i = 0; i < mut_view_arg_roots.size( ); ++i ) {
							for( std::size_t j = i + 1; j < mut_view_arg_roots.size( ); ++j ) {
								if( same_object( mut_view_arg_roots[i], mut_view_arg_roots[j] ) ) {
									fail( std::format( "Cannot pass two mutable views of {} in the same call",
									                   name_of_root( mut_view_arg_roots[i] ) ) );
								}
							}
							for( auto const *vr : view_arg_roots ) {
								if( same_object( mut_view_arg_roots[i], vr ) ) {
									fail( std::format( "Cannot pass a mutable view and another view of {} in the same call",
									                   name_of_root( mut_view_arg_roots[i] ) ) );
								}
							}
							for( auto const *mr : mutated ) {
								if( same_object( mut_view_arg_roots[i], mr ) ) {
									fail( std::format( "Cannot pass a mutable view of {} to a call that also changes it",
									                   name_of_root( mut_view_arg_roots[i] ) ) );
								}
							}
							for( auto const *rr : read_arg_roots ) {
								if( same_object( mut_view_arg_roots[i], rr ) ) {
									fail( std::format( "Cannot pass a mutable view of {} alongside {} in the same call",
									                   name_of_root( mut_view_arg_roots[i] ), name_of_root( rr ) ) );
								}
							}
						}
					}
					if( not view_arg_roots.empty( ) and not mutated.empty( ) ) {
						auto const here = impl::location_scope( call.line, call.file );
						for( auto const *mr : mutated ) {
							for( auto const *vr : view_arg_roots ) {
								if( same_object( mr, vr ) ) {
									fail( std::format( "Cannot pass a view of {} to a call that also changes it",
									                   name_of_root( mr ) ) );
								}
							}
						}
					}
					// Check if any lambda argument or callable object mutates a currently locked root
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
								auto const of_handles = in_mem != memory_changes.end( ) and in_mem->second;
								if( not lambda_changes( *lc, c.decl.get( ) ) and not of_handles ) {
									continue;
								}
								auto const *r = original_root( *c.source );
								auto const changed = of_handles ? handle_sources( { r } ) : node_set{ r };
								for( auto const *ch : changed ) {
									check_not_locked( ch, call );
								}
							}
						}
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
						if( v->checked_type and ( is_array( v->checked_type ) or is_fixed_array( v->checked_type ) ) and
						    is_non_escaping( v->checked_type ) ) {
							auto const here = impl::location_scope( v->line, v->file );
							fail( "An array cannot hold a View or a lambda that captures one" );
						}
						walk( v->rhs.get( ) );
						// If rhs was a moved identifier whose move was cancelled by an active view, don't share storage
						if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( strip_brackets( v->rhs.get( ) ) );
						    id and prog.shared_moves.contains( v ) and not prog.moves.contains( id ) ) {
							prog.shared_moves.erase( v );
						}
						decl_depth[v] = scope_depth;
						if( v->checked_type and is_non_escaping( v->checked_type ) ) {
							auto roots = roots_of_view_expr( v->rhs.get( ) );
							bool const exclusive = is_mutable_view_type( v->checked_type );
							auto const &vname = v->identifier->identifier_name;
							check_enclosing( v, vname, roots, *v );
							if( exclusive ) {
								// If derived from an existing MutableView var, also exclusively lock it
								if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( strip_brackets( v->rhs.get( ) ) );
								    mc and mc->is_view_create and is_view_type( mc->object->checked_type ) ) {
									if( auto const *src_mv = original_root( *mc->object ); src_mv ) {
										roots.insert( src_mv );
									}
								}
								for( auto const *r : roots ) {
									check_not_locked( r, *v );
								}
							}
							view_roots[v] = roots;
							if( not active_locks.empty( ) ) {
								active_locks.back( ).push_back( { v, vname, std::move( roots ), exclusive } );
							}
						}
						return;
					}
					if( auto const *a = dynamic_cast<ASTNodeExpressionOperatorBuiltinAssignment const *>( n ); a ) {
						walk( a->right.get( ) );
						if( a->left->checked_type and is_non_escaping( a->left->checked_type ) ) {
							// Rebinding a view, non-escaping lambda, or non-escaping class / member
							auto new_roots = roots_of_view_expr( a->right.get( ) );
							auto const *vdecl = original_root( *a->left );
							auto const vname = name_of_root( vdecl );
							check_enclosing( vdecl, vname, new_roots, *a );
							if( is_mutable_view_type( a->left->checked_type ) ) {
								for( auto const *r : new_roots ) {
									check_not_locked( r, *a, vdecl );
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
					if( auto const *th = dynamic_cast<ASTNodeStatementThrow const *>( n ); th ) {
						walk( th->value.get( ) );
						if( th->value and th->value->checked_type and is_non_escaping( th->value->checked_type ) ) {
							auto const here = impl::location_scope( th->line, th->file );
							fail( "A View or a lambda that captures one cannot be thrown" );
						}
						return;
					}
					if( auto const *r = dynamic_cast<ASTNodeStatementReturn const *>( n ); r ) {
						walk( r->expression.get( ) );
						return;
					}
					if( auto const *i = dynamic_cast<ASTNodeStatementIfElseEndIf const *>( n ); i ) {
						walk( i->condition.get( ) );
						if( i->static_condition ) {
							walk( *i->static_condition ? i->true_block.get( ) : i->false_block.get( ) );
						} else {
							walk( i->true_block.get( ) );
							walk( i->false_block.get( ) );
						}
						return;
					}
					if( auto const *l = dynamic_cast<ASTNodeStatementLoopLoopEndLoop const *>( n ); l ) {
						// Walk twice so loop-carried view rebindings catch mutations on the next iteration
						walk( l->loop_body.get( ) );
						walk( l->step_body.get( ) );
						walk( l->loop_body.get( ) );
						walk( l->step_body.get( ) );
						return;
					}
					if( auto const *fe = dynamic_cast<ASTNodeStatementLoopForEach const *>( n ); fe ) {
						walk( fe->group.get( ) );
						++scope_depth;
						active_locks.emplace_back( );
						decl_depth[fe] = scope_depth;
						// Lock the viewed container during FOREACH over a View or .view()
						if( fe->group and fe->group->checked_type and is_non_escaping( fe->group->checked_type ) ) {
							auto roots = roots_of_view_expr( fe->group.get( ) );
							active_locks.back( ).push_back(
							  { fe, fe->element, std::move( roots ), is_mutable_view_type( fe->group->checked_type ) } );
						}
						walk( fe->loop_body.get( ) );
						walk( fe->loop_body.get( ) );
						active_locks.pop_back( );
						--scope_depth;
						return;
					}
					if( auto const *sw = dynamic_cast<ASTNodeStatementSwitch const *>( n ); sw ) {
						walk( sw->expression.get( ) );
						for( auto const &c : sw->cases ) {
							for( auto const &v2 : c->values ) {
								walk( v2->first.get( ) );
								walk( v2->last.get( ) );
							}
							walk( c->body.get( ) );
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
					if( auto const *fc = dynamic_cast<ASTNodeExpressionFunctionCall const *>( n ); fc ) {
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
					if( auto const *mc = dynamic_cast<ASTNodeExpressionMethodCall const *>( n ); mc ) {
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
						if( mc->is_mutable_view_create and not is_view_type( mc->object->checked_type ) ) {
							check_not_locked( original_root( *mc->object ), *mc );
						}
						if( not mc->is_view_create ) {
							check_call_views( *mc, mc->target, mc->object.get( ), args, mc->array_method );
						}
						return;
					}
					if( auto const *op = dynamic_cast<ASTNodeExpressionOperatorCall const *>( n ); op ) {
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
					if( auto const *ac = dynamic_cast<ASTNodeExpressionCall const *>( n ); ac ) {
						if( ac->object_call ) {
							walk( ac->object_call.get( ) );
							return;
						}
						auto args = std::vector<ASTNodeExpression const *>( );
						for( auto const &p : ac->params ) {
							walk( p.get( ) );
							args.push_back( p.get( ) );
						}
						check_call_views( *ac, ac->constructor, nullptr, args, ArrayMethod::None );
						return;
					}
					if( auto const *m = dynamic_cast<ASTNodeExpressionMemberAccess const *>( n ); m ) {
						walk( m->object.get( ) );
						return;
					}
					if( auto const *br = dynamic_cast<ASTNodeExpressionBracketed const *>( n ); br ) {
						walk( br->expression.get( ) );
						return;
					}
					if( auto const *cv = dynamic_cast<ASTNodeExpressionConvert const *>( n ); cv ) {
						walk( cv->expression.get( ) );
						return;
					}
					if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( n ); ix ) {
						if( ix->checked_type and ( is_array( ix->checked_type ) or is_fixed_array( ix->checked_type ) ) and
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
					if( auto const *al = dynamic_cast<ASTNodeExpressionArrayLiteral const *>( n ); al ) {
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

			[[nodiscard]] static std::vector<ASTNodeStatementFunctionUser *>
			class_functions( class_info const &ci ) {
				auto result = ci.constructors;
				result.insert( result.end( ), ci.methods.begin( ), ci.methods.end( ) );
				result.insert( result.end( ), ci.conversions.begin( ), ci.conversions.end( ) );
				result.insert( result.end( ), ci.getters.begin( ), ci.getters.end( ) );
				result.insert( result.end( ), ci.setters.begin( ), ci.setters.end( ) );
				if( ci.destructor ) {
					result.push_back( ci.destructor );
				}
				return result;
			}
		};
	} // namespace

	bool is_view_function( ast::ASTNodeStatementFunctionUser const *f ) {
		return f and f->file == ast::SourceFile::Prelude and f->name == "std.sys.view";
	}

	ast::ASTNodeExpressionFunctionCall const *view_call( ast::ASTNodeExpression const *e ) {
		while( auto const *b = dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
			e = b->expression.get( );
		}
		auto const *c = dynamic_cast<ast::ASTNodeExpressionFunctionCall const *>( e );
		return c and is_view_function( c->target ) ? c : nullptr;
	}

	daw::unique_ptr<program> check_program( ast::ASTNodeBlock &root,
	                                        check_options const &options ) {
		// The prelude's std.target constants are the target's
		for( auto &item : root.body ) {
			if( auto *c = dynamic_cast<ast::ASTNodeStatementConst *>( item.get( ) ); c ) {
				if( c->name == "std.target.arch" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueString>( options.target_arch );
				} else if( c->name == "std.target.os" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueString>( options.target_os );
				} else if( c->name == "std.target.is_debug" ) {
					c->value = daw::make_unique<ast::ASTNodeExpressionValueBoolean>( options.is_debug );
				}
			}
		}
		auto result = daw::make_unique<program>( );
		auto c = checker{ *result };
		c.options = &options;
		c.run( root );
		return result;
	}
} // namespace daw::basically::check
