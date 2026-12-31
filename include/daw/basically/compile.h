// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "check.h"

#include <cstdint>
#include <memory>
#include <string>

namespace llvm {
	class LLVMContext;
	class Module;
} // namespace llvm

namespace daw::basically::compile {
	/// What compile( ) makes, besides the program's code
	struct compile_options {
		/// Debug information, as with -g
		bool debug = false;
		/// Source locations in IR for backend diagnostics (e.g. --warn-spills),
		/// without emitting DWARF debug information
		bool debug_locations = false;
		/// The source files, numbered by ast::SourceFile, for debug information
		std::vector<std::string> source_paths{ };
		/// The target's triple and data layout, so that sizes and the layout of
		/// classes are the target's
		std::string triple{ };
		std::string data_layout{ };
		/// Whether the CPU has AVX, for the intrinsics that have a wider
		/// instruction with it
		bool has_avx = false;
		bool has_avx2 = false;
		bool has_avx512bw = false;
		bool has_ssse3 = false;
		bool has_simd128 = false;
		/// The most bytes one variable or temporary can have on the stack, so
		/// that a large fixed array is a compile error, not a crash.  0 is no
		/// limit
		std::uint64_t stack_limit = 65536;
		/// Whether integer arithmetic whose result does not fit is a precondition
		/// violation, as with -ftrapv.  Otherwise it wraps
		bool trap_overflow = true;
		/// Whether Post conditions in prelude/std functions are checked at runtime
		/// inside the callee (callers still assume them). Default: true at -O0,
		/// false at -O1+.
		bool check_std_post = true;
		/// Whether a precondition violation prints what it was and where before it
		/// stops the program
		bool trap_messages = true;
		/// Keep calls to user functions visible in optimized code
		bool no_inline = false;
		/// For compile-time evaluation: the expressions whose values are worked
		/// out.  The IR is for the compiler's own machine, has no C main, and has
		/// a function for each, basically_ctfe_entry_0 and so on, that passes its
		/// value to the handlers in evaluate.h.  What cannot run while compiling
		/// calls one that says why
		std::vector<ast::ASTNodeExpression const *> evaluate{ };
	};

	/// An in-memory LLVM module and the context that owns it, so that emit( )
	/// and evaluate( ) do not need to print and re-parse LLVM IR text
	struct compiled_module {
		std::unique_ptr<llvm::LLVMContext> context{ };
		std::unique_ptr<llvm::Module> module{ };

		compiled_module( ) = default;
		compiled_module( std::unique_ptr<llvm::LLVMContext> c,
		                 std::unique_ptr<llvm::Module> m );
		~compiled_module( );
		compiled_module( compiled_module && ) noexcept;
		compiled_module &operator=( compiled_module && ) noexcept;
		compiled_module( compiled_module const & ) = delete;
		compiled_module &operator=( compiled_module const & ) = delete;
	};

	/// Generates an in-memory LLVM module for a checked program
	[[nodiscard]] compiled_module
	compile_module( check::program const &prog,
	                compile_options const &options = { } );

	/// Generates LLVM IR for a checked program and returns it as text.  When the
	/// program has a Main, a C main is added that builds its String[] from the
	/// command line
	[[nodiscard]] std::string compile( check::program const &prog,
	                                   compile_options const &options = { } );
	[[nodiscard]] std::uint64_t abi_alignment( check::program const &prog,
	                                           check::TypePtr type,
	                                           std::string const &data_layout );
	[[nodiscard]] std::uint64_t abi_size( check::program const &prog,
	                                      check::TypePtr type,
	                                      std::string const &data_layout );

	/// Generates a C/C++ header (.h) declaring all exported LAYOUT C / LAYOUT
	/// UNION classes, ENUMs, and EXPORT FUNCTION prototypes
	[[nodiscard]] std::string emit_c_header( check::program const &prog );
} // namespace daw::basically::compile
