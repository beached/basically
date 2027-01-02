// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/ast.h"
#include "daw/basically/ast/pack_expansion.h"
#include "daw/basically/check.h"

#include <algorithm>
#include <array>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <functional>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

#define fail_if( Condition, ... )                       \
	do {                                                  \
		if( static_cast<bool>( Condition ) ) [[unlikely]] { \
			fail( __VA_ARGS__ );                              \
		}                                                   \
	} while( false )

namespace daw::basically::check::detail {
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

		/// Whether an ALIAS of a type or a function here has a name
		[[nodiscard]] bool has_alias( std::string_view name ) const {
			auto const is_name = [&]( auto const &a ) {
				return a.first == name;
			};
			return std::any_of( aliases.begin( ), aliases.end( ), is_name ) or
			       std::any_of(
			         function_aliases.begin( ), function_aliases.end( ), is_name );
		}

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
		/// Depth of enclosing TRY bodies, where musttail cannot bypass CATCH
		std::size_t try_depth = 0;
	};

	[[nodiscard]] inline bool
	is_one_of( std::string_view name,
	           std::initializer_list<std::string_view> names ) {
		for( auto n : names ) {
			if( n == name ) {
				return true;
			}
		}
		return false;
	}

	[[nodiscard]] inline bool is_untyped_literal( ASTNodeExpression const &e ) {
		if( auto const *i = ast::dyn_cast<ASTNodeExpressionValueInteger>( &e );
		    i ) {
			return i->suffix == NumericSuffix::None;
		}
		if( auto const *f = ast::dyn_cast<ASTNodeExpressionValueFloat>( &e ); f ) {
			return f->suffix == NumericSuffix::None;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return is_untyped_literal( *b->expression );
		}
		auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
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
	[[nodiscard]] inline bool literal_fits( daw::uint128_t value, TypePtr t ) {
		auto const info = get_type_info( t );
		auto const value_bits =
		  info.kind == TypeKind::SignedInteger ? info.bits - 1U : info.bits;
		if( value_bits >= 128U ) {
			return true;
		}
		return value < ( daw::uint128_t{ 1 } << value_bits );
	}

	/// Whether a value, which can be negative, fits in an integer type
	[[nodiscard]] inline bool integer_fits( __int128 value, TypePtr t ) {
		if( value >= 0 ) {
			return literal_fits( static_cast<daw::uint128_t>( value ), t );
		}
		// The lowest value's magnitude is one more than the highest value
		return get_type_info( t ).kind == TypeKind::SignedInteger and
		       literal_fits( static_cast<daw::uint128_t>( -( value + 1 ) ), t );
	}

	/// An integer in decimal, for errors
	[[nodiscard]] inline std::string number_text( __int128 value ) {
		auto left = value < 0
		              ? daw::uint128_t{ 0 } - static_cast<daw::uint128_t>( value )
		              : static_cast<daw::uint128_t>( value );
		auto result = std::string( );
		do {
			result.insert(
			  result.begin( ),
			  static_cast<char>( '0' + static_cast<int>( left % 10U ) ) );
			left /= 10U;
		} while( left != 0 );
		return value < 0 ? "-" + result : result;
	}

	/// Appends the UTF-8 units of a Unicode scalar value
	inline void append_utf8( std::string &s, std::uint32_t cp ) {
		auto unit = [&]( std::uint32_t u ) {
			s += static_cast<char>( u );
		};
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
	[[nodiscard]] inline bool is_valid_utf8( std::string_view s ) {
		for( std::size_t n = 0; n < s.size( ); ) {
			auto const lead = static_cast<unsigned char>( s[n] );
			std::size_t const length = lead < 0x80U                      ? 1U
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
		struct string_hash {
			using is_transparent = void;
			std::size_t operator( )( std::string_view sv ) const noexcept {
				return std::hash<std::string_view>{ }( sv );
			}
			std::size_t operator( )( std::string const &s ) const noexcept {
				return std::hash<std::string_view>{ }( s );
			}
		};
		std::unordered_map<std::string, std::vector<callable>, string_hash,
		                   std::equal_to<>>
		  callables_by_name{ };
		std::unordered_map<TypePtr, class_info *> class_by_type{ };
		std::unordered_map<std::string, TypePtr, string_hash, std::equal_to<>>
		  class_by_name{ };
		std::unordered_map<ASTNodeStatementFunctionUser const *,
		                   std::vector<ASTNodeStatementFunctionUser const *>>
		  fn_reachable_callees{ };
		std::unordered_map<ASTNodeStatementFunctionUser const *,
		                   std::vector<ASTNodeStatementFunctionUser const *>>
		  fn_body_callees{ };
		std::unordered_map<ASTNodeStatementClass const *, class_info *>
		  class_by_decl{ };
		std::unordered_map<std::string, TypePtr, string_hash, std::equal_to<>>
		  enum_by_name{ };
		void add_callable( callable c ) {
			callables_by_name[c.name].push_back( c );
			callables.push_back( std::move( c ) );
		}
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
		std::map<ASTNodeStatementClass const *,
		         ASTNodeStatementFunctionUser const *>
		  lambda_made_in{ };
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
		std::vector<std::pair<std::string, TypePtr>> const *outer_bindings =
		  nullptr;
		/// The copy of a generic class that they are part of, for errors
		ASTNodeStatementClass const *outer_class = nullptr;
		/// The copies of functions with Type CONST parameters, by the function
		/// and the types
		std::map<std::string, ASTNodeStatementFunctionUser *> bound_types{ };
		/// Whether the expression being checked is only asked about, by
		/// std.refl.is_valid or std.refl.typeof, and the function it is in
		bool is_unevaluated = false;
		/// Why a function's WHERE is not met, or empty when it is, by the
		/// function and the types of its untyped parameters
		std::map<std::string, std::string> unmet_constraints{ };
		std::set<std::string> constraints_in_progress{ };
		/// A WHERE asked about itself, which is an error even in what
		/// std.refl.is_valid asks about
		bool constraint_cycle = false;
		/// The copies of WHERE expressions that were checked, and what they are
		/// in, kept so that nothing refers to freed memory
		std::vector<daw::unique_ptr<ASTNode>> constraint_nodes{ };
		/// The error that the last std.refl.is_valid found
		std::string invalid_because{ };
		function_context const *unevaluated_in = nullptr;
		/// Any can be named only as the type of a CATCH
		bool allow_any = false;
		/// The expression being checked that can be an Any: the value of a
		/// THROW, IS or SWITCH
		ASTNodeExpression const *any_allowed = nullptr;
		/// Typed copies of generic functions that std.refl.is_valid found do not
		/// check, kept so that nothing refers to freed memory, but not generated
		std::vector<ast::ASTNodeStatementFunctionUserPtr> discarded{ };
		// ************************************************************
		// Errors
		// ************************************************************
		[[noreturn]] void fail( std::string const &message ) const;
		[[nodiscard]] bool
		is_operator( ASTNodeStatementFunctionUser const &f ) const;
		static std::string type_name( TypePtr t );
		/// A function's name for messages: Class.Name for a member function
		[[nodiscard]] static std::string
		function_label( ASTNodeStatementFunctionUser const &f );
		/// Where a message comes from: In FUNCTION Name, or In OPERATOR Name
		[[nodiscard]] std::string
		context_label( ASTNodeStatementFunctionUser const &f ) const;
		/// The types a copy of a function was made for, e.g. T = Int32
		[[nodiscard]] static std::string
		bindings_label( ASTNodeStatementFunctionUser const &f );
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
		bool capture_sources_dirty = false;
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
		std::map<ASTNodeStatementFunctionUser const *, declared_extra>
		  declared_extras{ };
		/// The LIB declaration a typed copy of one with a CFUNCTION parameter
		/// was made from
		std::map<ASTNodeStatementFunctionUser const *,
		         ASTNodeStatementFunctionUser const *>
		  foreign_origin{ };
		/// Where the call that made such a copy is, for its errors
		std::map<ASTNodeStatementFunctionUser const *, impl::source_location>
		  foreign_call{ };
		/// The functions C is given pointers to, by callable type and signature
		std::map<std::string, ASTNodeStatementFunctionUser *> callback_adapters{ };
		/// By the callable's type
		std::map<TypePtr, ASTNodeStatementFunctionUser *> task_adapters{ };
		// ************************************************************
		// std.Function
		// ************************************************************
		/// What function( Type, ... ) as Type says
		struct signature_info {
			std::vector<TypePtr> params{ };
			std::vector<bool> is_mutable{ };
			TypePtr result = nullptr;
		};
		/// A callable's type that is made into a std.Function: the alternative
		/// that holds it, and the function that calls it
		struct function_target {
			std::size_t alternative = 0;
			ASTNodeStatementFunctionUser *adapter = nullptr;
			/// Whether the alternative holds it.  One that holds nothing is made
			/// where it is called
			bool held = true;
			/// Where the first one is made, for errors
			impl::source_location where{ };
		};
		/// One std.Function( of Signature )
		struct function_value {
			TypePtr signature = nullptr;
			/// Its operator (), whose body is made once all of its targets are known
			ASTNodeStatementFunctionUser *call = nullptr;
			std::map<TypePtr, function_target> targets{ };
			bool filled = false;
		};
		std::map<std::string, TypePtr> signature_types{ };
		std::map<TypePtr, signature_info> signatures{ };
		std::map<TypePtr, function_value> function_values{ };
		/// Functions that are not checked until their bodies are made
		std::set<ASTNodeStatementFunctionUser const *> unfilled_functions{ };
		std::set<ASTNodeStatementFunctionUser const *> function_adapters{ };
		std::size_t function_adapter_count = 0;
		[[nodiscard]] TypePtr signature_type( ASTNodeExpressionTypeName &name );
		/// Adds the operator () of a new std.Function( of Signature )
		void declare_function_call( ASTNodeStatementClass &copy,
		                            TypePtr signature );
		/// Whether a from can be made into the std.Function to
		[[nodiscard]] bool is_function_conversion( TypePtr from, TypePtr to );
		/// The type of expr where a to is wanted.  A callable where a std.Function
		/// is wanted is made into one
		[[nodiscard]] TypePtr check_function_value( ASTNodeExpressionPtr &expr,
		                                            TypePtr to );
		/// Replaces expr with the std.Function( of to ) that holds it
		void make_function_value( ASTNodeExpressionPtr &expr, TypePtr to );
		[[nodiscard]] function_target const &add_function_target( class_info &ci,
		                                                          TypePtr from );
		void fill_function_values( );
		/// A std.Function is called without being changed, so what it holds cannot
		/// change itself when called
		void check_function_targets( );
		[[nodiscard]] class_info *class_of( TypePtr t );
		// ************************************************************
		// Generic classes
		// ************************************************************
		/// The generic classes, by name
		std::map<std::string, ASTNodeStatementClass const *, std::less<>>
		  generic_classes{ };
		/// A CUSTOMIZE block, and the types it is for once they are worked out
		struct customization {
			daw::unique_ptr<ASTNodeStatementClass> node;
			std::vector<TypePtr> types{ };
			bool resolved = false;
			bool resolving = false;
		};
		std::vector<customization> customizations{ };
		void take_customizations( ASTNodeBlock &root );
		/// What the names in ( of ... ) of a generic block stand for when it is for
		/// types, or nullopt when it is not for them
		[[nodiscard]] std::optional<std::vector<std::pair<std::string, TypePtr>>>
		match_customization( ASTNodeStatementClass const &block,
		                     std::vector<TypePtr> const &types );
		[[nodiscard]] bool
		match_type( ASTNodeStatementClass const &block,
		            ASTNodeExpressionTypeName const &pattern, TypePtr t,
		            std::map<std::string, TypePtr, std::less<>> &found );
		/// That a generic block's types can be matched, though nothing is
		void check_type_pattern( ASTNodeStatementClass const &block,
		                         ASTNodeExpressionTypeName const &pattern,
		                         std::set<std::string> &used );
		/// The names of the alternatives, to their blocks in customizations
		std::map<std::string, std::size_t, std::less<>> alternatives{ };
		/// The copy of a block's point that the block is in
		[[nodiscard]] TypePtr instantiate_block( customization &block );
		[[nodiscard]] bool
		lacks_customization( ast::ASTNodeExpressionTypeName &name );
		[[nodiscard]] std::vector<TypePtr>
		generic_arguments( ast::ASTNodeExpressionTypeName &name );
		[[nodiscard]] std::string block_label( ASTNodeStatementClass const &block,
		                                       std::string_view with = { } ) const;
		void resolve_customization( customization &block );
		[[nodiscard]] ASTNodeStatementClass const *
		find_customization( ASTNodeStatementClass const &point,
		                    std::vector<TypePtr> const &types );
		void merge_customization(
		  ASTNodeStatementClass const &point, ASTNodeStatementClass const *block,
		  ASTNodeStatementClass &copy, std::string const &full,
		  std::map<std::string, std::string, std::less<>> const &renames,
		  std::function<void( ASTNodeStatementFunction & )> const &prepare );
		void check_replaced_functions( class_info &ci );
		void check_replaced_variables( class_info &ci );
		void instantiate_customizations( );
		void check_customization_functions( );
		void check_default_can_see( class_info const &ci,
		                            std::string_view name ) const;
		/// Whether a name used by itself can mean the member of that name that ci
		/// has.  A default of a point cannot mean one that only the block has: it
		/// means what its writer could see, and it is an error when that is nothing
		[[nodiscard]] bool sees_member( class_info const &ci,
		                                std::string_view name );
		/// What a name used by itself means where it is being checked.  This is
		/// the one place that says in which order it is looked for
		struct found_name {
			enum class Kind {
				/// Not a name of a value.  A call of it goes to overload resolution
				Nothing,
				Local,
				/// A member variable of the class that the function is in
				Member,
				/// A member function of it, which is being called
				Method,
				/// One of the self that a lambda captured, which is being called
				CapturedMethod,
				/// A number given to a class or worked out for a function
				Number,
				/// A CONST, of the class or at the top level
				Constant,
				/// A FUNCTION used as a value
				Function
			};
			Kind kind = Kind::Nothing;
			/// Local, Member, Number and Constant
			ASTNode const *decl = nullptr;
			/// Member, Method and CapturedMethod
			class_info *cls = nullptr;
			/// The class whose CONSTs can be named by themselves, or empty
			std::string owner{ };
			/// The FUNCTION that Function names
			std::string function{ };
		};
		enum class NameUse { Value, Call };
		[[nodiscard]] found_name lookup( std::string const &name, NameUse use );
		void resolve_member_lines( class_info &ci );
		/// The CONSTs of the copies of CUSTOMIZABLE CLASSes, by their full names,
		/// which each copy has its own of
		struct instance_constant {
			ASTNodeStatementConst *constant;
			ASTNodeStatementClass const *owner;
			/// The point's, when the block replaces it
			ASTNodeStatementConst const *replaced = nullptr;
			bool checking = false;
		};
		std::map<std::string, instance_constant, std::less<>> instance_constants{ };
		/// Those of points, as their copies call their names
		std::vector<ASTNodeStatementConstPtr> renamed_constants{ };
		void check_instance_constant( std::string_view name );
		/// A copy of a generic class made for types.  It is a class like any
		/// other, but it can be made at any time, so its signatures, member
		/// variables and functions are each checked when first needed
		struct class_instance {
			TypePtr type;
			/// How deep its types are nested
			unsigned depth;
			/// Where it was first used, for errors
			impl::source_location where;
			/// Whether it is used other than in what std.refl.is_valid found not to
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
		std::vector<ASTNodeStatementFunctionUser *> waiting_defaults{ };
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
		void use_instance( std::size_t n );
		/// The class whose name a class's CONSTs start with
		[[nodiscard]] static std::string const &
		constants_of( ASTNodeStatementClass const &c );
		/// For an error in a copy of a generic class, where it was first used
		[[nodiscard]] std::string
		made_at_label( ASTNodeStatementClass const *c ) const;
		[[nodiscard]] static bool
		is_number_param( std::vector<std::string> const &numbers,
		                 std::string const &name );
		/// The CONSTs that numbers given to generic classes stand for
		std::map<std::int64_t, TypePtr> number_types{ };
		/// How many copies of each generic class were made that have numbers
		std::map<std::string, unsigned> number_copies{ };
		/// The top level ALIAS Name( of ... )s
		std::map<std::string, ASTNodeStatementAlias const *, std::less<>>
		  generic_aliases{ };
		/// What one stands for with those types, for those worked out already
		using alias_key =
		  std::pair<ASTNodeStatementAlias const *, std::vector<TypePtr>>;
		std::map<alias_key, TypePtr> generic_alias_types{ };
		std::set<alias_key> generic_aliases_in_progress{ };
		void register_generic_alias( ASTNodeStatementAlias const &a );
		/// The top level ALIASes can name only those written before them in the
		/// same file, or those of an imported library or the prelude
		void check_alias_order(
		  std::vector<ASTNodeStatementAlias const *> const &declared ) const;
		/// Name( of Type, ... ) for a generic ALIAS
		[[nodiscard]] TypePtr generic_alias_type( ASTNodeStatementAlias const &a,
		                                          ASTNodeExpressionTypeName &name );
		/// What a generic ALIAS stands for, with what was given to it, as written,
		/// in place of its names
		[[nodiscard]] static ASTNodeExpressionTypeNamePtr
		substitute_alias( ASTNodeExpressionTypeName const &body,
		                  std::vector<std::string> const &params,
		                  ASTNodeExpressionTypeName const &use );
		/// What stands for a number where a generic class has its types
		[[nodiscard]] TypePtr number_type( std::int64_t value );
		/// An argument for a number of a generic class
		[[nodiscard]] TypePtr number_argument( ASTNodeExpressionTypeName &name,
		                                       std::string const &what );
		/// The type of a generic class's copy for types, which is made when it
		/// is the first use of them
		[[nodiscard]] TypePtr
		instantiate_class( std::string const &name,
		                   std::vector<TypePtr> const &types,
		                   ASTNodeStatementClass const *alternative = nullptr );
		/// An error when a generic class's WHERE is FALSE for types
		std::optional<__int128>
		pack_index( class_info &ci,
		            std::vector<ast::ASTNodeExpression *> const &indices );
		void add_pack_access( ast::ASTNodeStatementClass &copy,
		                      std::string const &member, std::size_t count );
		void require_class_where( ASTNodeStatementClass const &generic,
		                          std::string const &full,
		                          std::vector<TypePtr> const &types );
		/// Resolves the signatures of an instance's functions, the first time
		void ensure_signed( class_info &ci );
		/// Checks the functions of an instance that the compiler calls on its
		/// own when there is an object of it
		void ensure_lifetime( class_info &ci, bool made_by_default );
		void check_pending_functions( );
		/// Checks what every instance needs for its code to be generated.  An
		/// instance that was only asked about, and does not check, is dropped
		void finish_class_instances( );
		/// Forgets an instance that does not check, and what mentions it
		void drop_class( TypePtr t );
		/// Whether code can be generated for a class now
		[[nodiscard]] bool is_complete( class_info const &ci );
		/// Works out the members of the classes that checked functions take and
		/// give
		void ensure_signature_members( );
		[[nodiscard]] class_info &class_of( ASTNodeStatementClass const *decl );
		/// The class whose member function is being checked, if any
		[[nodiscard]] class_info *current_class( );
		/// The class of self where code is checked: the current class, or in a
		/// lambda, the class of the self it captured, through nested lambdas
		[[nodiscard]] class_info *self_class( );
		/// self, the object a member function runs on.  Like a keyword, its case
		/// does not matter
		[[nodiscard]] static bool is_me( std::string_view name );
		[[nodiscard]] static bool is_old( std::string_view name );
		bool in_contract_clause = false;
		bool in_contract_post = false;
		bool in_contract_old = false;
		std::set<ASTNodeStatementClass const *> invariant_checked{ };
		/// The member variables that each function uses by name
		std::map<ASTNodeStatementFunctionUser const *, std::set<ASTNode const *>>
		  members_used{ };
		/// The members that an Invariant uses, also through the functions that it
		/// calls, can only be changed by their class, so they are PRIVATE
		void check_invariant_members( class_info const &ci );
		[[nodiscard]] static ASTNodeStatementVar *
		find_member( class_info const &ci, std::string_view name );
		[[nodiscard]] static bool has_method( class_info const &ci,
		                                      std::string_view name );
		/// PRIVATE members are only accessible to the class's own functions
		/// The class whose CONSTs can be used by name while checking a CONST
		/// or member variable of it outside its functions
		std::string const_owner{ };
		void check_access( Access access, class_info const &ci,
		                   std::string const &what );
		/// Works out the types of a class's member variables, checking their
		/// initializers.  A class cannot contain itself.  An array of it is not
		/// containing it, as the elements are on the heap
		void ensure_members( class_info &ci );
		// ************************************************************
		// WHEN
		// ************************************************************
		/// Which branch of a WHEN is taken
		[[nodiscard]] bool when_condition( ASTNodeExpression &condition );
		/// Puts the statements of the branch taken by the WHEN that is statement
		/// n of a block in its place, and returns how many there are.  The WHEN is
		/// destroyed, and a later node can have its address, so do not use the
		/// address of a statement to remember anything about it
		std::size_t expand_when( ASTNodeBlock &block, std::size_t n );
		/// Adds the members of the branches taken by a class's WHENs, and then
		/// sorts its members, which waits for that
		void resolve_whens( class_info &ci );
		/// Resolves the signatures of a class's functions and sorts them
		void sign_class( class_info &ci );
		/// The classes whose WHENs are being worked out
		std::set<class_info const *> resolving_whens{ };
		/// Those whose signatures were passed over, as their WHENs were not yet
		/// worked out
		std::set<class_info const *> unsigned_classes{ };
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
		[[nodiscard]] std::string not_plain( TypePtr t );
		/// Whether a type, or anything in it, has a destructor or copy
		/// constructor, which would run whatever its memory holds
		[[nodiscard]] bool has_lifetime( TypePtr t );
		/// The members of a LAYOUT UNION share their memory, and nothing says
		/// which one it holds, so they can only be plain values
		void check_union_member( ASTNodeStatementVar const &m, TypePtr t,
		                         std::string const &what );
		/// Whether a type has a LAYOUT UNION with a Float in it
		[[nodiscard]] bool has_float_union( TypePtr t, bool in_union = false );
		/// What a member of a LAYOUT UNION has depends on which one was last
		/// assigned, so only assigning to one is safe
		void check_union_access( class_info const &ci, ASTNodeExpression const &e,
		                         std::string const &member ) const;
		/// Notes the variable or member an assignment changes, and those it is in
		void note_assigned( ASTNodeExpression const *e );
		/// Before a class is constructed.  Constructing only needs its
		/// constructors, so a member initializer can make the class it is in,
		/// e.g. VAR children = Node[0] in CLASS Node
		void ensure_members_for_construction( class_info &ci );
		/// Registers a class's type, so that it can be used before its members
		/// are checked
		void register_class( ASTNodeStatementClass &c );
		// ************************************************************
		// Enums
		// ************************************************************
		/// Registers an ENUM's type.  Its numbers are worked out later, by
		/// number_enum, as they can use CONSTs
		void register_enum( ASTNodeStatementEnum &e );
		/// The number an ENUM's value is given with =: integer literals and
		/// CONSTs, and +, -, *, /, %, <<, >>, &, |, ^ and ! of them.  Empty when
		/// it is anything else, or does not fit in 65 bits
		[[nodiscard]] static std::optional<__int128>
		enum_number( ASTNodeExpression const &e );
		/// Works out the numbers of an ENUM's values, the first time
		void number_enum( ASTNodeStatementEnum const &decl );
		/// Which of an ENUM's values has a number, or empty
		[[nodiscard]] std::optional<std::size_t> enum_index( TypePtr t,
		                                                     __int128 number );
		/// An expression for the value of an ENUM with a number
		[[nodiscard]] ASTNodeExpressionPtr enum_literal( TypePtr t, __int128 number,
		                                                 ASTNode const &where );
		/// The function each ENUM's AS String calls, by its type
		std::map<TypePtr, ASTNodeStatementFunctionUser *> enum_texts{ };
		/// FUNCTION ( value AS Enum ) AS String
		///   SWITCH value
		///     CASE Enum.name
		///       RETURN "name"
		///     ...
		[[nodiscard]] ASTNodeStatementFunctionUser *enum_text( TypePtr t );
		/// Sorts a class's members and functions into constructors, the
		/// destructor and member functions
		void collect_class( class_info &ci );
		/// After the signatures are known: the copy and default constructors
		void classify_constructors( class_info &ci );
		/// Whether objects of type t can be copied.  A Handle itself can, in
		/// UNSAFE code; it is the classes holding one that cannot
		[[nodiscard]] bool type_copyable( TypePtr t );
		/// Why an object of type t cannot be given to another thread, or empty
		/// when it can.  An object is only ever in one place, so it is what a
		/// Handle refers to that two threads could share: a Handle on its own,
		/// or an object whose copies refer to the same thing
		[[nodiscard]] std::string not_sendable( TypePtr t,
		                                        std::set<TypePtr> &seen );
		/// A class that holds a Handle, or a member that cannot be copied, can
		/// only be moved, unless it has a copy constructor
		bool compute_copyable( class_info &ci );
		[[nodiscard]] bool compute_needs_destroy( class_info &ci );
		/// The variable an assignable expression refers to: a variable, a
		/// parameter, self, or a member of one of them.  Null otherwise
		[[nodiscard]] static ASTNode const *
		lvalue_root( ASTNodeExpression const &e );
		/// The CONST that an assignable expression is part of, through the
		/// elements of FOREACH loops over it, or null
		[[nodiscard]] static ASTNodeStatementConst const *
		constant_root( ASTNodeExpression const &e );
		/// Whether an assignable expression is an element of an array, or a
		/// member of one, whose storage moves when the array changes size
		[[nodiscard]] static bool through_index( ASTNodeExpression const &e );
		TypePtr check_construct( ASTNodeExpressionFunctionCall &call,
		                         class_info &ci );
		/// The constructor that makes a ci from args, in target.  Returns
		/// whether it is the implicit copy, for which target is null.  target is
		/// also null for the implicit constructor of a class that declares none
		bool resolve_constructor( class_info &ci,
		                          std::vector<ASTNodeExpression *> const &args,
		                          ASTNodeStatementFunctionUser const *&target,
		                          daw::vector<ast::TypeArgument> const &type_args =
		                            daw::vector<ast::TypeArgument>( ),
		                          bool *memberwise = nullptr );
		/// A call of a member function, on an object or on self
		[[nodiscard]] ASTNodeStatementFunctionUser *
		resolve_method( class_info &ci, std::string const &name,
		                std::vector<ASTNodeExpression *> const &args,
		                daw::vector<ast::TypeArgument> const &type_args =
		                  daw::vector<ast::TypeArgument>( ) );
		// ************************************************************
		// Names and types
		// ************************************************************
		void declare( std::string const &name, ASTNode const *decl );
		/// A variable or parameter of the current function
		[[nodiscard]] ASTNode const *find_local( std::string_view name ) const;
		/// Whether the prelude's code is being checked.  It does not see the
		/// functions and CONSTs of the program, whose names can be the same as
		/// those the prelude uses.  It does see its operators, such as the < of
		/// what is sorted
		[[nodiscard]] static bool in_prelude( );
		[[nodiscard]] static bool in_prelude_file( ASTNode const &n );
		/// A line, with its file's name when that is not the program's first
		[[nodiscard]] std::string line_name( std::uint32_t line,
		                                     ast::SourceFile file ) const;
		/// Whether a function or CONST cannot be used by what is being checked.
		/// The prelude's code sees only the prelude's, and a library's not the
		/// program's, whose names are not in the library's namespace.  Libraries
		/// can only name each other's when they import them, as the parser checks
		[[nodiscard]] bool is_hidden( ASTNode const &decl ) const;
		[[nodiscard]] bool has_plain_bytes( TypePtr t );
		void check_view_signature( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] bool is_any_view( TypePtr t );
		[[nodiscard]] std::string unknown_name( std::string_view name,
		                                        std::string otherwise );
		[[nodiscard]] bool
		returns_views( ast::ASTNodeStatementFunctionUser const &f );
		/// std.as_bytes( value ), with value as the object of p
		TypePtr check_as_bytes( ASTNodeExpressionMethodCall &p, TypePtr t );
		/// The top level CONSTs, in the order they are written
		std::vector<ASTNodeStatementConst *> top_constants{ };
		std::unordered_set<ASTNodeStatementConst const *>
		  constants_checked_early{ };
		/// How many of top_constants can be asked for by name.  A CONST cannot
		/// use one written after it
		std::size_t early_limit = 0;
		/// Whether all of top_constants are declared, until when one that is
		/// asked for by name can need declaring first
		bool constants_declared = false;
		/// The CONST being checked early.  Its value cannot call anything, as
		/// there are no signatures to call yet
		ASTNodeStatementConst const *early_constant = nullptr;
		/// Signatures and ALIASes can use CONSTs, so one that they ask for is
		/// checked and declared then, before the others
		void declare_early( std::string_view name );
		/// name without global., which only says where to start looking
		[[nodiscard]] static std::string_view
		without_global( std::string_view name );
		/// A top level CONST
		[[nodiscard]] ASTNode const *find_global( std::string_view name );
		/// One of a class that T stands for.  A library that was given the class
		/// can use it, though it cannot see the program's names
		/// For Type.name used as a value, the type of the CONST of the class that
		/// it names, or null when it names none
		[[nodiscard]] TypePtr class_const( ASTNodeExpressionTypeName &name );
		[[nodiscard]] ASTNode const *find_const_of( std::string const &owner,
		                                            std::string const &name );
		/// The top level CONSTs something asked for by name
		mutable std::unordered_set<ASTNode const *> looked_up{ };
		/// What a name in ( of ... ) of the class or function being checked stands
		/// for, or null
		[[nodiscard]] TypePtr bound_type( std::string_view name ) const;
		/// The names of the ALIASes that classes have
		std::unordered_set<std::string> class_alias_names{ };
		std::map<
		  std::pair<ASTNodeStatementClass const *, ASTNodeStatementAlias const *>,
		  TypePtr>
		  class_aliases{ };
		std::set<
		  std::pair<ASTNodeStatementClass const *, ASTNodeStatementAlias const *>>
		  aliases_in_progress{ };
		/// The copies of what they stand for that were checked, kept so that
		/// nothing refers to freed memory
		std::vector<ast::ASTNodeExpressionTypeIdPtr> alias_nodes{ };
		/// The class whose code or members are being checked, which for a lambda
		/// is the class it is in, or null
		[[nodiscard]] ASTNodeStatementClass const *class_around( ) const;
		[[nodiscard]] bool written_in( ASTNodeStatementClass const *c ) const;
		/// What an ALIAS in a class stands for, or null when it has none called
		/// name.  It is worked out when it is first used, as it can use names that
		/// are declared after it
		[[nodiscard]] TypePtr class_alias( ASTNodeStatementClass const &c,
		                                   std::string_view name );
		/// t.name, what the class that t is was given for its name in ( of ... ),
		/// or an ALIAS it has, or null
		[[nodiscard]] TypePtr type_member( TypePtr t, std::string_view name );
		/// An ALIAS that the class being checked has
		[[nodiscard]] TypePtr own_class_alias( std::string_view name );
		/// Class.Name or Class.Name.Other, for ALIASes in classes, or null
		[[nodiscard]] TypePtr dotted_class_alias( std::string_view name );
		/// T.U, what the class that T is was given for its U, or an ALIAS it has,
		/// or null
		[[nodiscard]] TypePtr bound_argument( std::string_view name );
		[[nodiscard]] TypePtr find_alias( std::string_view name );
		/// The CONSTs that Int32.Min, Int32.Max and so on are
		std::map<std::pair<TypePtr, bool>, ASTNodeStatementConst const *>
		  integer_limits{ };
		/// The highest, or lowest, value of an integer type
		[[nodiscard]] ASTNodeStatementConst const *integer_limit( TypePtr t,
		                                                          bool highest );
		/// The CONST of a name in ( of ... ) that stands for a number, of T.N, or
		/// that T's class has, or null
		[[nodiscard]] ASTNodeStatementConst const *
		number_named( std::string const &name );
		/// The type a name refers to, or null when it is not a type
		[[nodiscard]] TypePtr find_type( std::string_view name, unsigned rank );
		[[nodiscard]] TypePtr resolve_type( ASTNodeExpressionTypeId &t );
		/// Type.Name, without the array dimensions after it
		[[nodiscard]] TypePtr outer_member( ASTNodeExpressionTypeName &name );
		/// What an expression would be as a type, when it can be one: a name,
		/// or Type.Name, or null
		[[nodiscard]] ASTNodeExpressionTypeNamePtr
		written_type( ASTNodeExpression const &e );
		/// Name( of Type, ... ), without the array dimensions after it
		[[nodiscard]] TypePtr generic_type( ASTNodeExpressionTypeName &name );
		/// The type a node in an expression names when it is not a value, such
		/// as the element type in Type[count], or null
		[[nodiscard]] TypePtr named_type( ASTNodeExpression &e );
		/// Type[const 3, 4]: the element type, and each size, which has to be a
		/// positive constant the compiler can work out
		[[nodiscard]] TypePtr resolve_fixed_type( ASTNodeExpressionTypeName &name );
		/// The value of a fixed array's size: an integer constant, or +, -, *, /
		/// and % of them
		[[nodiscard]] static std::optional<__int128>
		constant_extent( ASTNodeExpression const &e );
		/// std.refl.typeof( x ) and std.refl.elementtype( T ), with rank array
		/// dimensions after them
		[[nodiscard]] TypePtr computed_type( ASTNodeExpressionReflection &r,
		                                     unsigned rank );
		/// The type a reflection query is about: its argument's type, or the
		/// argument when it names a type
		[[nodiscard]] TypePtr reflected_type( ASTNodeExpression &arg,
		                                      std::string_view query );
		[[nodiscard]] std::uint64_t type_alignment( TypePtr t );
		[[nodiscard]] std::uint64_t type_size( TypePtr t );
		/// Whether a type has a member variable or member function, or an
		/// array a method, of that name that can be used here
		[[nodiscard]] bool has_reflected_member( TypePtr t, std::string_view name );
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
		/// Whether an expression checks, for std.refl.is_valid: whether checking
		/// it, and the typed copies of generic functions it needs, finds no
		/// error.  After an error, what checking it changed is undone: copies
		/// that did not finish are put aside, and the states of the functions
		/// and classes it was in are restored
		[[nodiscard]] bool checks( ASTNodeExpression &e );
		/// What a check that finds an error has to put back
		struct check_snapshot {
			std::vector<std::pair<std::string, TypePtr>> const *bindings;
			ASTNodeStatementClass const *owner_class;
			std::map<class_info const *, CheckState> signature_states;
			unsigned checking_members;
			std::vector<ASTNodeStatementFunctionUser *> functions;
			std::size_t asked;
			std::map<ASTNodeStatementFunctionUser const *, CheckState> states;
			std::map<class_info const *, CheckState> member_states;
			std::map<class_info const *, CheckState> copyable_states;
			std::size_t copyable_depth;
			bool copyable_assumed;
			std::size_t instances;
			std::size_t warnings;
			function_context *context;
			std::size_t scopes;
			std::size_t catches;
			bool allow_any;
			ASTNodeExpression const *any_allowed;
			std::string owner;
			ast::pack_expansion *expansion;
			std::size_t serial;
			std::size_t early_limit;
			ASTNodeStatementConst const *early_constant;
			bool defer_evaluation;
			bool in_contract_clause;
			bool in_contract_post;
			bool in_contract_old;
			std::set<void const *> evaluating_annotations;
		};
		[[nodiscard]] check_snapshot take_snapshot( ) const {
			return check_snapshot{ outer_bindings,
			                       outer_class,
			                       signature_states,
			                       checking_members,
			                       pending_functions,
			                       asked_instances.size( ),
			                       states,
			                       member_states,
			                       copyable_states,
			                       copyable_depth,
			                       copyable_assumed,
			                       prog.instances.size( ),
			                       prog.warnings.size( ),
			                       ctx,
			                       ctx ? ctx->scopes.size( ) : 0U,
			                       ctx ? ctx->catches.size( ) : 0U,
			                       allow_any,
			                       any_allowed,
			                       const_owner,
			                       ast::current_expansion,
			                       next_constant_serial,
			                       early_limit,
			                       early_constant,
			                       defer_evaluation,
			                       in_contract_clause,
			                       in_contract_post,
			                       in_contract_old,
			                       evaluating_annotations };
		}
		/// The CONSTs made since serial.  They are in the order added, so they are
		/// the last
		[[nodiscard]] auto added_since( std::size_t serial ) {
			return std::find_if( pending_constants.begin( ),
			                     pending_constants.end( ),
			                     [&]( pending_constant const &p ) {
				                     return p.serial >= serial;
			                     } );
		}
		/// Undoes what a check that found an error changed since before was
		/// taken: copies that did not finish are put aside, and the states of the
		/// functions and classes it was in are restored
		void roll_back( check_snapshot const &before ) {
			pending_constants.erase( added_since( before.serial ),
			                         pending_constants.end( ) );
			// What was checked during the attempt may refer to what it set aside
			checked_expressions.clear( );
			ctx = before.context;
			outer_bindings = before.bindings;
			outer_class = before.owner_class;
			asked_instances.resize(
			  std::min( asked_instances.size( ), before.asked ) );
			checking_members = before.checking_members;
			pending_functions = before.functions;
			if( ctx ) {
				ctx->scopes.resize( before.scopes );
				ctx->catches.resize( before.catches );
			}
			allow_any = before.allow_any;
			any_allowed = before.any_allowed;
			const_owner = before.owner;
			ast::current_expansion = before.expansion;
			prog.warnings.resize( before.warnings );
			// What was being checked when the error came is checked again when
			// needed, and then reports it
			auto restore = []( auto &now, auto const &earlier ) {
				for( auto it = now.begin( ); it != now.end( ); ) {
					if( it->second == CheckState::Done ) {
						++it;
					} else if( auto b = earlier.find( it->first ); b != earlier.end( ) ) {
						it->second = b->second;
						++it;
					} else {
						it = now.erase( it );
					}
				}
			};
			auto unfinished = std::set<ASTNodeStatementFunctionUser const *>( );
			for( std::size_t n = before.instances; n < prog.instances.size( ); ++n ) {
				auto const *f = prog.instances[n].get( );
				if( auto it = states.find( f );
				    it == states.end( ) or it->second != CheckState::Done ) {
					unfinished.insert( f );
				}
			}
			restore( states, before.states );
			restore( member_states, before.member_states );
			restore( copyable_states, before.copyable_states );
			copyable_depth = before.copyable_depth;
			copyable_assumed = before.copyable_assumed;
			restore( signature_states, before.signature_states );
			for( auto const *f : unfinished ) {
				states.erase( f );
			}
			auto drop_cached = [&]( auto &cache ) {
				for( auto it = cache.begin( ); it != cache.end( ); ) {
					it = unfinished.contains( it->second ) ? cache.erase( it )
					                                       : std::next( it );
				}
			};
			drop_cached( instance_cache );
			drop_cached( expansions );
			drop_cached( specializations );
			drop_cached( bound_types );
			for( auto const &c : callables ) {
				if( unfinished.contains( c.function ) ) {
					if( auto it = callables_by_name.find( c.name );
					    it != callables_by_name.end( ) ) {
						std::erase_if( it->second, [&]( callable const &e ) {
							return unfinished.contains( e.function );
						} );
					}
				}
			}
			std::erase_if( callables, [&]( callable const &c ) {
				return unfinished.contains( c.function );
			} );
			auto kept = daw::vector<ast::ASTNodeStatementFunctionUserPtr>( );
			for( std::size_t n = before.instances; n < prog.instances.size( ); ++n ) {
				if( unfinished.contains( prog.instances[n].get( ) ) ) {
					discarded.push_back( std::move( prog.instances[n] ) );
				} else {
					kept.push_back( std::move( prog.instances[n] ) );
				}
			}
			prog.instances.resize( before.instances );
			for( auto &f : kept ) {
				prog.instances.push_back( std::move( f ) );
			}
			early_limit = before.early_limit;
			early_constant = before.early_constant;
			defer_evaluation = before.defer_evaluation;
			in_contract_clause = before.in_contract_clause;
			in_contract_post = before.in_contract_post;
			in_contract_old = before.in_contract_old;
			evaluating_annotations = before.evaluating_annotations;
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
			auto const before = take_snapshot( );
			try {
				check( );
				// The CONSTs of what was checked are part of whether it is valid
				auto const first = added_since( before.serial );
				auto made =
				  std::vector<pending_constant>( first, pending_constants.end( ) );
				pending_constants.erase( first, pending_constants.end( ) );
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
			roll_back( before );
			return false;
		}
		// ************************************************************
		// Carrying on after an error, for check_options::on_error
		// ************************************************************
		/// Thrown when something cannot be checked because of an error that was
		/// already given.  It is not a compile_error, so that nothing takes it to
		/// be a new one
		struct skipped_check {};
		/// The functions that were found to have an error, or to use one that
		/// does
		std::set<ASTNodeStatementFunctionUser const *> failed_functions{ };
		/// The errors given, as a copy of a generic function can find one again
		std::set<
		  std::tuple<ast::SourceFile, std::uint32_t, std::uint32_t, std::string>>
		  given_errors{ };
		[[nodiscard]] bool has_errors( ) const {
			return not given_errors.empty( );
		}
		/// Whether an error is given to on_error, and checking carries on.  Not
		/// while only asking whether something checks
		[[nodiscard]] bool recovers( ) const {
			return attempts == 0 and static_cast<bool>( options->on_error );
		}
		/// Gives error to on_error, unless it was already.  The same one can be
		/// found again outside of the function, without what names it
		void give( impl::compile_error const &error ) {
			for( auto const &[file, line, column, message] : given_errors ) {
				if( file == error.where.file and line == error.where.line and
				    column == error.where.column and
				    message.ends_with( error.message ) ) {
					return;
				}
			}
			given_errors.emplace(
			  error.where.file, error.where.line, error.where.column, error.message );
			options->on_error( error );
		}
		/// Runs step, and gives whether it finished.  When an error stops it, and
		/// errors are recovered from, the error is given and what step changed is
		/// undone
		template<typename Step>
		bool recover( Step step ) {
			if( not recovers( ) ) {
				step( );
				return true;
			}
			auto const before = take_snapshot( );
			try {
				step( );
				return true;
			} catch( impl::compile_error const &error ) {
				constraint_cycle = false;
				give( error );
			} catch( skipped_check const & ) {}
			roll_back( before );
			return false;
		}
		/// A reflection query that gives a value: its answer is a literal,
		/// which is checked and generated in its place
		[[nodiscard]] TypePtr check_reflection( ASTNodeExpressionReflection &r );
		struct evaluated_annotation {
			ASTNodeExpressionPtr value;
			TypePtr type = nullptr;
		};
		std::map<void const *, std::vector<evaluated_annotation>>
		  evaluated_annotations{ };
		std::set<void const *> evaluating_annotations{ };
		std::vector<ASTNodeStatementEnum const *> declared_enums{ };
		[[nodiscard]] std::vector<evaluated_annotation> const &evaluate_annotations(
		  void const *key, daw::vector<ASTNodeExpressionPtr> const &raw,
		  ASTNodeStatementClass const *owner_class, std::string const &what );
		[[nodiscard]] std::vector<evaluated_annotation>
		annotations_of( ASTNodeExpressionReflection &r );
		void check_all_annotations( );
		/// A FOREACH over std.refl.members( T ), std.refl.member_functions( T ),
		/// std.refl.enumerators( E ) or std.refl.annotations( ... ),
		/// as a copy of its body for each item that can be used here
		[[nodiscard]] ASTNodePtr
		unroll_reflection( ASTNodeStatementLoopForEach const &fe,
		                   ASTNodeExpressionReflection &r );
		/// The function a std.refl query about one is for
		[[nodiscard]] ASTNodeStatementFunctionUser &
		reflected_function( ASTNodeExpressionReflection const &r ) const;
		/// A reflected function's result type, or null when it has none
		[[nodiscard]] TypePtr reflected_result( ASTNodeStatementFunctionUser &f );
		/// The type that std.refl.overloads is given
		[[nodiscard]] TypePtr callable_type( ASTNodeExpression const &e );
		/// A FOREACH over std.refl.constructors( T ), std.refl.overloads( f ) or
		/// std.refl.parameters( c )
		[[nodiscard]] ASTNodePtr
		unroll_functions( ASTNodeStatementLoopForEach const &fe,
		                  ASTNodeExpressionReflection &r );
		[[nodiscard]] static bool is_any( TypePtr t );
		/// The CATCH an Any expression names
		[[nodiscard]] static ASTNode const *
		any_variable( ASTNodeExpression const &e );
		[[nodiscard]] static TypePtr decl_type( ASTNode const *decl );
		/// Whether a read-only parameter of type to can be given a from: a
		/// fixed array is seen as an array of its elements
		[[nodiscard]] bool views_as( TypePtr from, TypePtr to );
		void require_convertible( TypePtr from, TypePtr to,
		                          std::string_view what ) const;
		// ************************************************************
		// Functions
		// ************************************************************
		/// The names given to types in a declaration
		void check_type_names( std::string const &what,
		                       std::vector<std::string> const &names ) const;
		/// Whether a type, as written, uses a name that can be worked out from
		/// a type that matches it
		[[nodiscard]] static bool mentions( ASTNodeExpressionTypeName const &type,
		                                    std::string const &name );
		/// Why a function made for types cannot be called: its signature uses a
		/// T.Name that the class T is does not have
		std::unordered_map<ASTNodeStatementFunctionUser const *, std::string>
		  missing_names{ };
		/// The part of T.Name or T.U.Name that the type before it does not have,
		/// as a reason, or empty
		[[nodiscard]] std::string missing_name( std::string_view name );
		/// The same, for a type or an expression in a signature
		[[nodiscard]] std::string missing_name( ASTNodeExpression const *e );
		/// Finds what the signature of a function made for types is missing.  The
		/// types are those of outer_bindings.  Returns whether it can be called
		[[nodiscard]] bool
		has_signature_names( ASTNodeStatementFunctionUser const &f );
		/// Whether a function cannot be called, for that reason.  why is set to it
		/// when there is no other yet
		[[nodiscard]] bool misses_name( ASTNodeStatementFunctionUser const &f,
		                                std::string &why ) const;
		/// Resolves a non-generic function's parameter types and declared
		/// result type
		void prepare_signature( ASTNodeStatementFunctionUser &f );
		void check_default_values( ASTNodeStatementFunctionUser &f );
		void ensure_checked( ASTNodeStatementFunctionUser &f );
		/// The math and vector intrinsics.  Their parameters are generic, so each
		/// instance is checked for the types it was called with, and the result
		/// is worked out from them.  Returns false for any other intrinsic
		[[nodiscard]] bool check_vector_intrinsic( ASTNodeStatementFunctionUser &f,
		                                           std::string const &describe );
		/// The intrinsics the compiler provides, and their signatures
		void check_intrinsic( ASTNodeStatementFunctionUser &f );
		/// The types that are the same in C, and that any value C gives is valid
		/// for.  A CodePoint or an ENUM is not, as not every number is one
		[[nodiscard]] static bool is_foreign_value( TypePtr t );
		/// A value that is the same in C: a foreign value, or a class with
		/// LAYOUT C, which has the same memory as a C struct
		[[nodiscard]] bool is_c_value( TypePtr t );
		/// The function a C function pointer for a CFUNCTION parameter points
		/// to: a C function that makes the callable, which holds nothing, and
		/// calls it
		[[nodiscard]] ASTNodeStatementFunctionUser *
		callback_adapter( ASTNodeStatementFunctionUser const &f,
		                  ASTNodeStatementFunctionParam const &p );
		/// The function a task of the callable t runs, which calls it:
		/// FUNCTION ( $callable AS T )
		///   RETURN $callable( )
		[[nodiscard]] ASTNodeStatementFunctionUser *task_adapter( TypePtr t );
		void check_foreign( ASTNodeStatementFunctionUser &f );
		void check_exports( ASTNodeBlock &root );
		/// An assignment evaluates left to right.  The value is built before
		/// the place it goes is found, as building it can move an array's
		/// elements, so what the place's indices are is kept in hidden VARs
		/// first, in a block that replaces the assignment
		void order_assignment( ASTNodePtr &statement );
		/// How many of those VARs have been made, for their names
		std::size_t ordered_indices = 0;
		// Collects parameter references from any contract expression and enforces
		// constructor-Pre self rules and direct no-mutation rules.
		void collect_contract_expr(
		  std::vector<ASTNodeStatementFunctionParam const *> &parameters,
		  ASTNodeExpression const &e, ASTNodeStatementFunctionUser const *scope_fn,
		  bool allow_self,
		  std::vector<ASTNodeExpressionFunctionCall const *> *old_exprs = nullptr,
		  ASTNodeStatementFunctionParam const *result_param = nullptr,
		  bool inside_old = false );
		// Checks whether a function or member method is a read-only single-return
		// helper safe to inline-expand on both sides of a Pre/Post contract.
		[[nodiscard]] bool check_contract_getter(
		  ASTNodeStatementFunctionUser const &target, bool &uses_string_size,
		  std::vector<ASTNodeStatementFunctionUser const *> &visiting );
		// Whether e is a Tier-1 contract expression that can be safely emitted on
		// both the check side and the optimizer-assumption side of a call.
		[[nodiscard]] bool is_assumable_contract_expr(
		  ASTNodeExpression const &e, bool &uses_string_size,
		  ASTNodeStatementFunctionUser const *scope_fn,
		  std::vector<ASTNodeStatementFunctionUser const *> &visiting );
		void check_contracts( ASTNodeStatementFunctionUser &f, bool post,
		                      bool is_invariant = false );
		void check_all_invariants( );
		void check_function( ASTNodeStatementFunctionUser &f );
		// ************************************************************
		// Type CONST parameters
		// ************************************************************
		/// The type an argument names, or null when it is a value
		[[nodiscard]] TypePtr type_argument( ASTNodeExpression &arg );
		/// Takes the arguments that are types out of a call's arguments
		void take_type_args( daw::vector<ASTNodeExpressionPtr> &params,
		                     daw::vector<ast::TypeArgument> &type_args );
		/// The type given for parameter n, or null when it is given a value
		[[nodiscard]] static TypePtr
		type_at( daw::vector<ast::TypeArgument> const &type_args, std::size_t n );
		/// Works out the types of a FUNCTION Name( of T, ... ) from a call's
		/// arguments, by matching the types of its parameters with theirs
		struct deduction {
			checker &self;
			ASTNodeStatementFunctionUser const &f;
			std::vector<TypePtr> types;
			/// Why there are none
			std::string why{ };
			/// How many generic ALIASes are being looked through
			unsigned alias_depth = 0;

			[[nodiscard]] std::optional<std::size_t>
			index_of( std::string const &name ) const {
				auto const it =
				  std::find( f.type_params.begin( ), f.type_params.end( ), name );
				return it == f.type_params.end( )
				         ? std::nullopt
				         : std::optional(
				             static_cast<std::size_t>( it - f.type_params.begin( ) ) );
			}

			/// Whether a type uses one of the names that is not known yet
			[[nodiscard]] bool
			is_open( ASTNodeExpressionTypeName const &pattern ) const {
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					if( not types[n] and mentions( pattern, f.type_params[n] ) ) {
						return true;
					}
				}
				return false;
			}

			/// Whether pattern is just one of the names
			[[nodiscard]] std::optional<std::size_t>
			whole( ASTNodeExpressionTypeName const &pattern ) const {
				if( pattern.computed or pattern.element or pattern.outer or
				    pattern.rank > 0 or not pattern.extents.empty( ) or
				    not pattern.extent_exprs.empty( ) or
				    not pattern.type_args.empty( ) ) {
					return std::nullopt;
				}
				return index_of( pattern.identifier );
			}

			[[nodiscard]] bool match( ASTNodeExpressionTypeName const &pattern,
			                          TypePtr t ) {
				if( std::none_of( f.type_params.begin( ),
				                  f.type_params.end( ),
				                  [&]( auto const &name ) {
					                  return mentions( pattern, name );
				                  } ) ) {
					// Whether the argument converts to it is checked later
					return true;
				}
				auto const sizes =
				  std::max( pattern.extents.size( ), pattern.extent_exprs.size( ) );
				if( sizes > 0 ) {
					if( not is_fixed_array( t ) or t->extents.size( ) != sizes ) {
						return false;
					}
					t = self.prog.types.element_of( t );
				} else if( pattern.rank > 0 ) {
					if( not( is_array( t ) and t->rank == pattern.rank ) and
					    not( is_fixed_array( t ) and
					         t->extents.size( ) == pattern.rank ) ) {
						return false;
					}
					t = self.prog.types.element_of( t );
				}
				if( pattern.element ) {
					return match( *pattern.element, t );
				}
				if( auto const found = self.generic_aliases.find( pattern.identifier );
				    found != self.generic_aliases.end( ) and
				    not pattern.type_args.empty( ) and not pattern.outer ) {
					// A generic ALIAS is matched as what it stands for
					auto const &alias = *found->second;
					auto const *body =
					  ast::dyn_cast<ASTNodeExpressionTypeName>( alias.aliased_to.get( ) );
					if( not body or
					    alias.type_params.size( ) != pattern.type_args.size( ) or
					    alias_depth >= 16U ) {
						return false;
					}
					auto const expanded =
					  substitute_alias( *body, alias.type_params, pattern );
					++alias_depth;
					auto const result = match( *expanded, t );
					--alias_depth;
					return result;
				}
				if( pattern.type_args.empty( ) ) {
					auto const n = *index_of( pattern.identifier );
					if( types[n] and types[n] != t ) {
						why = std::format( "{} would be both {} and {}",
						                   f.type_params[n],
						                   type_name( types[n] ),
						                   type_name( t ) );
						return false;
					}
					types[n] = t;
					return true;
				}
				auto const *ci = self.class_of( t );
				if( not ci or not ci->decl->generic or
				    ci->decl->generic->name != pattern.identifier or
				    ci->decl->generic->type_params.size( ) !=
				      pattern.type_args.size( ) or
				    ci->decl->type_bindings.size( ) < pattern.type_args.size( ) ) {
					return false;
				}
				for( std::size_t n = 0; n < pattern.type_args.size( ); ++n ) {
					if( not match( *pattern.type_args[n],
					               ci->decl->type_bindings[n].second ) ) {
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
				auto pattern_of =
				  [&]( std::size_t n ) -> ASTNodeExpressionTypeName const * {
					return params[std::min( n, params.size( ) - 1U )]->type.get( );
				};
				// A literal takes its type from the other arguments when it can, so
				// they are first, then array literals, then numbers
				auto stage_of = []( ASTNodeExpression const &e ) {
					return is_untyped_literal( e ) ? 2
					       : ast::dyn_cast<ASTNodeExpressionArrayLiteral>( &e ) != nullptr
					         ? 1
					         : 0;
				};
				auto numbers = std::vector<TypePtr>( types.size( ) );
				for( int stage = 0; stage < 3; ++stage ) {
					for( std::size_t n = 0; n < args.size( ); ++n ) {
						auto const *pattern = pattern_of( n );
						if( stage_of( *args[n] ) != stage or not pattern or
						    ( stage > 0 and not is_open( *pattern ) ) or
						    std::none_of( f.type_params.begin( ),
						                  f.type_params.end( ),
						                  [&]( auto const &name ) {
							                  return mentions( *pattern, name );
						                  } ) ) {
							continue;
						}
						auto const t = self.check_expr( *args[n], nullptr );
						if( not t ) {
							why =
							  std::format( "Argument {} of {} has no value", n + 1, f.name );
							return false;
						}
						if( auto const name = whole( *pattern ); stage == 2 and name ) {
							// Several numbers have one type after widening
							auto &known = numbers[*name];
							auto const common = known ? common_type( known, t ) : t;
							if( not common ) {
								why = std::format(
								  "Argument {} of {} is {}, which does not match {}: {} would "
								  "be both {} and {}",
								  n + 1,
								  f.name,
								  type_name( t ),
								  pattern->display_name( ),
								  f.type_params[*name],
								  type_name( known ),
								  type_name( t ) );
								return false;
							}
							known = common;
							continue;
						}
						why.clear( );
						if( not match( *pattern, t ) ) {
							why = std::format(
							  "Argument {} of {} is {}, which does not match {}{}{}",
							  n + 1,
							  f.name,
							  type_name( t ),
							  pattern->display_name( ),
							  why.empty( ) ? "" : ": ",
							  why );
							return false;
						}
					}
				}
				for( std::size_t n = 0; n < types.size( ); ++n ) {
					types[n] = types[n] ? types[n] : numbers[n];
					if( not types[n] ) {
						why = std::format(
						  "The type {} of {} cannot be worked out from these arguments",
						  f.type_params[n],
						  f.name );
						return false;
					}
					if( bool const number =
					      is_number_param( f.number_params, f.type_params[n] );
					    number != ( types[n]->number != nullptr ) ) {
						why = std::format( "{} of {} is a {}, but would be {}",
						                   f.type_params[n],
						                   f.name,
						                   number ? "number" : "type",
						                   type_name( types[n] ) );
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
		candidate( ASTNodeStatementFunctionUser &f,
		           std::vector<ASTNodeExpression *> const &args,
		           daw::vector<ast::TypeArgument> const &type_args,
		           std::string &why );
		/// A copy of a function made for its Type CONST arguments, without
		/// those parameters, and for the types worked out for its ( of ... ).
		/// Their names stand for the types in it
		[[nodiscard]] ASTNodeStatementFunctionUser *
		bind_types( ASTNodeStatementFunctionUser &f,
		            daw::vector<ast::TypeArgument> const &type_args,
		            std::vector<TypePtr> const &deduced );
		/// An error for a call that gives a value where the function takes a
		/// type, or the other way, when that is why nothing accepts it
		void explain_type_arguments(
		  std::string const &name,
		  std::vector<ASTNodeStatementFunctionUser *> const &functions,
		  std::size_t count,
		  daw::vector<ast::TypeArgument> const &type_args ) const;
		/// What a function made for types, with no other parameters, gives when
		/// types alone decide it: a predicate such as one that returns
		/// std.refl.is_valid( ... ).  Empty when it has to run
		[[nodiscard]] std::optional<bool>
		predicate_result( ASTNodeStatementFunctionUser const &f );
		/// Follows statements that types decide to the RETURN they reach, and
		/// what it returns.  Returns whether to go on to the statement after n
		[[nodiscard]] static bool decide( ASTNode const &n,
		                                  ASTNodeExpression const *&result );
		// ************************************************************
		// WHERE
		// ************************************************************
		/// An expression as the program writes it, for messages, or empty for
		/// one that is not usual in a WHERE
		[[nodiscard]] static std::string source_text( ASTNodeExpression const &e );
		/// The part of a FALSE condition that makes it so: the operand of an AND
		[[nodiscard]] static ASTNodeExpression const &
		false_part( ASTNodeExpression const &e );
		/// The error behind a FALSE condition, when it comes from a
		/// std.refl.is_valid, in it or in the predicates it calls
		[[nodiscard]] static std::string error_behind( ASTNodeExpression const &e );
		/// Why a call with these argument types cannot choose f because of its
		/// WHERE, or empty when it can.  arg_types gives the untyped
		/// parameters their types
		[[nodiscard]] std::string
		unmet_where( ASTNodeStatementFunctionUser const &f,
		             std::vector<TypePtr> const &arg_types,
		             std::string const &class_name = std::string( ) );
		/// Whether the program can never call a function whose parameters all
		/// have types, as its WHERE is FALSE.  It is then not checked
		[[nodiscard]] bool is_excluded( ASTNodeStatementFunctionUser const &f );
		/// A copy of a function with a pack, for a call's arguments in the pack:
		/// a parameter for each, of the pack's type, or untyped so that the
		/// copy is made for each call's types.  Copying expands the uses of
		/// the pack, see pack_expansion.h.  When no FOREACH uses the pack, a
		/// literal argument stays a literal where the pack is passed on, so the
		/// copy is made for its value
		[[nodiscard]] ASTNodeStatementFunctionUser *
		expand_pack( ASTNodeStatementFunctionUser &f,
		             std::vector<ASTNodeExpression *> const &pack_args );
		struct default_value_type {
			decltype( ast::ASTNodeStatementFunctionParam::default_value ) value{ };
			TypePtr type = nullptr;
		};
		std::map<ASTNodeStatementFunctionParam const *, default_value_type>
		  default_types{ };
		[[nodiscard]] TypePtr default_type( ASTNodeStatementFunctionUser const &f,
		                                    std::size_t n );
		[[nodiscard]] std::vector<TypePtr>
		with_default_types( ASTNodeStatementFunctionUser const &f,
		                    std::vector<TypePtr> arg_types );
		[[nodiscard]] ASTNodeStatementFunctionUser *
		instantiate( ASTNodeStatementFunctionUser &generic,
		             std::vector<TypePtr> const &arg_types );
		/// Resolves a call of a FUNCTION or OPERATOR, checks its arguments and
		/// returns the function called, which is a typed instance when the
		/// definition is generic
		/// The function an ALIAS stands for, or name when it is not one
		[[nodiscard]] std::string function_alias( std::string const &name ) const;
		void check_function_alias( std::string const &alias,
		                           std::string const &target ) const;
		[[nodiscard]] ASTNodeStatementFunctionUser *
		resolve_call( std::string const &called, bool want_operator,
		              std::vector<ASTNodeExpression *> const &args,
		              TypePtr literal_hint,
		              daw::vector<ast::TypeArgument> const &type_args =
		                daw::vector<ast::TypeArgument>( ) );
		/// Whether an argument is a number's literal that can have type to: a
		/// whole number is any integer, and one with a point any float
		[[nodiscard]] bool literal_can_be( ASTNodeExpression const &e,
		                                   TypePtr literal, TypePtr to );
		/// Chooses among candidates that accept the number of arguments: the
		/// best match of the argument types.  A generic candidate is
		/// instantiated for the argument types
		[[nodiscard]] ASTNodeStatementFunctionUser *
		resolve_among( std::string const &name, std::string_view kind,
		               std::vector<ASTNodeStatementFunctionUser *> candidates,
		               std::vector<ASTNodeExpression *> const &args,
		               TypePtr literal_hint );
		/// Whether a call with count arguments can call f: parameters with
		/// default values can be left out from the end
		[[nodiscard]] static bool
		accepts_count( ASTNodeStatementFunctionUser const &f, std::size_t count );
		[[nodiscard]] bool
		is_instance( ASTNodeStatementFunctionUser const &f ) const;
		// ************************************************************
		// Expressions
		// ************************************************************
		/// Checks both operands of a binary operator.  A literal operand takes
		/// its type from the other operand
		std::pair<TypePtr, TypePtr> check_operands( ASTNodeExpression &left,
		                                            ASTNodeExpression &right,
		                                            TypePtr hint );
		TypePtr check_operator( ASTNodeExpressionOperatorCall &op, TypePtr hint );
		TypePtr check_call( ASTNodeExpressionFunctionCall &call, TypePtr hint );
		// ************************************************************
		// Arrays
		// ************************************************************
		/// The type of each lane of a vector, or the type itself for any other
		[[nodiscard]] TypePtr lane_type( TypePtr t );
		/// The mask a comparison of vectors of t's lanes gives
		[[nodiscard]] TypePtr mask_type( TypePtr t );
		[[nodiscard]] static bool is_mask( TypePtr t );
		/// Type( ... ) for a vector type: every lane zero, one value for every
		/// lane, a value for each lane, or Type( values, index ), the lanes from
		/// values[index] on
		/// Whether lanes can be loaded from and stored to t: an array or a fixed
		/// array with one size
		[[nodiscard]] static bool holds_lanes( TypePtr t );
		/// Element type of a 1-D array, 1-D fixed array, or contiguous view that
		/// can supply (or, when for_store is true, receive) SIMD lanes; nullptr
		/// otherwise
		[[nodiscard]] TypePtr lane_source_element( TypePtr t, bool for_store );
		TypePtr check_vector_construct( ASTNodeExpressionFunctionCall &call,
		                                TypePtr t );
		/// std.simd.shuffle( v, lanes... ) or shuffle( a, b, lanes... ): a vector
		/// of the given lanes, which are constants
		TypePtr check_shuffle( ASTNodeExpressionFunctionCall &call );
		/// std.compile.read_file( T, path {, endian} ): embeds a file's contents
		/// at compile time into read-only data
		TypePtr check_compile_read_file( ASTNodeExpressionFunctionCall &call );
		/// std.make_dispatch_table( h0, h1, ... ) /
		/// std.make_dispatch_table_with_default( fallback, h0, h1, ... ):
		/// creates a non-escaping local dispatch table of macro lambdas
		TypePtr check_make_dispatch_table( ASTNodeExpressionFunctionCall &call,
		                                   bool with_default );
		/// d( index, args... ): checks a dispatch table call
		TypePtr check_dispatch_call( class_info &ci,
		                             ASTNodeExpressionMethodCall &m );
		/// Whether an expression is a std.compile.read_file call
		[[nodiscard]] static bool is_embedded_file( ASTNodeExpression const &e );
		/// An operator with a vector operand: each lane is combined with the
		/// same lane of the other operand, or with the other operand when it is
		/// a number
		TypePtr check_vector_operator( std::string const &name, TypePtr l,
		                               TypePtr r, bool bitwise, bool shift,
		                               bool comparison );
		/// An index, count or size: an Int64
		void check_int64( ASTNodeExpression &e, std::string_view what );
		[[nodiscard]] std::uint64_t check_alignment( ASTNodeExpression &e,
		                                             std::string_view what );
		[[nodiscard]] std::optional<std::uint64_t>
		array_alignment_request( ASTNodeExpression const &e );
		void check_array_assignment_alignment( TypePtr t,
		                                       ASTNodeExpression const &left,
		                                       ASTNodeExpression const &right );
		/// Whether a name refers to a variable, parameter, CONST or member, which
		/// hides a type of the same name
		/// Whether a class's objects can be called: it has an OPERATOR ()
		[[nodiscard]] static bool has_call_operator( class_info const &ci );
		/// The lambda class a function belongs to, or null
		[[nodiscard]] class_info const *
		lambda_class_of( ASTNodeStatementFunctionUser const &f ) const;
		/// The lambda class of a type, or null
		[[nodiscard]] class_info const *lambda_class_of( TypePtr t ) const;
		/// Whether a value of the type refers to variables: a lambda that
		/// captures some, or an array of them.  Such a value is copied, never
		/// moved, so that only the lambda made where the variables are refers
		/// to them, and every copy has its own
		[[nodiscard]] bool holds_captures( TypePtr t ) const;
		/// FUNCTION( params ) ...: an object of a class of its own, with the
		/// function as its OPERATOR ().  It refers to each variable of the
		/// function it is in that its body names, so that it and the function
		/// use the same variable
		TypePtr check_lambda( ASTNodeExpressionLambda &l );
		/// Whether a lambda's function, or any typed copy of it, changes the
		/// variable it captures as capture
		[[nodiscard]] bool
		lambda_changes( class_info const &lc,
		                ASTNodeStatementFunctionParam const *capture ) const;
		/// A FUNCTION's name used as a value: an object of a CLASS with no
		/// members, whose OPERATOR ()( ...args ) calls the function.  The call's
		/// arguments choose among its overloads, as a call by name does
		[[nodiscard]] TypePtr function_object( std::string const &name,
		                                       ASTNode const &where );
		/// Whether a FUNCTION, or a DECLAREd one, has the name
		[[nodiscard]] bool is_function_name( std::string_view name ) const;
		/// object( args ) as the method call object.()( args ), which takes the
		/// arguments
		[[nodiscard]] static ASTNodeExpressionPtr
		object_call( ASTNodeExpressionPtr object,
		             daw::vector<ASTNodeExpressionPtr> &args,
		             ASTNode const &where );
		[[nodiscard]] bool names_a_value( std::string const &name );
		/// The OPERATOR [] of a class that obj[indices] calls
		[[nodiscard]] ASTNodeStatementFunctionUser *
		resolve_getter( class_info &ci, ASTNodeExpressionIndex &ix );
		/// The OPERATOR []= that writes back what getter gives: the one that
		/// takes the same index types and a value of the element type.  Null
		/// when there is none
		[[nodiscard]] ASTNodeStatementFunctionUser const *
		find_setter( class_info &ci, ASTNodeStatementFunctionUser const &getter );
		/// Whether an expression goes through an element of a class, which is a
		/// copy made by its OPERATOR []
		[[nodiscard]] static bool
		through_class_element( ASTNodeExpression const &e );
		/// Type[count] creates an array, otherwise array[index] is an element.
		/// with_args is set when the creation is followed by constructor
		/// arguments, Type[count]( args )
		TypePtr check_index( ASTNodeExpressionIndex &ix, bool with_args );
		/// Whether callee( args ) is Type[count]( args ), which makes an array,
		/// rather than a call of an object
		[[nodiscard]] bool creates_array( ASTNodeExpressionCall const &c );
		/// Type[count]( args ): each element is made with args
		TypePtr check_array_call( ASTNodeExpressionCall &c );
		/// {element, element...}: the elements must have one type after
		/// widening.  A hint of an array type gives the element type
		TypePtr check_array_literal( ASTNodeExpressionArrayLiteral &a,
		                             TypePtr hint );
		/// {{element, element...}, {element...}...} as a multidimensional array:
		/// a literal for each index of a dimension, all of the same size
		TypePtr check_shaped_literal( ASTNodeExpressionArrayLiteral &a, TypePtr t );
		/// {element, element...} as a fixed array: one element for each, in
		/// order with the last index changing fastest, each converted to the
		/// element type
		TypePtr check_fixed_literal( ASTNodeExpressionArrayLiteral &a, TypePtr t );
		// ************************************************************
		// Compile-time evaluation
		// ************************************************************
		/// The value of arithmetic on integer literals, or nothing when a step of
		/// it divides by zero or does not fit its type
		[[nodiscard]] static std::optional<__int128>
		literal_value( ASTNodeExpression const &e );
		/// Whether an untyped literal has a value: arithmetic on integers can
		/// divide by zero or not fit, which running it while compiling reports
		[[nodiscard]] static bool literal_has_value( ASTNodeExpression const &e );
		/// Whether a CONST's value is a constant already, so it is not worked out
		/// while compiling: a literal, a CONST of one, or AS of one
		[[nodiscard]] bool plain_constant( ASTNodeExpression const &e ) const;
		/// Whether a value is an array literal whose elements are constants
		[[nodiscard]] static bool
		constant_array_literal( ASTNodeExpression const &e );
		/// The classes that cannot be part of an evaluation now, as their members
		/// are being checked
		void find_incomplete( );
		void ensure_member_classes( class_info const &ci );
		/// What code generation needs of the program so far, so that what has
		/// been checked can run: every class complete, and the analyses of the
		/// functions checked.  They run again, on the whole program, at the end
		/// Only the functions that expressions can reach are analysed
		void prepare_evaluation( std::vector<ASTNode const *> const &expressions );
		/// Prepares and runs an evaluation.  A function it reaches that was not
		/// analysed is added to implicitly_called, and it is run again
		[[nodiscard]] std::vector<evaluation>
		run_evaluation( std::vector<ASTNode const *> const &expressions );
		/// The functions that can be run by expressions
		[[nodiscard]] std::set<ASTNodeStatementFunctionUser const *>
		reachable_functions( std::vector<ASTNode const *> const &expressions );
		/// The functions the analyses look at: all of them, or for an evaluation,
		/// the ones it can reach
		[[nodiscard]] auto const &analysed_functions( ) const {
			return analysis_scope ? *analysis_scope : prog.functions;
		}
		decltype( program::functions ) const *analysis_scope = nullptr;
		std::set<ASTNodeStatementFunctionUser const *> analysed{ };
		bool analysed_had_incomplete = false;
		std::size_t ensured_signature_functions = 0;
		std::set<TypePtr> prepared_classes{ };
		/// Functions that code generation calls with no call written, such as
		/// for String's work, as evaluations have met them
		std::set<ASTNodeStatementFunctionUser const *> implicitly_called{ };
		/// What prepare_evaluation depends on: how many functions are checked, how
		/// many classes there are, and how many have their members
		[[nodiscard]] std::array<std::size_t, 3> preparation_state( ) const;
		std::array<std::size_t, 3> prepared_for{ };
		/// Text that is the same for two checked expressions only when they have
		/// the same value, or empty when there is none: calls of functions, and
		/// operators that are built in, on literals
		[[nodiscard]] static std::optional<std::string>
		evaluation_key( ASTNodeExpression const &e );
		/// What evaluations have given, by evaluation_key and type.  Each runs in
		/// a process of its own, so the same call gives the same value
		std::map<std::pair<std::string, TypePtr>, evaluation> evaluated_values{ };
		/// What makes a CONST's value its constant, once worked out: a String's
		/// literal, or an array's read-only data
		void finish_constant( ASTNodeStatementConst *p, TypePtr t, bool evaluated );
		/// Whether CONSTs to work out wait, as the classes are not complete
		bool defer_evaluation = false;
		/// A CONST to work out: when its value is needed, or with the others at
		/// the end.  The function it is in, and where, are for its errors
		struct pending_constant {
			ASTNodeStatementConst *c;
			TypePtr t;
			ASTNodeStatementFunctionUser const *function;
			impl::source_location where;
			/// Counts up as they are added, which tells those of an attempt from
			/// the earlier ones though any can be worked out and removed
			std::size_t serial = 0;
		};
		std::vector<pending_constant> pending_constants{ };
		std::size_t next_constant_serial = 0;
		void add_pending_constant( pending_constant p ) {
			p.serial = next_constant_serial++;
			pending_constants.push_back( p );
		}
		/// The checker running, for value_of
		inline static checker *active = nullptr;
		/// A CONST's value, worked out first if it is waiting to be
		[[nodiscard]] static ASTNodeExpression const &
		value_of( ASTNodeStatementConst const *c );
		void force( ASTNodeStatementConst const &c );
		/// Works out CONSTs, all at once, and makes their values literals
		void evaluate_pending( std::vector<pending_constant> const &constants );
		/// The variable a checked expression uses, if any: what has no value
		/// while compiling.  Constants and functions do
		[[nodiscard]] std::string variable_used( ASTNodeExpression const &e );
		/// Works out the value of a checked expression of type t while
		/// compiling, as a literal.  what names it in errors.  When it uses a
		/// variable, or does what cannot be done while compiling, it is an error,
		/// or with may_not, empty.  A failure, such as a precondition violation,
		/// is always an error
		[[nodiscard]] std::optional<ASTNodeExpressionPtr>
		evaluate_value( ASTNodeExpression const &e, TypePtr t,
		                std::string const &what, bool may_not );
		/// Whether an expression can be worked out while compiling as far as
		/// can be told without running it.  When not, it is an error, or with
		/// may_not, false
		[[nodiscard]] bool evaluable( ASTNodeExpression const &e, TypePtr t,
		                              std::string const &what, bool may_not );
		/// The literal of what an evaluation gives, or why not as for
		/// evaluate_value
		[[nodiscard]] std::optional<ASTNodeExpressionPtr>
		decode_evaluation( evaluation const &result, ASTNodeExpression const &e,
		                   TypePtr t, std::string const &what, bool may_not );
		/// std.compile_error's message, as an error.  In a function made for a
		/// CONST parameter's value, it is at the call that made it, and in turn
		/// at the program's own call when that is in the prelude
		[[noreturn]] void compile_error( std::string const &message );
		// ************************************************************
		// CONST parameters
		// ************************************************************
		/// For a function made for CONST parameters' values: the call that made
		/// it, and the function that call is in
		std::map<
		  ASTNodeStatementFunctionUser const *,
		  std::pair<impl::source_location, ASTNodeStatementFunctionUser const *>>
		  specialized_at{ };
		std::map<std::string, ASTNodeStatementFunctionUser *> specializations{ };
		/// Functions with CONST parameters as they were before they were
		/// checked, which replaces each WHEN with the branch it takes.  A
		/// version for constants is copied from these, to take its own
		std::map<ASTNodeStatementFunctionUser const *, ast::ASTNodePtr>
		  unchecked_functions{ };
		/// A literal of a constant argument, which can be a CONST's value in
		/// another function, or empty when the argument is not a constant
		[[nodiscard]] std::optional<ASTNodeExpressionPtr>
		constant_argument( ASTNodeExpression const &e, TypePtr t );
		/// Type( literal ), which gives a number's literal its type.  Unlike AS,
		/// whose operand is an Int64, it can be any value of the type
		[[nodiscard]] static ASTNodeExpressionPtr
		typed_number( ASTNodeExpressionPtr literal, TypePtr t );
		/// What a checked x AS Type or Type( x ) of a built in number type
		/// converts, or null when e is neither
		[[nodiscard]] static ASTNodeExpression const *
		converted_number( ASTNodeExpression const &e );
		/// A call of a function with CONST parameters, whose arguments for them
		/// are constants, calls a version made for those values, where the
		/// parameters are CONSTs.  The function itself is for other calls
		[[nodiscard]] ASTNodeStatementFunctionUser *
		specialize( ASTNodeStatementFunctionUser &f,
		            std::vector<ASTNodeExpression *> const &args );
		/// Why a value of a type cannot be a CONST worked out while compiling, or
		/// empty when it can: numbers, Booleans, Char8s, Bytes, CodePoints,
		/// Strings, arrays of them, and classes of them that need no code to
		/// copy or destroy
		[[nodiscard]] std::string not_constant_type( TypePtr t );
		[[nodiscard]] std::string not_constant_type( TypePtr t,
		                                             std::set<TypePtr> &seen );
		[[nodiscard]] static ASTNodeExpressionPtr
		unsigned_literal( daw::uint128_t v, ASTNode const &where );
		/// An integer literal of a value.  A negative one is - applied to its
		/// magnitude, as the program writes it
		[[nodiscard]] static ASTNodeExpressionPtr
		integer_literal( __int128 v, ASTNode const &where );
		/// A literal of a value an evaluation gives: a token, then its bytes.
		/// i and u are 64 bit integers, I and U 128 bit ones as their low then
		/// high halves, f a double, t a length and that many units, and [ a count
		/// and that many values
		[[nodiscard]] ASTNodeExpressionPtr decode_constant( std::string const &data,
		                                                    std::size_t &at,
		                                                    TypePtr t,
		                                                    ASTNode const &where );
		/// CONST name = {...}: a fixed array, Type[const n], whose elements are
		/// constants.  {...} AS Type[] gives the element type
		TypePtr check_constant_array( ASTNodeStatementConst &c, TypePtr t );
		/// Whether an array CONST of the type can be read-only data: numbers,
		/// Booleans, Char8s and Bytes
		[[nodiscard]] static bool plain_element( TypePtr element );
		/// Whether an array literal's element is a constant: a literal, or a
		/// CONST of one
		[[nodiscard]] static bool constant_element( ASTNodeExpression const &e );
		/// obj[indices] = value for a class calls its OPERATOR []=.  Null when
		/// the target is not an element of a class
		TypePtr
		check_element_assignment( ASTNodeExpressionOperatorBuiltinAssignment &a );
		/// Whether a constructor can be called with one argument of type from,
		/// for AS.  generic is set when its parameter has no type
		[[nodiscard]] bool converts_from( ASTNodeStatementFunctionUser const &f,
		                                  TypePtr from, bool literal,
		                                  bool generic );
		[[nodiscard]] bool is_char8_view_source( TypePtr t );
		[[nodiscard]] bool can_user_implicitly_convert( TypePtr from, TypePtr to );
		bool apply_implicit_conversion( ASTNodeExpressionPtr &expr, TypePtr to,
		                                bool allow_temp_view );
		void
		apply_implicit_conversions( daw::vector<ASTNodeExpressionPtr> &params,
		                            ASTNodeStatementFunctionUser const &target );
		/// value AS Type, for a conversion that is not built in: the value's
		/// OPERATOR AS Type, or else a constructor of Type that takes the
		/// value.  A constructor with an untyped parameter is used only when
		/// nothing else converts
		TypePtr check_conversion( ASTNodeExpressionConvert &c, TypePtr from,
		                          TypePtr to );
		// In completion.cpp
		void offer( std::string_view name, std::string_view kind,
		            std::string detail );
		[[nodiscard]] static std::string
		signature_of( ASTNodeStatementFunctionUser const &f );
		void offer_global( std::string_view name, std::string_view prefix,
		                   std::string_view kind,
		                   ASTNodeStatementFunctionUser const *f );
		void offer_globals( std::string_view prefix );
		void offer_members( class_info &ci );
		void offer_std( std::string_view prefix );
		[[noreturn]] void complete_name( std::string_view name );
		[[noreturn]] void complete_member( ASTNodeExpressionMemberAccess &access );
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
		  { "resize",
		    ArrayMethod::Resize,
		    1,
		    std::numeric_limits<std::size_t>::max( ) },
		  { "clear", ArrayMethod::Clear, 0, 0 },
		  { "reserve", ArrayMethod::Reserve, 1, 1 },
		  { "fill", ArrayMethod::Fill, 1, 1 },
		  { "reverse", ArrayMethod::Reverse, 0, 0 },
		  { "slice", ArrayMethod::Slice, 1, 2 } };
		/// Whether only one dimensional arrays have the method
		[[nodiscard]] static bool one_dimensional( ArrayMethod m );
		/// The methods a fixed array has: none that change its size
		void check_fixed_method( ASTNodeExpressionMethodCall const &m, TypePtr t );
		/// The methods of arrays that are functions of the prelude, which are
		/// called with the array and the arguments
		static constexpr std::string_view prelude_array_methods[] = {
		  "find", "contains", "find_any", "matches_at", "sort", "unstable_sort" };
		[[nodiscard]] static bool is_prelude_array_method( std::string_view name );
		/// What a predicate of the prelude says about types
		[[nodiscard]] bool
		prelude_predicate( std::string_view name,
		                   std::initializer_list<TypePtr> types );
		TypePtr check_prelude_array_method( ASTNodeExpressionMethodCall &m,
		                                    TypePtr t );
		/// What a member function of an integer is given.  AndCarry is another of
		/// its type and a Boolean, and ThreeOfSameType three of its type
		enum class IntegerArgument {
			None,
			SameType,
			Count,
			AndCarry,
			ThreeOfSameType
		};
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
		[[nodiscard]] static std::optional<integer_method_info>
		integer_method( std::string_view name );
		/// The forms an operation on integers has: its plain name, and the ones
		/// that say what happens when the result does not fit
		enum : unsigned {
			Plain = 1,
			Checked = 2,
			Wrapped = 4,
			Saturated = 8,
			Overflowing = 16,
			Try = 32,
			Modes = 62
		};
		struct integer_operation {
			std::string_view operation;
			unsigned forms;
			IntegerArgument argument;
			IntegerSign sign;
			bool only_numbers = false;
		};
		static constexpr std::pair<std::string_view, unsigned> integer_endings[] = {
		  { "_checked", Checked },
		  { "_wrapped", Wrapped },
		  { "_saturated", Saturated },
		  { "_overflowing", Overflowing } };
		[[nodiscard]] static std::span<integer_operation const>
		integer_operations( );
		/// Every name that integer_method knows
		[[nodiscard]] static std::vector<std::string> integer_method_names( );
		[[nodiscard]] static bool has_sign( TypePtr t, IntegerSign sign );
		/// Whether a type has the member function of integers called name
		[[nodiscard]] static bool has_integer_method( TypePtr t,
		                                              std::string_view name );
		/// Int32.try_from( n ), and so on: functions of an integer type, which are
		/// functions of the prelude given the type
		[[nodiscard]] static bool is_integer_type_function( std::string_view name );
		/// How many lanes a vector has, and 0 for a number
		[[nodiscard]] static std::size_t lanes_of( TypePtr t );
		/// An integer, or a vector of integers
		[[nodiscard]] static bool has_integer_functions( TypePtr t );
		[[nodiscard]] ASTNodeExpressionPtr
		integer_type_call( TypePtr t, std::string_view name,
		                   daw::vector<ASTNodeExpressionPtr> &params,
		                   ASTNode const &where );
		[[nodiscard]] ASTNodeExpressionPtr
		enum_try_from_call( TypePtr t, daw::vector<ASTNodeExpressionPtr> &params,
		                    ASTNode const &where );
		/// x.algebraic_add( y ), and so on, of floating point numbers and vectors
		/// of them, which are functions of the prelude called with x and y
		TypePtr check_float_method( ASTNodeExpressionMethodCall &m, TypePtr t );
		/// n.add_wrapped( m ), and so on, which are functions of the prelude called
		/// with the number and the argument
		TypePtr check_integer_method( ASTNodeExpressionMethodCall &m, TypePtr t );
		TypePtr check_array_method( ASTNodeExpressionMethodCall &m, TypePtr t );
		/// The UTF-8 units of a string literal, with its escapes replaced
		[[nodiscard]] std::string literal_units( std::string_view text ) const;
		TypePtr check_expr_impl( ASTNodeExpression &e, TypePtr hint );
		/// What an expression checked as, in a function context with a hint.
		/// Choosing an overload checks its arguments again, and each of them
		/// its own, so without this a chain like a + b + c + ... takes time
		/// exponential in its length.  It holds within one statement
		struct checked_expression {
			function_context const *context;
			TypePtr result;
		};
		std::map<std::pair<ASTNodeExpression const *, TypePtr>, checked_expression>
		  checked_expressions{ };
		TypePtr check_expr( ASTNodeExpression &e, TypePtr hint );
		/// std.optimization.noinline( e ) / std.optimization.inline( e ): e has to
		/// call a function, and the mark moves to the node that makes the call
		void mark_noinline_call( ASTNodeExpression &e );
		/// TAIL_RETURN call: verifies caller/callee compatibility and moves the
		/// musttail mark to the call node
		void check_musttail_call( ASTNodeExpression &e );
		struct musttail_call_site {
			ASTNodeStatementFunctionUser const *caller;
			ASTNodeStatementFunctionUser const *callee;
			impl::source_location where;
		};
		std::vector<musttail_call_site> musttail_calls{ };
		/// A Handle is unsafe: it can only be used in an UNSAFE function
		void require_unsafe_for( TypePtr t ) const;
		// ************************************************************
		// Statements
		// ************************************************************
		void check_return( ASTNodeStatementReturn &r );
		/// Whether an expression is an integer the compiler can work out: literals,
		/// CONSTs, and +, -, *, &, |, ^ and conversions of them
		[[nodiscard]] static bool is_constant_integer( ASTNodeExpression const &e );
		/// Whether e is a reflection query that gave a value
		[[nodiscard]] static bool is_reflection( ASTNodeExpression const &e );
		/// The value of a checked Boolean expression when it is known from types
		/// alone: IS, and NOT, AND, OR and XOR whose value IS decides
		[[nodiscard]] static std::optional<bool>
		known_from_types( ASTNodeExpression const &e );
		/// A value the compiler works out: a Boolean, an integer or text
		using constant = std::variant<bool, __int128, std::string>;
		/// The value of a checked expression when it is a constant: literals,
		/// The literal of an array CONST that e names, or null
		[[nodiscard]] static ASTNodeExpressionArrayLiteral const *
		constant_array( ASTNodeExpression const &e );
		/// CONSTs, and comparisons of them.  Boolean operators are in
		/// constant_condition
		[[nodiscard]] static std::optional<constant>
		constant_value( ASTNodeExpression const &e );
		/// The units of a checked String expression the compiler can work out:
		/// literals, String CONSTs, reflection answers, and + of them
		[[nodiscard]] std::optional<std::string>
		constant_text( ASTNodeExpression const &e ) const;
		/// The value of a checked Boolean expression when it is a constant: TRUE
		/// and FALSE, values known from types, comparisons of constants, and
		/// NOT, AND, OR and XOR of them
		[[nodiscard]] static std::optional<bool>
		constant_condition( ASTNodeExpression const &e, unsigned depth = 0 );
		/// Whether a BREAK in n can leave the loop n is in.  BREAKs in nested
		/// loops leave those loops, and a branch whose condition is a constant
		/// is only counted when it can run
		[[nodiscard]] static bool can_break( ASTNode const &n );
		/// Whether a LOOP can be left by a BREAK.  RETURN leaves the function,
		/// so it does not make the code after the loop reachable
		[[nodiscard]] static bool
		loop_can_end( ASTNodeStatementLoopLoopEndLoop const &l );
		void warn( std::string message );
		/// A statement that is a call, whose result nothing takes.  Each is warned
		/// of once, however many copies of a generic function have it
		void warn_ignored_result( ASTNodeExpression const &e );
		/// A CASE value in a SWITCH on types
		[[nodiscard]] TypePtr case_type( ASTNodeSwitchCaseValue &v );
		/// SWITCH TYPEOF( expression ): the CASE for its type is chosen now, and
		/// is all that remains.  The others are not checked, as in a generic
		/// function they need not make sense for its types
		void check_switch_typeof( ASTNodeStatementSwitch &sw );
		/// SWITCH on an Any: the CASEs are types, and a CASE with one type sees the
		/// variable as that type
		void check_switch_any( ASTNodeStatementSwitch &sw );
		/// The OPERATOR that compares a SWITCH's value, whose type has no
		/// comparisons of its own
		[[nodiscard]] ASTNodeStatementFunctionUser const *
		switch_operator( std::string const &name, ASTNodeExpression *left,
		                 ASTNodeExpression *right, TypePtr t );
		/// SWITCH on an ENUM: without a DEFAULT, the CASEs must have all of its
		/// values, so that adding one shows each SWITCH that needs it
		void check_switch_enum( ASTNodeStatementSwitch &sw, TypePtr t );
		void check_switch_variant( ASTNodeStatementSwitch &sw, class_info &ci );
		/// The IS that is the whole condition of an IF, the only place where
		/// it can bind a payload
		ASTNodeExpression const *binding_allowed = nullptr;
		[[nodiscard]] std::optional<std::size_t>
		find_alternative( class_info &ci, std::string_view name );
		void check_switch( ASTNodeStatementSwitch &sw );
		/// A SWITCH on a constant whose CASEs are all constants: the CASE is
		/// chosen when compiling, after all of them are checked, and only it is
		/// generated, as for SWITCH TYPEOF
		void choose_constant_case( ASTNodeStatementSwitch &sw );
		/// FOREACH over a class: its size( ) AS Int64 and OPERATOR []( index AS
		/// Int64 ).  Changing the element needs the matching OPERATOR []=
		void check_foreach_class( ASTNodeStatementLoopForEach &fe, class_info &ci );
		/// When item is a FOREACH whose group is looped over by std.Iterable,
		/// replaces it with the loop that calls has_more( ) and pull( )
		void lower_foreach( ASTNodePtr &item );
		/// Whether FOREACH over a t goes through std.Iterable
		[[nodiscard]] bool is_iterated_by_point( TypePtr t );
		/// Groups that were copied only to work out their types
		std::vector<ASTNodeExpressionPtr> typed_groups{ };
		std::uint64_t lowered_loops = 0;
		void check_var( ASTNodeStatementVar &v );
		/// Whether n has a RETURN, or a BREAK or CONTINUE that is not inside a
		/// loop in n, which would leave a FINALLY.  With value_only, only a RETURN
		/// of a value counts, when in_loop is set
		[[nodiscard]] static bool leaves( ASTNode const *n, bool in_loop,
		                                  bool value_only = false );
		void check_try( ASTNodeStatementTry &t );
		void check_throw( ASTNodeStatementThrow &t );
		ASTNodeExpression const *statement_expression = nullptr;
		// Only the declaration immediately before this statement may defer
		// initialization.  No expression evaluating a bound may read an element
		// or run user code while the prefix and suffix are still uninitialized.
		void check_write_promise( ASTNodeExpressionFunctionCall const &call,
		                          ASTNode const *previous );
		void check_stmt( ASTNode &n, ASTNode const *preceding = nullptr );
		// ************************************************************
		// Program
		// ************************************************************
		void check_main( );
		/// Only some of what a LIB declaration can say is supported so far
		void check_lib_declaration( ASTNodeStatementDeclare const &d ) const;
		/// A DECLAREd function as a function with no body, so that calls,
		/// generic instances and code generation treat it like any other
		[[nodiscard]] ASTNodeStatementFunctionUser *
		make_declared( ASTNodeStatementDeclare const &d );
		// ************************************************************
		// What functions change
		// ************************************************************
		/// The variable an expression refers to, for working out what a
		/// function changes.  A member's name inside a member function is self,
		/// which is the function itself
		[[nodiscard]] ASTNode const *
		changed_root( ASTNodeExpression const *e,
		              ASTNodeStatementFunctionUser const &self ) const;
		template<typename Args>
		[[nodiscard]] bool
		passes_mutable( ASTNodeStatementFunctionUser const *target,
		                Args const &args, ASTNode const *root,
		                ASTNodeStatementFunctionUser const &self ) const {
			if( not target ) {
				return false;
			}
			for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
			     ++n ) {
				// A Handle that is worked out from one of root is to its memory too
				if( of_memory ? target->params[n]->changes_memory and
				                  handle_of( &*args[n], root, self )
				              : target->params[n]->is_mutable and
				                  changed_root( &*args[n], self ) == root ) {
					return true;
				}
			}
			return false;
		}
		/// Whether calling f changes the object it is called on, or, for
		/// of_memory, memory that it refers to
		[[nodiscard]] bool
		changes_self( ASTNodeStatementFunctionUser const *f ) const;
		using node_set = std::set<ASTNode const *>;
		/// The variables that a Handle, or an object with one in it, is of or is
		/// worked out from
		[[nodiscard]] node_set
		handle_roots( ASTNodeExpression const *e,
		              ASTNodeStatementFunctionUser const &self ) const;
		/// The object of a member function that is called by name, which is self
		[[nodiscard]] static node_set
		own_object( ASTNodeExpressionFunctionCall const &c,
		            ASTNodeStatementFunctionUser const &self );
		/// What a call of f gives out the Handles of, through what out has for
		/// place, in terms of the caller's variables: object is what f is called
		/// on
		template<typename Args>
		[[nodiscard]] node_set
		handles_out( ASTNodeStatementFunctionUser const &f,
		             std::map<ASTNode const *, node_set> const &out,
		             node_set const &object, Args const &args,
		             ASTNodeStatementFunctionUser const &self,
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
				for( std::size_t n = 0; n < args.size( ) and n < f.params.size( );
				     ++n ) {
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
		[[nodiscard]] bool
		handle_of( ASTNodeExpression const *e, ASTNode const *root,
		           ASTNodeStatementFunctionUser const &self ) const;
		/// Variables, and all those whose Handles they can hold
		[[nodiscard]] node_set handle_sources( node_set const &variables ) const;
		/// The variables that what is made from a value, by a copy or move, has
		/// Handles of.  A class with a copy constructor makes copies that have
		/// their own memory, but a function's own variable may be moved
		[[nodiscard]] node_set
		copied_roots( ASTNodeExpression const *value,
		              ASTNodeStatementFunctionUser const &self ) const;
		/// Finds what the variables in n are given Handles from, and what self
		/// returns them from.  Returns whether it found more than before
		bool find_handles( ASTNode const *n,
		                   ASTNodeStatementFunctionUser const &self );
		/// Whether a type is a Handle or has one in it, and whether it, or
		/// anything in it, has a copy constructor
		[[nodiscard]] std::pair<bool, bool> handle_facts( TypePtr t ) const;
		/// Whether a call writes to the memory that a Handle of root refers to:
		/// storing and copying to it, and a C function with no result, such as
		/// free, that is given it.  One with a result may only read it
		[[nodiscard]] bool
		writes_memory( ASTNodeExpressionFunctionCall const &c, ASTNode const *root,
		               ASTNodeStatementFunctionUser const &self ) const;
		/// Whether n moves the variable of the slice being looked at, or has a
		/// lambda in it that changes the variable, wherever that was made
		[[nodiscard]] bool ends_slice( ASTNode const &n ) const;
		/// Whether n can change root: by assigning to it or a member of it,
		/// passing it as a MUTABLE argument, or calling a member function on it
		/// that changes self
		[[nodiscard]] bool
		changes( ASTNode const *n, ASTNode const *root,
		         ASTNodeStatementFunctionUser const &self ) const;
		/// Whether an array method changes the array
		[[nodiscard]] static bool changes_array( ArrayMethod m );
		/// Works out which functions change memory that Handles of self or of
		/// their parameters refer to
		void analyse_memory_changes( );
		/// Works out which member functions change self, and which class
		/// parameters a function changes and so needs its own copy of
		void analyse_changes( );
		[[nodiscard]] static bool
		is_allowed_contract_foreign( ASTNodeStatementFunctionUser const &fn );
		[[nodiscard]] static bool
		is_disallowed_contract_intrinsic( ASTNodeStatementFunctionUser const &fn );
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
			auto defaults = [&]( ASTNodeStatementFunctionUser const *fn,
			                     std::size_t given ) {
				if( fn ) {
					for( std::size_t i = given; i < fn->params.size( ); ++i ) {
						recurse( fn->params[i]->default_value.get( ) );
					}
				}
			};
			if( auto const *b = ast::dyn_cast<ASTNodeBlock>( n ); b ) {
				each( b->body );
				return;
			}
			if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( n ); v ) {
				if( v->rhs ) {
					recurse( v->rhs.get( ) );
				} else if( auto const *ci = class_of( v->checked_type );
				           ci and ci->default_constructor ) {
					on_callee( ci->default_constructor );
				}
				return;
			}
			if( auto const *i = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( n ); i ) {
				if( i->static_condition ) {
					recurse( *i->static_condition ? i->true_block.get( )
					                              : i->false_block.get( ) );
					return;
				}
				recurse( i->condition.get( ) );
				recurse( i->true_block.get( ) );
				recurse( i->false_block.get( ) );
				return;
			}
			if( auto const *l = ast::dyn_cast<ASTNodeStatementLoopLoopEndLoop>( n );
			    l ) {
				recurse( l->loop_body.get( ) );
				recurse( l->step_body.get( ) );
				return;
			}
			if( auto const *fe = ast::dyn_cast<ASTNodeStatementLoopForEach>( n );
			    fe ) {
				recurse( fe->group.get( ) );
				on_callee( fe->size_function );
				on_callee( fe->has_function );
				on_callee( fe->getter );
				on_callee( fe->setter );
				recurse( fe->loop_body.get( ) );
				return;
			}
			if( auto const *sw = ast::dyn_cast<ASTNodeStatementSwitch>( n ); sw ) {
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
			if( auto const *r = ast::dyn_cast<ASTNodeStatementReturn>( n ); r ) {
				recurse( r->expression.get( ) );
				return;
			}
			if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>( n ); c ) {
				recurse( c->value.get( ) );
				return;
			}
			if( auto const *t = ast::dyn_cast<ASTNodeStatementThrow>( n ); t ) {
				recurse( t->value.get( ) );
				return;
			}
			if( auto const *t = ast::dyn_cast<ASTNodeStatementTry>( n ); t ) {
				recurse( t->body.get( ) );
				for( auto const &cc : t->catches ) {
					recurse( cc->body.get( ) );
				}
				recurse( t->finally_body.get( ) );
				return;
			}
			if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( n ); b ) {
				recurse( b->expression.get( ) );
				return;
			}
			if( auto const *a =
			      ast::dyn_cast<ASTNodeExpressionOperatorBuiltinAssignment>( n );
			    a ) {
				recurse( a->left.get( ) );
				recurse( a->right.get( ) );
				return;
			}
			if( auto const *fc = ast::dyn_cast<ASTNodeExpressionFunctionCall>( n );
			    fc ) {
				if( fc->object_call ) {
					recurse( fc->object_call.get( ) );
					return;
				}
				each( fc->params );
				if( fc->target ) {
					on_callee( fc->target );
					defaults( fc->target, fc->params.size( ) );
				} else if( fc->params.empty( ) ) {
					if( auto const *ci = class_of( fc->checked_type );
					    ci and ci->default_constructor ) {
						on_callee( ci->default_constructor );
					}
				}
				return;
			}
			if( auto const *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( n ); m ) {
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
			if( auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( n );
			    op ) {
				recurse( op->left.get( ) );
				recurse( op->right.get( ) );
				on_callee( op->target );
				return;
			}
			if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( n );
			    m ) {
				recurse( m->object.get( ) );
				return;
			}
			if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( n ); cv ) {
				recurse( cv->expression.get( ) );
				on_callee( cv->target );
				on_callee( cv->constructor );
				on_callee( cv->function );
				return;
			}
			if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( n ); ix ) {
				recurse( ix->target.get( ) );
				each( ix->indices );
				on_callee( ix->getter );
				on_callee( ix->setter );
				return;
			}
			if( auto const *c = ast::dyn_cast<ASTNodeExpressionCall>( n ); c ) {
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
			if( auto const *a = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( n );
			    a ) {
				each( a->elements );
				return;
			}
			if( auto const *t = ast::dyn_cast<ASTNodeExpressionIsType>( n ); t ) {
				recurse( t->expression.get( ) );
				return;
			}
			if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( n ); r ) {
				recurse( r->value.get( ) );
				return;
			}
			if( auto const *l = ast::dyn_cast<ASTNodeExpressionLambda>( n ); l ) {
				if( auto const *lc = lambda_class_of( l->checked_type ); lc ) {
					for( auto const *fn : class_functions( *lc ) ) {
						on_callee( fn );
					}
				}
				return;
			}
		}
		void verify_contract_callee(
		  ASTNodeStatementFunctionUser const *callee,
		  std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
		  std::set<ASTNodeStatementFunctionUser const *> &pure_visiting );
		void validate_contract_expr(
		  ASTNodeExpression const *e,
		  std::set<ASTNodeStatementFunctionUser const *> &pure_ok,
		  std::set<ASTNodeStatementFunctionUser const *> &pure_visiting );
		void check_contract_cycles( ASTNodeStatementFunctionUser const *root );
		void validate_contracts( );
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
		[[nodiscard]] static bool object_type( TypePtr t );
		[[nodiscard]] static ASTNodeExpression const *
		strip_brackets( ASTNodeExpression const *e );
		/// The movable variable an expression is, or null
		[[nodiscard]] static ASTNode const *
		movable_variable( ASTNodeExpression const *e, move_context const &moving );
		/// Whether an argument for parameter n of f is copied into it
		[[nodiscard]] static bool
		copied_into( ASTNodeStatementFunctionUser const *f, std::size_t n );
		/// The uses of movable variables in an expression, in the order they are
		/// evaluated, and the variables it gives a whole new value.  copies is
		/// whether the expression's value is copied into another place
		void find_uses( ASTNode const *n, bool copies, move_context &moving,
		                std::vector<variable_use> &uses, decl_set &defined ) const;
		/// What is live before a full expression, given what is live after it.
		/// Decides which of its uses that copy are moves: those of a variable
		/// that is not live after it, and is used only once in it.  extra_def is
		/// a VAR the statement declares
		[[nodiscard]] decl_set
		expression_live( std::vector<ASTNode const *> const &nodes, bool copies,
		                 decl_set const &after, move_context &moving,
		                 ASTNode const *extra_def = nullptr ) const;
		/// What is live before a statement, given what is live after it
		[[nodiscard]] decl_set statement_live( ASTNode const *n,
		                                       decl_set const &after,
		                                       move_context &moving ) const;
		/// The VARs declared in a block and the blocks inside it
		static void collect_vars( ASTNode const *n, decl_set &vars );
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
			/// What is put in the slot that errors currently go to
			type_set *slot = nullptr;
			/// The CATCH blocks whose error is thrown again
			std::set<ASTNode const *> rethrown{ };
			/// When not null, gets every function that is called
			std::vector<ASTNodeStatementFunctionUser const *> *callees = nullptr;
		};
		/// Adds what a call of f can throw to out, and what it puts in the slot
		/// it is given to the current slot
		void add_calls( ASTNodeStatementFunctionUser const *f, type_set &out,
		                throw_walk &walk ) const;
		/// The types n can throw, out of it.  current is the CATCH n is in, for
		/// THROW without a value
		void throws_of( ASTNode const *n, type_set &out, throw_walk &walk );
		/// Works out the types each function can throw, which grow through the
		/// calls until nothing changes.  Then makes sure that what runs while an
		/// error leaves, or that the compiler calls on its own, cannot throw
		void analyse_throws( );

		/// The function of a library that has this name
		[[nodiscard]] ASTNodeStatementFunctionUser &
		library_function( std::string const &name ) const;
		/// Makes the error functions of isolated entries, for the types their
		/// throw analysis found.  Whether any were made
		[[nodiscard]] bool add_isolated_errors( );
		/// Fails when std.process.isolate cannot call a function of type t
		void check_isolated_target( TypePtr t );
		/// Finds the moves of one function.  Gives whether it made a parameter
		/// owned, which can make more moves in the functions that call it
		bool analyse_function_moves( ASTNodeStatementFunctionUser &f );
		/// Finds the moves of every function.  A function that moves a parameter
		/// on owns it, so its callers can move into it; repeat until no more
		/// parameters become owned
		void analyse_moves( );
		/// The parts of the prelude's text support that the compiler calls
		void find_string_functions( );
		/// An OPERATOR has no namespace, so a library's has to be for a type of
		/// its own, or two libraries could have the same one
		void check_library_operator( ASTNodeStatementFunctionUser const &f ) const;
		void run( ASTNodeBlock &root );
		/// A lambda that changes a member of self, or self, cannot be copied: a
		/// copy has its own copy of self's members, which it could only read
		void restrict_lambda_copies( );
		/// OPERATOR [] gives an element and OPERATOR []= changes one.  Neither
		/// can change its arguments
		void check_index_operators( class_info const &ci );
		/// Each OPERATOR AS Type of a class converts to a different type, which
		/// is not the class itself
		void check_conversion_operators( class_info const &ci );
		// ************************************************************
		// Elements of classes that are changed
		// ************************************************************
		/// Marks the elements of classes that changing e changes: each is read
		/// with OPERATOR [], changed, and written back with OPERATOR []=
		void mark_changed_place( ASTNodeExpression const &e,
		                         bool check_readonly = true );
		/// Fails if mutating e would mutate a READONLY VAR or a READONLY member
		/// outside its class's constructor
		void check_not_readonly( ASTNodeExpression const &e );
		template<typename Args>
		void mark_mutable_arguments( ASTNodeStatementFunctionUser const *target,
		                             Args const &args ) {
			if( not target ) {
				return;
			}
			for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
			     ++n ) {
				if( target->params[n]->is_mutable ) {
					mark_changed_place( *args[n] );
				}
			}
		}
		void find_capture_sources( );
		/// The variable an expression refers to.  One that a lambda captures is
		/// the function's own variable, however many lambdas it goes through
		[[nodiscard]] ASTNode const *original_root( ASTNodeExpression const &e );
		/// Whether two variables can be the same object, or one a part of the
		/// other: self's declaration is the member function it is in
		[[nodiscard]] bool same_object( ASTNode const *a, ASTNode const *b ) const;
		/// Member-access chain from the root variable, stopping before any
		/// dynamic index.  Two paths with the same root are disjoint when they
		/// diverge at two different member variables before any index
		[[nodiscard]] static std::vector<ASTNodeStatementVar const *>
		member_path( ASTNodeExpression const *e );
		[[nodiscard]] bool expressions_may_alias(
		  ASTNode const *root_a, ASTNodeExpression const *expr_a,
		  ASTNode const *root_b, ASTNodeExpression const *expr_b ) const;
		/// What the calls seen so far take as MUTABLE or change, for
		/// check_held_element
		struct mutable_use {
			ASTNode const *root;
			ASTNodeExpression const *expr;
		};
		std::vector<mutable_use> mutable_uses{ };
		/// When a statement or call changes place, and it is an element or part
		/// of one, nothing nested in it, from mutable_uses[first], can change the
		/// same variable: that could move the element.  They are MUTABLE uses of
		/// one variable, as passing it twice is
		void check_held_element( ASTNode const &at, ASTNodeExpression const &place,
		                         std::size_t first ) {
			// An element of a class, one of OPERATOR [], counts as an array's does
			auto const *part = &place;
			while( true ) {
				if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( part );
				    b ) {
					part = b->expression.get( );
				} else if( auto const *m =
				             ast::dyn_cast<ASTNodeExpressionMemberAccess>( part );
				           m ) {
					part = m->object.get( );
				} else {
					break;
				}
			}
			auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( part );
			bool const is_element =
			  ( ix and not ix->created_element ) or through_index( place );
			auto const *root = is_element ? original_root( place ) : nullptr;
			if( not root ) {
				return;
			}
			for( auto n = first; n < mutable_uses.size( ); ++n ) {
				if( expressions_may_alias(
				      root, &place, mutable_uses[n].root, mutable_uses[n].expr ) ) {
					auto const here = impl::location_scope( at.line, at.file );
					fail(
					  "A statement that changes an element of a variable cannot also "
					  "pass that "
					  "variable as mutable, as that could move the element.  Do that in "
					  "a "
					  "statement before" );
				}
			}
		}
		/// check_held_element for what a call changes, then adds that to
		/// mutable_uses for what the call is nested in
		template<typename Args>
		void note_mutable_uses( ASTNode const &call,
		                        ASTNodeStatementFunctionUser const *target,
		                        ASTNodeExpression const *object,
		                        bool changes_object, Args const &args,
		                        std::size_t first ) {
			auto places = std::vector<ASTNodeExpression const *>( );
			if( object and ( changes_object or ( target and target->mutates_me ) ) ) {
				places.push_back( object );
			}
			for( std::size_t n = 0;
			     target and n < args.size( ) and n < target->params.size( );
			     ++n ) {
				if( target->params[n]->is_mutable ) {
					places.push_back( &*args[n] );
				}
			}
			for( auto const *place : places ) {
				check_held_element( call, *place, first );
			}
			for( auto const *place : places ) {
				if( auto const *root = original_root( *place ); root ) {
					mutable_uses.push_back( { root, place } );
				}
			}
			// A lambda that changes what it captured, called or passed on
			auto const note_captures = [&]( ASTNodeExpression const *e ) {
				auto const *ci =
				  e and e->checked_type ? class_of( e->checked_type ) : nullptr;
				if( not ci or not ci->is_lambda ) {
					return;
				}
				for( auto const &c : ci->captures ) {
					if( c.changed ) {
						if( auto const *root = original_root( *c.source ); root ) {
							mutable_uses.push_back( { root, &*c.source } );
						}
					}
				}
			};
			note_captures( object );
			for( auto const &arg : args ) {
				note_captures( &*arg );
			}
			// A member function's call of another, on self
			if( not object and target and target->owner and
			    not target->is_constructor and target->mutates_me ) {
				mutable_uses.push_back( { target, nullptr } );
			}
		}
		/// Two MUTABLE arguments (or a MUTABLE argument and the object of a
		/// member function that changes it) cannot refer to the same variable
		template<typename Args>
		void check_mutable_aliasing( ASTNode const &call,
		                             ASTNodeStatementFunctionUser const *target,
		                             ASTNodeExpression const *object,
		                             Args const &args ) {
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
			} else if( not object and target->owner and not target->is_constructor and
			           target->mutates_me ) {
				mutated.push_back( { target, nullptr, true, false } );
			}
			for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
			     ++n ) {
				if( target->params[n]->is_mutable ) {
					if( auto const *r = original_root( *args[n] ); r ) {
						bool const is_index = ast::dyn_cast<ASTNodeExpressionIndex>(
						                        strip_brackets( &*args[n] ) ) != nullptr;
						for( auto const &prev : mutated ) {
							if( expressions_may_alias(
							      prev.root, prev.expr, r, &*args[n] ) ) {
								// swap( a[i], a[j] ) and std.swap( a[i], a[j] ) swap two
								// elements in place
								bool const is_swap_fn =
								  target->intrinsic == "swap" or
								  ( ast::is_prelude( target->file ) and
								    ( target->name == "std.swap" or target->name == "swap" ) );
								if( is_swap_fn and is_index and prev.is_index and
								    not prev.is_self ) {
									continue;
								}
								fail( prev.is_self ? "Cannot pass an object as mutable to a "
								                     "member function that also changes it"
								                   : "The same variable cannot be passed as "
								                     "mutable more than once in a call" );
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
		void check_lambda_changes( ASTNode const &call,
		                           ASTNodeStatementFunctionUser const *target,
		                           ASTNodeExpression const *object,
		                           Args const &args ) {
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
			for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
			     ++n ) {
				if( target->params[n]->is_mutable ) {
					used.push_back( original_root( *args[n] ) );
				}
			}
			auto const here = impl::location_scope( call.line, call.file );
			for( auto const *lc : lambdas ) {
				for( auto const &c : lc->captures ) {
					auto const in_memory = memory_changes.find( c.decl.get( ) );
					auto const of_handles =
					  in_memory != memory_changes.end( ) and in_memory->second;
					if( not lambda_changes( *lc, c.decl.get( ) ) and not of_handles ) {
						continue;
					}
					auto const *root = original_root( *c.source );
					// It can hold a Handle of the object, and not be part of it
					auto const changed =
					  of_handles ? handle_sources( { root } ) : node_set{ root };
					for( auto const *u : used ) {
						auto name = std::string_view( target->name );
						if( name.starts_with( "__array_" ) ) {
							name.remove_prefix( 8 );
							if( name.ends_with( "_by" ) ) {
								name.remove_suffix( 3 );
							}
						}
						fail_if(
						  std::any_of( changed.begin( ),
						               changed.end( ),
						               [&]( auto const *v ) {
							               return same_object( u, v );
						               } ),
						  std::format(
						    "The lambda at line {} changes {} while {} uses it.  Make the "
						    "change after the call",
						    lc->decl->line,
						    c.decl->name,
						    name == "()"
						      ? std::string_view( "the function it is called by" )
						      : name ) );
					}
				}
			}
		}
		/// Whether n can change, or move, the variable that source is part of
		[[nodiscard]] bool
		changes_source( ASTNode const *n, ASTNode const *root,
		                ASTNodeExpression const *source,
		                ASTNodeStatementFunctionUser const &self );
		/// e, when it is a call of an array's slice( ), or null
		[[nodiscard]] static ASTNodeExpressionMethodCall const *
		slice_call( ASTNodeExpression const *e );
		/// Whether an expression is a variable, or a part of one, that is in
		/// memory for as long as the variable is, not a copy made to read it
		[[nodiscard]] static bool is_lasting( ASTNodeExpression const *e );
		/// When e is a slice whose result is only read, by the call or loop that
		/// is during: has it refer to the array it is of, unless during could
		/// change that.  Every other slice is a copy
		void mark_slice( ASTNodeExpression const *e, ASTNode const &during,
		                 ASTNodeStatementLoopForEach const *loop = nullptr );
		/// The arguments of a call that are slices and are only read
		template<typename Args>
		void mark_slice_arguments( ASTNode const &call,
		                           ASTNodeStatementFunctionUser const *target,
		                           Args const &args ) {
			if( not target or
			    is_one_of(
			      target->intrinsic,
			      { "array_address", "array_handle", "array_own_handle", "asm" } ) ) {
				// Where the elements are can be kept
				return;
			}
			bool const is_c = not target->foreign_name.empty( ) and
			                  not ast::is_system( target->file );
			for( std::size_t n = 0; n < args.size( ) and n < target->params.size( );
			     ++n ) {
				auto const &param = *target->params[n];
				if( is_c and is_array( param.checked_type ) and
				    get_type_info( prog.types.element_of( param.checked_type ) ).kind ==
				      TypeKind::Char8 ) {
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
		void mark_changed_elements( ASTNode const *n );
		void mark_all_changed_elements( );
		[[nodiscard]] bool is_view_type( TypePtr t );
		[[nodiscard]] bool is_mutable_view_type( TypePtr t,
		                                         std::set<TypePtr> &seen );
		[[nodiscard]] bool is_mutable_view_type( TypePtr t );
		[[nodiscard]] bool is_non_escaping( TypePtr t, std::set<TypePtr> &seen );
		[[nodiscard]] bool is_non_escaping( TypePtr t );
		/// Enforces non-escaping rules, scope containment, and lexical mutation
		/// locking for View( of T ), MutableView( of T ), and any class or lambda
		/// that holds one
		void check_all_views( );
		void check_function_views(
		  ast::ASTNodeStatementFunctionUser const &f,
		  std::vector<ast::ASTNodeExpression const *> const &extra = { } );
		/// Whether calling f can leave a view that it is given somewhere that
		/// outlives the call.  Its body is checked first, and what cannot be seen
		/// into is taken to keep
		[[nodiscard]] bool keeps_views( ASTNodeStatementFunctionUser const *f );
		/// What keeps_views has found, and the functions being checked now
		std::map<ASTNodeStatementFunctionUser const *, bool> keeps_views_of{ };
		std::set<ASTNodeStatementFunctionUser const *> checking_views{ };
		[[nodiscard]] static std::vector<ASTNodeStatementFunctionUser *>
		class_functions( class_info const &ci );
	};
} // namespace daw::basically::check::detail
