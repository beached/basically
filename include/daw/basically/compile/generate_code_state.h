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
} // namespace daw::basically::ast

namespace daw::basically::compile {
	/// Where BREAK and CONTINUE go in the innermost loop
	struct loop_targets {
		llvm::BasicBlock *break_to;
		llvm::BasicBlock *continue_to;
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

		explicit generate_code_state( ) = default;

		/// The LLVM type of a value of type t
		[[nodiscard]] llvm::Type *llvm_type( check::TypePtr t );
		/// The LLVM type t is passed as: a pointer for String and arrays
		[[nodiscard]] llvm::Type *llvm_param_type( check::TypePtr t );
		[[nodiscard]] llvm::StructType *string_type( );
		[[nodiscard]] llvm::StructType *array_type( );

		/// Calls a function with arguments converted to its parameter types
		[[nodiscard]] llvm::Value *
		call( ast::ASTNodeStatementFunctionUser const &f,
		      std::vector<ast::ASTNodeExpression const *> const &args );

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
