// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/check/types.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

#include <functional>
#include <llvm/ADT/APFloat.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DIBuilder.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Verifier.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace daw::basically::ast {
	struct ASTNode;
	struct ASTNodeExpression;
	struct ASTNodeExpressionArrayLiteral;
	struct ASTNodeExpressionCall;
	struct ASTNodeExpressionIndex;
	struct ASTNodeExpressionFunctionCall;
	struct ASTNodeExpressionMethodCall;
	struct ASTNodeExpressionValueString;
	struct ASTNodeStatementConst;
	struct ASTNodeExpressionLambda;
	struct ASTNodeStatementFunctionParam;
	struct ASTNodeStatementFunctionUser;
	struct ASTNodeStatementLoopForEach;
	struct ASTNodeStatementVar;
	struct ASTNodeStatementTry;
} // namespace daw::basically::ast

namespace daw::basically::check {
	struct program;
	struct class_info;
} // namespace daw::basically::check

namespace daw::basically::compile {
	/// Where BREAK and CONTINUE go in the innermost loop
	struct loop_targets {
		llvm::BasicBlock *break_to;
		llvm::BasicBlock *continue_to;
		/// The number of scopes outside the loop.  Leaving the loop destroys the
		/// objects of the scopes inside it
		std::size_t scope_depth;
	};

	/// An object to destroy when its scope or full expression ends.  For a
	/// temporary element of a class that is changed in place, instead a write
	/// back: a call of the class's OPERATOR []= with the element
	struct cleanup {
		llvm::Value *object;
		check::TypePtr type;
		/// The VAR or parameter it is, or null for a temporary
		ast::ASTNode const *decl;
		/// For a write back, the OPERATOR []=, the object it changes and the
		/// index arguments
		ast::ASTNodeStatementFunctionUser const *setter = nullptr;
		llvm::Value *me = nullptr;
		std::vector<llvm::Value *> indices{ };
		/// For a variable that can be moved from, whether it still holds its
		/// object.  It is destroyed only then
		llvm::Value *flag = nullptr;
		/// An object built for an owned parameter, which the function destroys
		/// once it is called.  Until then, an error destroys it
		bool owned_argument = false;
		/// Instead of an object: a TRY whose FINALLY runs here
		ast::ASTNodeStatementTry const *finally = nullptr;
		/// object is an error value, a tagged union, such as what a CATCH that
		/// catches anything holds
		bool error_value = false;
		/// object is the heap block of a large error, which is only freed
		bool free_block = false;
		/// For a READONLY VAR local: the token from llvm.invariant.start.p0,
		/// ended by llvm.invariant.end.p0 before destruction or scope exit
		llvm::Value *invariant_token = nullptr;
		std::uint64_t invariant_size = 0;
	};

	/// Where an error goes in the innermost TRY: its CATCH blocks, once the
	/// objects of the scopes from depth inward are destroyed
	struct try_target {
		std::size_t depth;
		llvm::BasicBlock *handler;
		/// Where the TRY's body puts an error, and the bytes it has for the value
		llvm::Value *slot;
		std::uint64_t payload;
	};

	/// The running state of a FOREACH loop, for finding its element
	struct foreach_state {
		ast::ASTNodeStatementLoopForEach const *loop;
		/// The group when it is a value the loop keeps.  Null when the group is
		/// a variable, whose address is worked out at each use
		llvm::Value *group;
		/// The index of the current element, an Int64
		llvm::Value *index;
		/// The element, when it is made once for each time around the loop
		llvm::Value *element = nullptr;
	};

	enum class ArithmeticOp { Add, Subtract, Multiply, Divide, Remainder };

	/// What integer arithmetic gives when its result does not fit: a
	/// precondition violation, the result modulo 2^N, or the nearest value
	enum class OnOverflow { Trap, Wrap, Saturate };

	struct generate_code_state {
		std::unique_ptr<llvm::LLVMContext> owned_ctx =
		  std::make_unique<llvm::LLVMContext>( );
		llvm::LLVMContext &ctx = *owned_ctx;
		llvm::IRBuilder<> builder{ ctx };
		std::unique_ptr<llvm::Module> module =
		  std::make_unique<llvm::Module>( "basically", ctx );

		/// Debug information, when it is made
		std::unique_ptr<llvm::DIBuilder> debug{ };
		llvm::DICompileUnit *debug_unit = nullptr;
		llvm::DIFile *debug_program_file = nullptr;
		/// Every source file, numbered by ast::SourceFile
		std::vector<llvm::DIFile *> debug_files{ };
		/// The function being generated, when it has debug information
		llvm::DISubprogram *debug_function = nullptr;
		/// True when only source locations are emitted for backend diagnostics
		bool debug_locations_only = false;
		std::map<check::TypePtr, llvm::DIType *> debug_types{ };

		/// Starts debug information for the program in path
		void debug_begin( std::vector<std::string> const &paths,
		                  bool locations_only = false );
		/// Gives a function debug information, and makes it the current one
		void debug_begin_function( ast::ASTNodeStatementFunctionUser const &f,
		                           llvm::Function *func );
		/// Code generated after this has no source location, as in a function
		/// the compiler makes
		void debug_end_function( );
		/// Starts the debug information of C's main or an export wrapper
		void debug_begin_entry( llvm::Function *func, std::uint32_t line,
		                        ast::SourceFile file = ast::SourceFile::Program );
		/// Code generated after this is at node's line
		void debug_location( ast::ASTNode const &node );
		void debug_line( std::uint32_t line );
		/// Tells the debugger about a variable or parameter at address.  arg counts
		/// parameters from 1, or is 0 for a variable
		void debug_variable( ast::ASTNode const &decl, std::string const &name,
		                     check::TypePtr t, llvm::Value *address, unsigned arg );
		[[nodiscard]] llvm::DIType *debug_type( check::TypePtr t );
		void debug_finish( );

		/// The storage of each VAR and parameter, by declaration.  Values are
		/// pointers: an alloca, or for a String or array parameter the pointer it
		/// was passed as
		std::map<ast::ASTNode const *, llvm::Value *> storage{ };
		/// For each variable that can be moved from, an i1 that is true while it
		/// holds its object
		std::map<ast::ASTNode const *, llvm::Value *> drop_flags{ };
		std::map<ast::ASTNodeStatementFunctionUser const *, llvm::Function *>
		  functions{ };
		/// The bodies of the methods that checks_invariant_at_boundary
		std::map<ast::ASTNodeStatementFunctionUser const *, llvm::Function *>
		  method_bodies{ };
		/// For lazy code generation during compile-time evaluation
		bool no_inline = false;
		std::unordered_map<llvm::Value const *,
		                   ast::ASTNodeStatementFunctionUser const *>
		  waiting_functions{ };
		std::unordered_set<ast::ASTNodeStatementFunctionUser const *>
		  known_prog_functions{ };
		std::unordered_set<check::TypePtr> declared_object_types{ };
		std::unordered_set<check::TypePtr> defined_object_types{ };
		std::unordered_map<llvm::Value const *, check::TypePtr>
		  pending_object_fn_types{ };

		[[nodiscard]] bool
		has_function( ast::ASTNodeStatementFunctionUser const *f ) const {
			return evaluating ? known_prog_functions.contains( f )
			                  : functions.contains( f );
		}
		/// Declares f (and its method_body if needed) if not already declared
		llvm::Function *
		declare_function( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] llvm::Function *
		get_function( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] llvm::Function *
		get_method_body( ast::ASTNodeStatementFunctionUser const &f );
		/// Declares the object helper functions ($init/$copy/$destroy/etc.) for t
		/// on demand during compile-time evaluation
		void ensure_object_functions_declared( check::TypePtr t );
		/// Defines the object helper function bodies for t
		void define_object_functions_for( check::TypePtr t );
		std::vector<loop_targets> loops{ };
		ast::ASTNodeStatementFunctionUser const *current_function = nullptr;
		/// Non-null while emitting a contract assumption that reads String.size(),
		/// tracking whether every such size was already cheaply known without
		/// calling count_chars().
		llvm::Value *contract_known_slot = nullptr;
		/// True while emitting a Pre/Post contract condition or message argument.
		bool in_contract = false;
		/// Captured storage slots for old( expr ) nodes in Post contracts.
		std::unordered_map<ast::ASTNodeExpressionFunctionCall const *,
		                   llvm::Value *>
		  old_values{ };
		check::program const *prog = nullptr;
		/// The most bytes a local can have; see compile_options
		std::uint64_t stack_limit = 65536;
		/// What +, -, *, / and % do on overflow; see compile_options
		bool trap_overflow = true;
		/// See compile_options
		bool has_avx = false;
		bool has_avx2 = false;
		bool has_avx512bw = false;
		bool has_ssse3 = false;
		bool has_simd128 = false;
		/// Whether Post conditions in prelude/std functions are checked in the
		/// callee
		bool check_std_post = true;
		/// Whether precondition violations print what they are; see
		/// compile_options
		bool trap_messages = true;
		/// The source files, numbered by ast::SourceFile
		std::vector<std::string> source_paths{ };
		/// In one of the library's functions, where the program called the library
		/// from: a hidden last parameter, so that a precondition violation in it
		/// can say.  Otherwise null
		llvm::Value *caller_place = nullptr;
		/// Functions that something other than call_with calls, such as C, so they
		/// have no hidden parameter for that
		std::set<ast::ASTNodeStatementFunctionUser const *> called_directly{ };
		/// The constants that say where, by their text, and the texts
		std::map<std::pair<std::string, std::string>, llvm::Constant *> places{ };
		std::map<std::string, llvm::Constant *> texts{ };
		/// Whether the IR is for compile-time evaluation; see compile_options
		bool evaluating = false;
		/// For compile-time evaluation: calls the handler that ends it, saying
		/// that what is reached cannot run while compiling
		/// cannot is false for what fails, such as a precondition violation,
		/// rather than what cannot run while compiling
		void forbidden( std::string const &why, bool cannot = true );
		/// For compile-time evaluation: calls the handler that ends it with a
		/// reason
		void stop_evaluation( std::string const &why, bool reached, bool cannot );
		/// For compile-time evaluation: the name of the last of the program's
		/// functions entered
		llvm::GlobalVariable *evaluation_caller( );
		/// For compile-time evaluation: where the code being generated is, for a
		/// reason, such as " in Squares at line 3"
		[[nodiscard]] std::string evaluation_place( ) const;
		/// For compile-time evaluation: the function that passes the value of an
		/// expression out
		void generate_evaluation( ast::ASTNodeExpression const &e,
		                          std::size_t index );
		/// For compile-time evaluation: makes each of the program's functions
		/// record that it is the last entered, for the reasons errors give
		void instrument_evaluation( );
		/// In a member function, constructor or destructor, the pointer to self
		llvm::Value *current_me = nullptr;
		/// In a function whose result is a class, where to build the result
		llvm::Value *current_sret = nullptr;
		/// Where an error that leaves is put: the pointer a function that can
		/// throw is given, or in main a local made the first time it is needed.
		/// Inside a TRY, the TRY's own slot is used instead
		llvm::Value *error_slot = nullptr;
		/// The TRY blocks being generated, innermost last
		std::vector<try_target> try_targets{ };
		/// The type of an error slot, by the bytes it has for the value
		std::map<std::uint64_t, llvm::StructType *> error_structs{ };
		/// For each CATCH holding a large error, whether it still owns the block
		std::map<ast::ASTNode const *, llvm::Value *> error_blocks{ };
		llvm::Function *error_destroy = nullptr;
		/// Adds a place to the stack trace of the error in a slot
		llvm::Function *error_trace = nullptr;
		std::map<check::TypePtr, llvm::StructType *> class_types{ };
		std::map<check::TypePtr, std::uint64_t> class_alignments{ };
		/// Guaranteed alignment in bytes of a type (including CLASS and member
		/// ALIGN(N))
		[[nodiscard]] std::uint64_t type_align( check::TypePtr t );
		/// The field of each member variable in its class's struct
		std::map<ast::ASTNode const *, unsigned> member_index{ };
		/// The objects to destroy at the end of each open block, innermost last
		std::vector<std::vector<cleanup>> scopes{ };
		/// Temporary objects, destroyed at the end of their full expression
		std::vector<cleanup> temporaries{ };
		std::map<check::TypePtr, llvm::Function *> init_functions{ };
		std::map<check::TypePtr, llvm::Function *> copy_functions{ };
		std::map<check::TypePtr, llvm::Function *> destroy_functions{ };
		/// For each array type, the function that makes room for a number of
		/// elements, and the one that changes the number of elements
		/// The String of each literal, by its units
		std::map<std::string, llvm::GlobalVariable *> string_literals{ };
		/// The library each C function that is called comes from
		std::map<std::string, std::string> foreign_libraries{ };
		std::map<check::TypePtr, llvm::Function *> reserve_functions{ };
		std::map<check::TypePtr, llvm::Function *> resize_functions{ };
		/// The FOREACH loops being generated, by loop
		std::map<ast::ASTNode const *, foreach_state> foreach_loops{ };

		explicit generate_code_state( ) = default;

		[[nodiscard]] check::class_info const &class_info( check::TypePtr t ) const;
		/// The struct of a class, with its members sorted from largest to
		/// smallest
		[[nodiscard]] llvm::StructType *class_type( check::TypePtr t );
		/// The address of a member variable of the object at object
		[[nodiscard]] llvm::Value *member_address( llvm::Value *object,
		                                           ast::ASTNode const *member );

		/// The integer that says which alternative a VARIANT holds
		[[nodiscard]] llvm::IntegerType *
		variant_tag_type( check::class_info const &ci );
		/// The tag of the VARIANT at object, which is the first thing in it
		[[nodiscard]] llvm::Value *variant_tag( check::class_info const &ci,
		                                        llvm::Value *object );
		/// Makes the alternative of VARIANT t in dest, from payload, which is
		/// null for one without a payload
		void build_variant( check::TypePtr t, std::size_t index,
		                    ast::ASTNodeExpression const *payload,
		                    llvm::Value *dest );
		/// Runs emit for the payload that the VARIANT at object holds, when it is
		/// one that wanted accepts
		void for_held_payload(
		  check::class_info const &ci, llvm::Value *object,
		  std::function<bool( ast::ASTNodeStatementVar const & )> const &wanted,
		  std::function<void( ast::ASTNodeStatementVar const & )> const &emit );

		/// Whether a __Maybe or a __Boxed has a value
		[[nodiscard]] llvm::Value *has_maybe( check::class_info const &ci,
		                                      llvm::Value *object );

		/// Gives a __Boxed storage for its value, which is not made yet
		[[nodiscard]] llvm::Value *make_boxed( check::class_info const &ci,
		                                       llvm::Value *object );

		/// Makes a __Boxed have no value, without destroying or freeing any
		void clear_boxed( check::class_info const &ci, llvm::Value *object );
		void free_boxed( llvm::Value *place );
		/// The address of an assignable expression, or of a class value, which
		/// for one that is not a variable is a temporary
		[[nodiscard]] llvm::Value *address_of( ast::ASTNodeExpression const &e );
		/// An element of a class, read with getter into a temporary that lives
		/// until the end of the full expression.  With setter, the temporary is
		/// written back with it then, after any change to it
		[[nodiscard]] llvm::Value *
		class_element( ast::ASTNodeStatementFunctionUser const &getter,
		               ast::ASTNodeStatementFunctionUser const *setter,
		               llvm::Value *me, std::vector<llvm::Value *> const &indices );
		/// Builds the class value of e in dest, which holds no object yet
		void generate_into( ast::ASTNodeExpression const &e, llvm::Value *dest );
		/// A class or array value in a temporary, destroyed at the end of the
		/// full expression
		[[nodiscard]] llvm::Value *
		object_temporary( ast::ASTNodeExpression const &e );

		/// What e refers to a part of, when it is a call of std.sys.view, or a
		/// slice that does not copy, or else e
		[[nodiscard]] ast::ASTNodeExpression const &
		viewed( ast::ASTNodeExpression const &e ) const;
		/// e, when it is a slice that does not copy, or null
		[[nodiscard]] ast::ASTNodeExpressionMethodCall const *
		slice_view( ast::ASTNodeExpression const *e ) const;
		/// Where the elements of a slice are, and how many
		[[nodiscard]] std::pair<llvm::Value *, llvm::Value *>
		slice_elements( ast::ASTNodeExpressionMethodCall const &m );
		/// The array that a call of std.sys.view gives, which refers to the
		/// elements and does not own them.  Everything that is given it takes them
		/// to be aligned, so it traps when they are not, unless any_alignment is
		/// set by a caller that does not need them to be
		[[nodiscard]] llvm::Value *
		view_elements( ast::ASTNodeExpressionFunctionCall const &e,
		               bool any_alignment = false );
		void construct_default( check::TypePtr t, llvm::Value *dest );
		void copy_object( check::TypePtr t, llvm::Value *dest, llvm::Value *src );
		/// Whether objects of type t can be copied: not a class that holds a
		/// Handle without a copy constructor, or an array of one
		[[nodiscard]] bool copyable( check::TypePtr t ) const;
		/// Fails to compile when a copy of e, of type t, is needed but t cannot be
		/// copied.  The error says why e is copied rather than moved
		void require_copyable( check::TypePtr t, ast::ASTNodeExpression const *e );
		/// Moves an object's bytes into dest, which holds no object yet
		void move_object( check::TypePtr t, llvm::Value *dest, llvm::Value *src );
		/// For a variable that is moved from somewhere, makes the flag that says
		/// whether it holds its object, set to holds
		void make_drop_flag( ast::ASTNode const *decl, check::TypePtr t );
		/// Records whether a variable holds its object, when it has a flag
		void set_holds( ast::ASTNode const *decl, bool holds );
		/// When e is a use of a variable that the checking pass found is a move,
		/// gives the variable's storage, which no longer belongs to it.  Otherwise
		/// null
		[[nodiscard]] llvm::Value *take_moved( ast::ASTNodeExpression const &e );
		void destroy_object( check::TypePtr t, llvm::Value *object );
		/// Whether destroying an object of type t runs any code
		[[nodiscard]] bool needs_destroy( check::TypePtr t ) const;
		/// Declares and defines the functions that initialize, copy and destroy
		/// the objects of each class and array type
		void generate_object_functions( );

		// Arrays
		[[nodiscard]] check::TypePtr element_of( check::TypePtr array ) const;
		/// The type of sizes and indices
		[[nodiscard]] check::TypePtr int64_type( ) const;
		/// Defines the copy, destroy, reserve and resize functions of an array
		/// type, which have been declared
		void define_array_functions( check::TypePtr t );
		/// A fixed array's functions: making each element when they are objects,
		/// copying, and destroying when the elements need it
		void define_fixed_functions( check::TypePtr t );
		/// A lambda's copy, which copies each variable it refers to into storage
		/// of its own, and its destroy, which frees those.  In lambdas.cpp
		void define_lambda_functions( check::TypePtr t );
		/// Makes a lambda in dest: where each variable it captures is
		void build_lambda( ast::ASTNodeExpressionLambda const &l,
		                   llvm::Value *dest );
		/// Makes a dispatch table in dest: each handler macro in place
		void build_dispatch_table( ast::ASTNodeExpressionFunctionCall const &c,
		                           llvm::Value *dest );
		/// Emits an indirectbr dispatch call d( index, args... )
		[[nodiscard]] llvm::Value *
		emit_dispatch_call( ast::ASTNodeExpressionMethodCall const &m,
		                    llvm::Value *sret = nullptr );
		/// Emits a loop-threaded indirectbr dispatch loop (one indirectbr per
		/// handler)
		void emit_dispatch_loop( ast::ASTNodeExpressionMethodCall const &m,
		                         ast::ASTNodeExpression const *break_cond,
		                         bool cond_is_dispatch_result );
		/// In a lambda's function: each capture refers to where its object says
		void load_captures( ast::ASTNodeStatementFunctionUser const &f );
		/// Whether a value of the type refers to variables: a lambda that captures
		/// some, or an array of them.  It is copied rather than moved
		[[nodiscard]] bool holds_captures( check::TypePtr t ) const;
		/// A new heap block for a value of type t.  It is never null, as the
		/// program stops when there is no memory for it
		[[nodiscard]] llvm::Value *capture_storage( check::TypePtr t );
		/// An error when a lambda that is moved refers to a variable that it can
		/// neither copy nor has been given
		void require_leavable( check::TypePtr t ) const;
		/// For each lambda type, the function that moves one, see move_object
		std::map<check::TypePtr, llvm::Function *> leave_functions{ };
		/// Whether objects of the type hold nothing: a class with no members, such
		/// as a lambda that captures nothing or a FUNCTION's name as a value, with
		/// no destructor or copy constructor, or a fixed array of one.  Such a
		/// parameter, object or result is in the function's name but is not
		/// passed: the function has a local stand-in for it
		[[nodiscard]] bool is_empty_object( check::TypePtr t );
		/// Whether t or any member/element of t has a user-defined copy constructor
		[[nodiscard]] bool has_copy_constructor( check::TypePtr t ) const;
		/// Whether t is a fixed array or has a fixed array member
		[[nodiscard]] bool has_fixed_array( check::TypePtr t ) const;
		/// Whether t, or any class inside it, has a PRIVATE CACHE VAR member
		[[nodiscard]] bool has_cache_member( check::TypePtr t ) const;
		/// Whether t can carry LLVM's transitive readonly parameter attribute:
		/// no CACHE VAR, no Handle, no MutableView, and no lambda captures
		[[nodiscard]] bool is_deeply_readonly_type( check::TypePtr t ) const;
		/// The LLVM type used to pass a small, trivially copyable class in 1-2
		/// registers, or nullptr when it is passed by pointer
		[[nodiscard]] llvm::Type *register_object_type( check::TypePtr t );
		/// Loads or stores a class using its register_object_type
		[[nodiscard]] llvm::Value *load_register_object( check::TypePtr t,
		                                                 llvm::Value *address );
		void store_register_object( check::TypePtr t, llvm::Value *value,
		                            llvm::Value *address );
		/// The same for the parts of a call: the result, self and each parameter
		[[nodiscard]] bool
		passes_result( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] bool passes_me( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] bool
		passes_me_by_value( ast::ASTNodeStatementFunctionUser const &f );
		[[nodiscard]] bool
		passes_param( ast::ASTNodeStatementFunctionParam const &p );
		[[nodiscard]] bool
		passes_param_by_value( ast::ASTNodeStatementFunctionUser const &f,
		                       ast::ASTNodeStatementFunctionParam const &p );
		/// Whether an argument is a lambda that changes the variable root, which
		/// makes a read-only argument that is root a copy
		[[nodiscard]] bool lambda_changes( ast::ASTNodeExpression const &arg,
		                                   ast::ASTNode const *root ) const;
		/// The same for the function that is called: a lambda, or a member function
		/// of an object that holds one
		[[nodiscard]] bool
		callee_changes( ast::ASTNodeStatementFunctionUser const &f,
		                ast::ASTNode const *root );
		[[nodiscard]] bool
		lambdas_change( std::vector<check::class_info const *> const &lambdas,
		                ast::ASTNode const *root ) const;
		std::map<ast::ASTNodeStatementClass const *,
		         std::vector<check::class_info const *>>
		  owner_lambdas{ };
		/// The read-only data of an array CONST, made once
		[[nodiscard]] llvm::GlobalVariable *
		constant_array( ast::ASTNodeStatementConst const &c );
		/// The read-only data of a pure-value object CONST (e.g. a class of
		/// constants/fixed arrays), made once; returns nullptr if the CONST cannot
		/// live in read-only data
		[[nodiscard]] llvm::GlobalVariable *
		constant_object( ast::ASTNodeStatementConst const &c );
		std::map<ast::ASTNodeStatementConst const *, llvm::GlobalVariable *>
		  constant_arrays{ };
		/// The read-only data of a std.compile.read_file array, made once
		std::map<std::size_t, llvm::GlobalVariable *> embedded_globals{ };
		void build_embedded_file( std::size_t index, llvm::Value *dest );
		/// A fixed array as an array of its elements, of type to, in a new local:
		/// a copy, or a view of its elements that must never be destroyed
		[[nodiscard]] llvm::Value *fixed_as_array( check::TypePtr t,
		                                           llvm::Value *array,
		                                           check::TypePtr to, bool copy );
		/// The number of bytes of a value of type t, as an Int64
		[[nodiscard]] llvm::Value *object_size( check::TypePtr t );
		/// The address of the size of a dimension of a multidimensional array
		[[nodiscard]] llvm::Value *extent_address( check::TypePtr t,
		                                           llvm::Value *array,
		                                           llvm::Value *dimension );
		/// The number of elements in a dimension of any array
		[[nodiscard]] llvm::Value *
		array_extent( check::TypePtr t, llvm::Value *array, unsigned dimension );
		/// Stores the size of each dimension.  Nothing for one dimension, whose
		/// size is the array's
		void store_extents( check::TypePtr t, llvm::Value *array,
		                    std::vector<llvm::Value *> const &extents );
		/// The number of elements of an array of these sizes, terminating the
		/// program when one is negative or there are too many
		[[nodiscard]] llvm::Value *
		checked_count( std::vector<llvm::Value *> const &extents );
		/// Default constructs an element that a resize adds, at p
		void construct_element( check::TypePtr element, llvm::Value *p );
		/// Defines the function that resizes a multidimensional array
		void define_shaped_resize( check::TypePtr t );
		/// The address of the element at indices of an array with several
		/// dimensions, or a fixed array.  Each index is checked against its size
		[[nodiscard]] llvm::Value *
		shaped_element( check::TypePtr t, llvm::Value *array,
		                std::vector<llvm::Value *> const &indices );
		/// The address of the size, capacity or elements field of an array
		[[nodiscard]] llvm::Value *array_field( llvm::Value *array,
		                                        unsigned field );
		/// The Char8[] type
		[[nodiscard]] check::TypePtr text_type( ) const;

		/// Where the units of a String are, followed by a 0, and how many
		struct text_units {
			llvm::Value *data;
			llvm::Value *size;
		};
		[[nodiscard]] text_units units_of( llvm::Value *text );
		/// Says that an instruction reads or writes an array's size, capacity or
		/// storage address, or a number.  They are never in the same place, so
		/// LLVM need not read an array's size again after an element is given a
		/// value.  What is not marked can be anywhere
		llvm::Instruction *mark_array_field( llvm::Instruction *access );
		llvm::Instruction *mark_number( llvm::Instruction *access );
		[[nodiscard]] llvm::Value *array_size( check::TypePtr t,
		                                       llvm::Value *array );
		/// How many elements fit without moving them
		[[nodiscard]] llvm::Value *array_capacity( check::TypePtr t,
		                                           llvm::Value *array );
		/// Changes the size, which must not be more than the capacity, then puts
		/// the 0 after the last element of a Char8[]
		void set_array_size( check::TypePtr t, llvm::Value *array,
		                     llvm::Value *size );
		/// Where an array's elements are: for a Char8[] without any, a 0
		[[nodiscard]] llvm::Value *array_data( check::TypePtr t,
		                                       llvm::Value *array );

		/// A call of one of LLVM's intrinsics, checked against LLVM's signature
		/// The atomic operation an atomic_ INTRINSIC does, where it is called.
		/// Gives null when it has no result
		[[nodiscard]] llvm::Value *
		atomic_intrinsic( ast::ASTNodeStatementFunctionUser const &f,
		                  std::vector<llvm::Value *> const &arguments );
		[[nodiscard]] llvm::Value *
		llvm_intrinsic( ast::ASTNodeStatementFunctionUser const &f,
		                std::vector<llvm::Value *> const &arguments );

		/// A vector's lane number, after checking that the lane exists
		[[nodiscard]] llvm::Value *
		lane_index( ast::ASTNodeExpression const &vector,
		            ast::ASTNodeExpression const &index );

		/// The address of array[index], after checking that the lanes elements
		/// from it on exist
		[[nodiscard]] llvm::Value *lanes_address( check::TypePtr t,
		                                          llvm::Value *array,
		                                          llvm::Value *index,
		                                          unsigned lanes );

		/// A vector of the elements from array[index] on, and writing a vector's
		/// lanes there.  The elements must exist
		[[nodiscard]] llvm::Value *load_lanes( check::TypePtr t, llvm::Value *array,
		                                       llvm::Value *index,
		                                       llvm::FixedVectorType *vector );
		[[nodiscard]] llvm::Value *
		load_partial_lanes( check::TypePtr t, llvm::Value *array,
		                    llvm::Value *index, llvm::Value *count,
		                    llvm::FixedVectorType *vector );
		[[nodiscard]] llvm::Value *load_low_lanes( check::TypePtr t,
		                                           llvm::Value *array,
		                                           llvm::Value *index,
		                                           llvm::FixedVectorType *vector );
		void store_lanes( check::TypePtr t, llvm::Value *array, llvm::Value *index,
		                  llvm::Value *value );
		/// The storage pointer it owns or borrows, which is null when it has none
		[[nodiscard]] llvm::Value *array_storage( check::TypePtr t,
		                                          llvm::Value *array );
		/// The address of element index of an array of type t, which must be in
		/// range
		[[nodiscard]] llvm::Value *element_at( check::TypePtr t, llvm::Value *data,
		                                       llvm::Value *index );
		/// The address of element index of the array at array, terminating the
		/// program when it is out of range
		[[nodiscard]] llvm::Value *
		checked_element( check::TypePtr t, llvm::Value *array, llvm::Value *index );
		/// Heap storage for count elements of array type t.  Running out of
		/// memory terminates the program
		[[nodiscard]] llvm::Value *array_alignment( llvm::Value *array );
		[[nodiscard]] llvm::Value *default_array_alignment( check::TypePtr t );
		[[nodiscard]] llvm::Value *malloc_alignment( );
		[[nodiscard]] llvm::Value *buffer_alignment( check::TypePtr t,
		                                             llvm::Value *array );
		void require_matching_array_alignment( check::TypePtr t,
		                                       llvm::Value *target,
		                                       llvm::Value *value );
		[[nodiscard]] llvm::Value *
		allocate_elements( check::TypePtr t, llvm::Value *count,
		                   llvm::Value *alignment = nullptr );
		/// Frees the elements' storage of an array whose capacity is capacity.
		/// A capacity of 0 means the array owns no storage
		/// Whether arrays of type t have a 0 after their last element: a Char8[]
		[[nodiscard]] bool is_terminated( check::TypePtr t ) const;
		/// After the size or storage of an array is changed: puts the 0 after its
		/// last element, when it is one that has it
		void terminate( check::TypePtr t, llvm::Value *array );
		/// Builds in dest, which holds no array, an array of type t with count
		/// elements copied from C memory at source.  A negative count, or a null
		/// source with elements, is a precondition violation
		void fill_from_c( check::TypePtr t, llvm::Value *dest, llvm::Value *source,
		                  llvm::Value *count );
		/// The elements of a Char8[] for C, which are never null
		[[nodiscard]] llvm::Value *terminated_data( llvm::Value *array );
		/// Whether arrays of type t can borrow their elements from read-only data,
		/// as those of string literals do.  Such an array has a capacity of 0
		[[nodiscard]] bool can_borrow( check::TypePtr t ) const;
		/// How many elements an array first has room for when some are added: 64
		/// bytes of them, as others are likely to follow.  Large ones get only
		/// the room they need
		[[nodiscard]] llvm::Value *first_capacity( check::TypePtr t );
		/// Before the elements of an array are changed: copies the elements to
		/// the heap when the array borrows them
		void own_elements( check::TypePtr t, llvm::Value *array );
		/// Functions that the target does not support, with why.  It is an error
		/// when main can reach one
		std::vector<std::pair<llvm::Function *, std::string>> unsupported{ };
		/// The String of a literal, as a constant that borrows its units.  It can
		/// be used in place when it is all ASCII.  Otherwise reading it changes
		/// its CACHE VARs, so it has to be copied first
		[[nodiscard]] llvm::GlobalVariable *
		string_literal( ast::ASTNodeExpressionValueString const &literal );
		[[nodiscard]] llvm::GlobalVariable *
		string_literal_from_units( std::string const &units, bool is_ascii );
		/// The address of the object a member function runs on.  is_changed is
		/// whether the function changes it, which a literal has to be copied for
		[[nodiscard]] llvm::Value *object_address( ast::ASTNodeExpression const &e,
		                                           bool is_changed );
		void free_elements( llvm::Value *data, llvm::Value *capacity );
		/// Stores an array's fields
		void store_array( llvm::Value *array, llvm::Value *data, llvm::Value *size,
		                  llvm::Value *capacity, llvm::Value *alignment = nullptr );
		/// Marks a loop as one that ends, from the branch back to its start.  See
		/// find_certain_violation
		void mark_finite_loop( llvm::BranchInst *back );
		/// Runs body for each index from begin up to end, or from end - 1 down to
		/// begin when reverse is set
		void for_range( llvm::Value *begin, llvm::Value *end, bool reverse,
		                std::function<void( llvm::Value * )> const &body );
		/// The value of e ready to be moved into an element of type element: a
		/// scalar's value, or for an object a temporary holding it
		[[nodiscard]] llvm::Value *
		prepare_element( check::TypePtr element, ast::ASTNodeExpression const &e );
		/// Moves a value from prepare_element into uninitialized storage
		void place_element( check::TypePtr element, llvm::Value *value,
		                    llvm::Value *dest );
		/// Builds an array created by Type[count], or by Type[count]( args ) when
		/// call is not null, in dest
		void build_array( ast::ASTNodeExpressionIndex const &create,
		                  ast::ASTNodeExpressionCall const *call,
		                  llvm::Value *dest );
		void build_array_literal( ast::ASTNodeExpressionArrayLiteral const &literal,
		                          llvm::Value *dest );
		/// A method of an array.  A result that is an object is built in dest
		llvm::Value *array_method( ast::ASTNodeExpressionMethodCall const &m,
		                           llvm::Value *dest );

		void push_scope( );
		void pop_scope( );
		/// Destroys the objects of the scopes from depth inward, innermost first,
		/// except skip.  The scopes stay open
		void emit_cleanups( std::size_t depth, ast::ASTNode const *skip = nullptr );
		/// Errors.  The error slot is { tag, padding, value }, with the value 16
		/// bytes in.  Each slot is only big enough for what can reach it.  A value
		/// larger than error_inline_limit, or that needs more than 16 byte
		/// alignment, is on the heap and the slot holds its address
		static constexpr std::uint64_t error_inline_limit = 256;
		[[nodiscard]] bool is_boxed_error( check::TypePtr t );
		/// The bytes a slot needs for the value of any of these types
		[[nodiscard]] std::uint64_t
		error_payload( std::set<check::TypePtr> const &types );
		/// The same, for every type the program throws
		[[nodiscard]] std::uint64_t error_payload( );
		/// The same, for the slot a function is given
		[[nodiscard]] std::uint64_t
		error_payload( ast::ASTNodeStatementFunctionUser const &f );
		/// The bytes current_error_slot( ) has for the value
		[[nodiscard]] std::uint64_t current_error_payload( );
		[[nodiscard]] llvm::StructType *error_type( std::uint64_t payload = 8 );
		[[nodiscard]] llvm::Value *current_error_slot( );
		/// Around code that makes a CONST's value where it is used.  While
		/// CONSTs are worked out, the value can still be what calls functions
		/// that can throw, which the function it is used in was not checked for.
		/// Gives where an error goes, or null when there can be none
		[[nodiscard]] llvm::BasicBlock *begin_constant_value( );
		void end_constant_value( ast::ASTNodeStatementConst const &c,
		                         llvm::BasicBlock *handler );
		[[nodiscard]] bool
		can_throw( ast::ASTNodeStatementFunctionUser const &f ) const;
		[[nodiscard]] llvm::Value *error_tag( llvm::Value *slot );
		/// The payload of a slot: the value, or the address of a large one
		[[nodiscard]] llvm::Value *error_storage( llvm::Value *slot );
		/// Where the value of type t that a slot holds is
		[[nodiscard]] llvm::Value *error_value( llvm::Value *slot,
		                                        check::TypePtr t );
		/// The heap block for a large error of type t
		[[nodiscard]] llvm::Value *new_error_block( check::TypePtr t );
		[[nodiscard]] unsigned tag_of( check::TypePtr t ) const;
		/// Destroys the error value in a slot, whatever its type
		void destroy_error( llvm::Value *slot );
		/// Adds where the program is to the stack trace of the error in a slot,
		/// when its type has one
		void trace_error( llvm::Value *slot );
		/// Calls a marker for find_certain_violation, which is removed after the
		/// program is optimized
		void call_marker( char const *marker,
		                  std::vector<llvm::Value *> const &args );
		/// Marks where an error of type t is thrown, when it can leave Main.  t is
		/// null when it is not known
		void mark_throw( check::TypePtr t );
		/// Whether a function can throw an error with a stack trace
		[[nodiscard]] bool
		can_throw_trace( ast::ASTNodeStatementFunctionUser const &f ) const;
		/// What a function gives in LLVM: its result, or nothing when that is an
		/// object, which is made in the caller's storage.  One that can throw also
		/// gives whether it did, { result, failed } or just failed.  That is in a
		/// register, so that a caller only looks at the error slot, which is in
		/// memory, to CATCH the error
		[[nodiscard]] llvm::Type *
		result_type( ast::ASTNodeStatementFunctionUser const &f );
		/// With arguments, emit the caller side. Otherwise use the function's own
		/// storage.
		void emit_contracts( ast::ASTNodeStatementFunctionUser const &f, bool post,
		                     llvm::Value *result = nullptr,
		                     std::vector<llvm::Value *> const *arguments = nullptr,
		                     llvm::Value *me = nullptr );
		/// Whether f is a method that callers outside its class reach through its
		/// class's Invariant( ... ).  It is made of its body, which calls on its
		/// own object go to, and a function around that, which every other call
		/// goes to.  On entry that assumes the Invariant, or checks it when
		/// check_std_post, and on exit checks it if f changes the object
		[[nodiscard]] static bool
		has_invariant_boundary( ast::ASTNodeStatementFunctionUser const &f );
		/// Makes the function around the body of such a method
		void
		generate_invariant_boundary( ast::ASTNodeStatementFunctionUser const &f );
		/// Checks the class Invariant( ... ) as a constructor is left.  Goes after
		/// the cleanups, so that a FINALLY or a destructor can restore it
		void emit_constructor_invariants( );
		/// Emits class Invariant( ... ) checks (assume == false) or assumptions
		/// (assume == true) for object me of class cls.
		void emit_invariants( ast::ASTNodeStatementClass const &cls,
		                      llvm::Value *me, bool assume,
		                      bool is_caller = false );
		/// When e is self, checks its Invariant, as what e is used by can see the
		/// object, or keep a copy of it
		void check_self_value( ast::ASTNodeExpression const &e );
		/// Evaluates old( expr ) values for Post contracts (at callee entry when
		/// arguments is null, or on the caller side before the call).
		[[nodiscard]] std::vector<
		  std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>>
		capture_contract_old( ast::ASTNodeStatementFunctionUser const &f,
		                      std::vector<llvm::Value *> const *arguments = nullptr,
		                      llvm::Value *me = nullptr );
		void restore_contract_old(
		  std::vector<std::pair<ast::ASTNodeExpressionFunctionCall const *,
		                        llvm::Value *>> const &saved );
		/// Reads String.size() without invoking count_chars(): returns { known,
		/// size }, where known is true for ASCII strings and cached non-ASCII
		/// strings.
		[[nodiscard]] std::pair<llvm::Value *, llvm::Value *>
		known_string_size( llvm::Value *text );
		/// Evaluates a pure single-return member method inline inside a contract.
		llvm::Value *inline_contract_getter(
		  ast::ASTNodeStatementFunctionUser const &getter,
		  std::vector<ast::ASTNodeExpression const *> const &args, llvm::Value *me,
		  llvm::Value *sret = nullptr );
		/// Returns from the current function with its result, or null for none
		void give_result( llvm::Value *result );
		/// Returns from a function that can throw, with an error in the slot
		void give_error( );
		/// Takes apart what a call of a function that can throw gave
		struct call_outcome {
			/// Null when there is none
			llvm::Value *result;
			llvm::Value *failed;
		};
		[[nodiscard]] call_outcome split_outcome( llvm::Value *given );
		/// After a call of a function that can throw: when it did, leaves.  traced
		/// is whether the error can have a stack trace, to add the call to
		void check_error( llvm::Value *failed, bool traced );
		/// With an error in the slot: destroys what is live and goes to the
		/// innermost TRY, or returns
		void propagate( );
		/// Runs a TRY's FINALLY where a scope ends.  depth is the number of
		/// scopes outside it
		void generate_finally( ast::ASTNodeStatementTry const &t,
		                       std::size_t depth );
		/// Adds an object to destroy at the end of the current scope
		void add_cleanup( llvm::Value *object, check::TypePtr t,
		                  ast::ASTNode const *decl );
		void add_readonly_cleanup( llvm::Value *object, check::TypePtr t,
		                           ast::ASTNode const *decl, llvm::Value *token,
		                           std::uint64_t bytes );
		/// Destroys the temporaries made since mark
		void flush_temporaries( std::size_t mark );

		/// The LLVM type of a value of type t
		[[nodiscard]] llvm::Type *llvm_type( check::TypePtr t );
		/// The LLVM type t is passed as: a pointer for arrays and classes
		[[nodiscard]] llvm::Type *llvm_param_type( check::TypePtr t );
		/// The LLVM type of an array.  Its first fields are the same for any number
		/// of dimensions
		[[nodiscard]] llvm::StructType *array_type( unsigned rank = 1 );

		/// Calls a function with arguments converted to its parameter types.  A
		/// member function runs on me.  A class result is built in sret, or in a
		/// temporary when sret is null, and its address is the result.  me_root is
		/// the variable me is in, from root_of: when f changes self, an argument
		/// that is the same object is passed as a copy
		[[nodiscard]] llvm::Value *
		call( ast::ASTNodeStatementFunctionUser const &f,
		      std::vector<ast::ASTNodeExpression const *> const &args,
		      llvm::Value *me = nullptr, llvm::Value *sret = nullptr,
		      ast::ASTNode const *me_root = nullptr, bool never_inline = false,
		      bool always_inline = false, bool must_tail = false );
		/// The variable an assignable expression refers to, or null.  For a
		/// member's name in a member function, and self, it is the function
		[[nodiscard]] ast::ASTNode const *
		root_of( ast::ASTNodeExpression const &e ) const;
		/// Evaluates the arguments of a call of f, converted to its parameter
		/// types.  With owned, they are for one call, which owns those for the
		/// parameters it owns.  Without, f can be called with them more than once
		[[nodiscard]] std::vector<llvm::Value *>
		argument_values( ast::ASTNodeStatementFunctionUser const &f,
		                 std::vector<ast::ASTNodeExpression const *> const &args,
		                 ast::ASTNode const *me_root = nullptr, bool owned = false,
		                 llvm::Value *me = nullptr );
		/// Calls f with arguments from argument_values, as call does.  Unless
		/// they are owned, f is given its own copy of those for the parameters it
		/// owns
		[[nodiscard]] llvm::Value *
		call_with( ast::ASTNodeStatementFunctionUser const &f,
		           std::vector<llvm::Value *> const &arguments, llvm::Value *me,
		           llvm::Value *sret, bool owned = false, bool never_inline = false,
		           bool always_inline = false, bool must_tail = false );

		/// Generates an expression and converts it implicitly to type to
		[[nodiscard]] llvm::Value *generate_as( ast::ASTNodeExpression const &e,
		                                        check::TypePtr to );
		/// Widens a value of type from to type to.  Only implicit conversions
		[[nodiscard]] llvm::Value *widen( llvm::Value *v, check::TypePtr from,
		                                  check::TypePtr to );
		/// The default value of a type, 0 or FALSE
		[[nodiscard]] llvm::Value *default_value( check::TypePtr t );
		/// A number as the integer that holds an ENUM
		[[nodiscard]] llvm::ConstantInt *enum_constant( check::TypePtr t,
		                                                __int128 number );
		/// Terminates the program unless a number is one of an ENUM's values
		void require_enum_value( check::TypePtr t, llvm::Value *v );
		/// The same unless a number, held as t, is a Unicode scalar value
		void require_scalar_value( llvm::Value *v );

		/// An alloca in the entry block of the current function
		[[nodiscard]] llvm::AllocaInst *create_local( llvm::Type *t,
		                                              daw::string_view name,
		                                              std::uint64_t alignment = 0 );

		/// Terminates the program when condition is true: a precondition
		/// violation
		/// The name is of the check, and what is the message, when the name does
		/// not say enough
		void trap_if( llvm::Value *condition, daw::string_view name,
		              std::string const &what = { },
		              std::vector<llvm::Value *> const &numbers = { },
		              llvm::Value *at = nullptr );

		/// Prints what a precondition violation is, and where, and stops the
		/// program.  Does not end the block
		void trap( std::string const &what, llvm::Value *at = nullptr );
		/// The same with a message that is only known when the program runs
		void trap( llvm::Value *units, llvm::Value *size,
		           llvm::Value *at = nullptr );
		/// The same with a constant prefix before a runtime message
		void trap_prefixed( std::string const &prefix, llvm::Value *units,
		                    llvm::Value *size, llvm::Value *at = nullptr );
		/// The same with a message that has numbers in it: up to 3 Int64s, each
		/// %lld in format
		void trap_with( std::string const &format,
		                std::vector<llvm::Value *> numbers,
		                llvm::Value *at = nullptr );
		/// Prints a message of size units, an i32, for a violation at a place
		void report_violation( llvm::Value *at, llvm::Value *units,
		                       llvm::Value *size );
		/// The bytes of the members of a type that is only its bits, without the
		/// padding between them
		[[nodiscard]] std::uint64_t plain_size( check::TypePtr t );
		[[nodiscard]] std::uint64_t alloc_size( check::TypePtr t );
		/// Copies a value to bytes, which need not be aligned.  Padding is 0
		void plain_to_bytes( check::TypePtr t, llvm::Value *value,
		                     llvm::Value *bytes );
		/// Whether some bits are not a value of the type
		[[nodiscard]] bool has_invalid_bits( check::TypePtr t ) const;
		/// Terminates the program unless bytes, which need not be aligned, are a
		/// value of the type
		void require_valid_bits( check::TypePtr t, llvm::Value *bytes );
		/// std.bit_cast, std.read_as and std.write_as
		void generate_plain( ast::ASTNodeStatementFunctionUser const &f,
		                     llvm::Function &func );

		/// Whether a function has the hidden parameter for caller_place
		[[nodiscard]] bool
		passes_place( ast::ASTNodeStatementFunctionUser const &f ) const;
		/// Where the program is, for a precondition violation here, or in callee
		/// when it is one of the library's functions.  Null when not known
		[[nodiscard]] llvm::Constant *
		known_place( ast::ASTNodeStatementFunctionUser const *callee );
		[[nodiscard]] llvm::Value *
		place( ast::ASTNodeStatementFunctionUser const *callee = nullptr );
		/// A constant C string
		[[nodiscard]] llvm::Constant *text_constant( std::string const &text );

		/// Arithmetic on two integers, or each lane of two vectors of them, of
		/// type t.  Division by zero is always a precondition violation
		[[nodiscard]] llvm::Value *
		integer_arithmetic( ArithmeticOp op, OnOverflow mode, check::TypePtr t,
		                    llvm::Value *l, llvm::Value *r );

		/// Whether that arithmetic has a result that does not fit in t
		[[nodiscard]] llvm::Value *arithmetic_overflows( ArithmeticOp op,
		                                                 check::TypePtr t,
		                                                 llvm::Value *l,
		                                                 llvm::Value *r );

		/// Whether the current block already ends in a branch or return, so that
		/// code after it is unreachable
		[[nodiscard]] bool block_terminated( );

		/// The name of a function in the module, which includes its parameter
		/// types so that overloads and generic instances differ
		[[nodiscard]] static std::string
		mangled_name( ast::ASTNodeStatementFunctionUser const &f );
	};
} // namespace daw::basically::compile
