// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/compile/certain_violation.h"

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace daw::basically::compile {
	/// What the compiler writes
	enum class OutputKind {
		Executable,
		SharedLibrary,
		StaticLibrary,
		Object,
		Assembly,
		IR
	};

	/// How the optimizer is run, as with -O0 to -O3, -Os and -Oz
	enum class OptimizeLevel { O0, O1, O2, O3, Os, Oz };

	/// What checks a program as it runs, as with --sanitize=address and
	/// --sanitize=thread
	enum class Sanitizer { None, Address, Thread };

	/// How x86 assembly is written, as with -fasm=att and -fasm=intel
	enum class AsmSyntax { ATT, Intel };

	/// Which register spills to warn about, as with --warn-spills
	enum class WarnSpills { None, Loops, All };

	/// A register spill remark from LLVM's register allocator
	struct register_spill {
		/// Source file and line of the loop or function, when known
		std::string path{ };
		std::uint32_t line = 0;
		/// Enclosing function's source file, line, and display name, when known
		std::string function_path{ };
		std::uint32_t function_line = 0;
		std::string function_name{ };
		/// True when the spills are inside a loop rather than function-wide
		bool in_loop = false;
		std::uint64_t spills = 0;
		std::uint64_t reloads = 0;
		std::uint64_t folded_spills = 0;
		std::uint64_t folded_reloads = 0;
	};

	struct emit_options {
		OutputKind kind = OutputKind::Executable;
		OptimizeLevel optimize = OptimizeLevel::O0;
		/// Only x86 has more than one syntax, so Intel is an error for others
		AsmSyntax asm_syntax = AsmSyntax::ATT;
		/// Whether -S writes LLVM's verbose assembly comments (basic blocks,
		/// loops, spills, constant values), as with -fverbose-asm
		bool verbose_asm = false;
		/// Whether a function with a frame larger than a page touches each page of
		/// it in order, so that it cannot step over the stack's guard page
		bool stack_probes = true;
		/// Whether a function with a local array, or a local whose address is
		/// used, puts a canary before its return address and checks it, as with
		/// -fstack-protector-strong
		bool stack_protector = false;
		/// The target triple, or empty for the machine the compiler runs on
		std::string target{ };
		/// The CPU.  "native" is the CPU the compiler runs on, with all of its
		/// features.  Empty is native when compiling for the machine the compiler
		/// runs on and LLVM knows its CPU, otherwise a generic one of the target
		std::string cpu{ };
		/// Target features, such as +avx2,-sse4.1
		std::string features{ };
		/// The file to write, where "-" is standard output
		std::string output{ };
		/// Instruments the program, and links it with the sanitizer's runtime
		Sanitizer sanitize = Sanitizer::None;
		/// For linking: the program that links, which is given the object file.
		/// Empty is cc, or clang when sanitizing, as cc can be a compiler whose
		/// sanitizer runtimes do not match LLVM's instrumentation
		std::string linker{ };
		/// For linking: more directories to search for LIB libraries
		std::vector<std::string> library_dirs{ };
		/// For linking: arguments passed to the linker as they are, in order,
		/// before the libraries the program uses
		std::vector<std::string> linker_args{ };
		/// For linking: whether the program uses the shared utf8proc and runtime
		/// libraries that come with the compiler, instead of having its
		/// own copy of what it needs from them
		bool shared_runtime = false;
		/// For linking a program with debug information: whether it goes in a
		/// file of its own, which debuggers find from the program.  That is
		/// program.debug on Linux and other ELF targets, and program.dSYM on
		/// macOS.  Otherwise it stays in the program, or on macOS in program.o
		bool debug = false;
		bool split_debug = true;
		/// Called when the optimized program always stops at a precondition
		/// violation or an uncaught error, before anything is written
		std::function<void( certain_violation const & )> on_certain_violation{ };
		/// Whether to warn about register spills during code generation
		WarnSpills warn_spills = WarnSpills::None;
		/// Called for each register spill remark when warn_spills is not None
		std::function<void( register_spill const & )> on_register_spill{ };
	};

	/// The target's CPU and operating system, for std.target.arch and
	/// std.target.os, such as "x86_64" and "linux"
	void target_names( std::string const &triple, std::string &arch,
	                   std::string &os );

	/// The target's triple and data layout, for compile( ).  Returns false,
	/// after writing why to standard error, when there is no such target
	/// Tells whether the CPU the options compile for has a feature, such as
	/// avx2, including the features its CPU implies.  Empty for a name that is
	/// not a feature of the target
	[[nodiscard]] std::function<std::optional<bool>( std::string const & )>
	feature_test( emit_options const &options );

	[[nodiscard]] bool target_layout( emit_options const &options,
	                                  std::string &triple,
	                                  std::string &data_layout );

	struct compiled_module;

	/// Optimizes the IR text compile( ) gives, for the target, and writes it in
	/// the form asked for.  Linking runs options.linker with the object file and
	/// every library the program uses.  Returns false, after writing why to
	/// standard error, when it fails
	[[nodiscard]] bool emit( std::string const &ir, emit_options const &options );

	/// Optimizes an in-memory module from compile_module( ) without printing or
	/// re-parsing IR text
	[[nodiscard]] bool emit( compiled_module &&mod, emit_options const &options );
} // namespace daw::basically::compile
