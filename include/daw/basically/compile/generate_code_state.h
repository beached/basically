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

#include <llvm/ADT/APFloat.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/IR/BasicBlock.h>
#include <llvm/IR/Constants.h>
#include <llvm/IR/DerivedTypes.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/Type.h>
#include <llvm/IR/Verifier.h>
#include <map>
#include <string>
#include <vector>

namespace daw::basically::ast {
	struct ASTNode;
	struct ASTNodeExpression;
	struct ASTNodeStatementFunctionUser;
	struct ASTNodeStatementVar;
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

	/// An object to destroy when its scope or full expression ends
	struct cleanup {
		llvm::Value *object;
		check::TypePtr type;
		/// The VAR or parameter it is, or null for a temporary
		ast::ASTNode const *decl;
	};

	struct generate_code_state {
		llvm::LLVMContext ctx{ };
		llvm::IRBuilder<> builder{ ctx };
		daw::unique_ptr<llvm::Module> module =
		  daw::make_unique<llvm::Module>( "basically", ctx );

		/// The storage of each VAR and parameter, by declaration.  Values are
		/// pointers: an alloca, or for a String or array parameter the pointer it
		/// was passed as
		std::map<ast::ASTNode const *, llvm::Value *> storage{ };
		std::map<ast::ASTNodeStatementFunctionUser const *, llvm::Function *>
		  functions{ };
		std::vector<loop_targets> loops{ };
		ast::ASTNodeStatementFunctionUser const *current_function = nullptr;
		check::program const *prog = nullptr;
		/// In a member function, constructor or destructor, the pointer to ME
		llvm::Value *current_me = nullptr;
		/// In a function whose result is a class, where to build the result
		llvm::Value *current_sret = nullptr;
		std::map<check::TypePtr, llvm::StructType *> class_types{ };
		/// The field of each member variable in its class's struct
		std::map<ast::ASTNode const *, unsigned> member_index{ };
		/// The objects to destroy at the end of each open block, innermost last
		std::vector<std::vector<cleanup>> scopes{ };
		/// Temporary objects, destroyed at the end of their full expression
		std::vector<cleanup> temporaries{ };
		std::map<check::TypePtr, llvm::Function *> init_functions{ };
		std::map<check::TypePtr, llvm::Function *> copy_functions{ };
		std::map<check::TypePtr, llvm::Function *> destroy_functions{ };

		explicit generate_code_state( ) = default;

		[[nodiscard]] check::class_info const &class_info( check::TypePtr t ) const;
		/// The struct of a class, with its members sorted from largest to
		/// smallest
		[[nodiscard]] llvm::StructType *class_type( check::TypePtr t );
		/// The address of a member variable of the object at object
		[[nodiscard]] llvm::Value *member_address( llvm::Value *object,
		                                           ast::ASTNode const *member );
		/// The address of an assignable expression, or of a class value, which
		/// for one that is not a variable is a temporary
		[[nodiscard]] llvm::Value *address_of( ast::ASTNodeExpression const &e );
		/// Builds the class value of e in dest, which holds no object yet
		void generate_into( ast::ASTNodeExpression const &e, llvm::Value *dest );
		/// A class value in a temporary, destroyed at the end of the full
		/// expression
		[[nodiscard]] llvm::Value *class_temporary( ast::ASTNodeExpression const &e );
		void construct_default( check::TypePtr t, llvm::Value *dest );
		void copy_object( check::TypePtr t, llvm::Value *dest, llvm::Value *src );
		void destroy_object( check::TypePtr t, llvm::Value *object );
		/// Declares and defines the functions that initialize, copy and destroy
		/// objects of each class
		void generate_class_functions( );

		void push_scope( );
		void pop_scope( );
		/// Destroys the objects of the scopes from depth inward, innermost first,
		/// except skip.  The scopes stay open
		void emit_cleanups( std::size_t depth, ast::ASTNode const *skip = nullptr );
		/// Adds an object to destroy at the end of the current scope
		void add_cleanup( llvm::Value *object, check::TypePtr t, ast::ASTNode const *decl );
		/// Destroys the temporaries made since mark
		void flush_temporaries( std::size_t mark );

		/// The LLVM type of a value of type t
		[[nodiscard]] llvm::Type *llvm_type( check::TypePtr t );
		/// The LLVM type t is passed as: a pointer for String, arrays and classes
		[[nodiscard]] llvm::Type *llvm_param_type( check::TypePtr t );
		[[nodiscard]] llvm::StructType *string_type( );
		[[nodiscard]] llvm::StructType *array_type( );

		/// Calls a function with arguments converted to its parameter types.  A
		/// member function runs on me.  A class result is built in sret, or in a
		/// temporary when sret is null, and its address is the result
		[[nodiscard]] llvm::Value *
		call( ast::ASTNodeStatementFunctionUser const &f,
		      std::vector<ast::ASTNodeExpression const *> const &args,
		      llvm::Value *me = nullptr, llvm::Value *sret = nullptr );

		/// Generates an expression and converts it implicitly to type to
		[[nodiscard]] llvm::Value *generate_as( ast::ASTNodeExpression const &e,
		                                        check::TypePtr to );
		/// Widens a value of type from to type to.  Only implicit conversions
		[[nodiscard]] llvm::Value *widen( llvm::Value *v, check::TypePtr from,
		                                  check::TypePtr to );
		/// The default value of a type, 0 or FALSE
		[[nodiscard]] llvm::Value *default_value( check::TypePtr t );

		/// An alloca in the entry block of the current function
		[[nodiscard]] llvm::AllocaInst *create_local( llvm::Type *t,
		                                              daw::string_view name );

		/// Terminates the program when condition is true: a precondition
		/// violation
		void trap_if( llvm::Value *condition, daw::string_view name );

		/// Whether the current block already ends in a branch or return, so that
		/// code after it is unreachable
		[[nodiscard]] bool block_terminated( );

		/// The name of a function in the module, which includes its parameter
		/// types so that overloads and generic instances differ
		[[nodiscard]] static std::string
		mangled_name( ast::ASTNodeStatementFunctionUser const &f );
	};
} // namespace daw::basically::compile
