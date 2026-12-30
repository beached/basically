// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <llvm/IR/PassManager.h>

#include <cstdint>
#include <optional>
#include <string>

namespace llvm {
	class Module;
}

namespace daw::basically::compile {
	/// What always ends a program: a precondition violation, or an error that
	/// nothing catches
	struct certain_violation {
		bool is_error = false;
		/// The path of its source file and its line, or empty and 0 when they are
		/// not known, as without the messages of violations
		std::string path{ };
		std::uint32_t line = 0;
		/// What it is, such as "division by zero" or the type of the error, or
		/// empty when it is only known when the program runs
		std::string what{ };
		/// Whether nothing else can stop the program instead
		bool is_only = true;
	};

	/// The metadata of a loop that is known to end: those of the library, and
	/// those the compiler makes
	inline constexpr char const *finite_loop_metadata = "basically.finite";

	/// Calls of functions that do not exist, which find_certain_violation reads
	/// and remove_markers takes out.  The first is where an error that can leave
	/// Main is thrown, with its place and the name of its type, and the second is
	/// where main has an error that nothing caught
	inline constexpr char const *throw_marker = "basically.marker.throw";
	inline constexpr char const *uncaught_marker = "basically.marker.uncaught";

	/// Removes the calls of the markers.  Returns whether there were any
	bool remove_markers( llvm::Module &module );

	/// Finds whether main always stops at a precondition violation or an uncaught
	/// error: every way through it reaches one, whatever the program's arguments
	/// and input are. What cannot be told, such as whether a loop ends or a C
	/// function returns, counts as not stopping.  How much is seen depends on how
	/// much the module was optimized
	[[nodiscard]] std::optional<certain_violation>
	find_certain_violation( llvm::Module &module,
	                        llvm::FunctionAnalysisManager &analyses );
} // namespace daw::basically::compile
