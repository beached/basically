// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/compile/install.h"

// The files' places where the compiler was built, written by the build
#include "basically_build_paths.h"

#include <llvm/Support/FileSystem.h>
#include <llvm/Support/Path.h>

namespace daw::basically::compile {
	namespace {
		installation files{ };
	} // namespace

	void find_installation( char const *program ) {
		files.shared_dirs = { BASICALLY_BUILD_UTF8PROC_DIR, BASICALLY_BUILD_RUNTIME_DIR };
		files.static_utf8proc = BASICALLY_BUILD_STATIC_UTF8PROC;
		files.static_runtime = BASICALLY_BUILD_STATIC_RUNTIME;
		files.asan_runtime = BASICALLY_BUILD_ASAN_RUNTIME;
		files.tsan_runtime = BASICALLY_BUILD_TSAN_RUNTIME;
		files.prelude = BASICALLY_BUILD_PRELUDE;
		files.libraries = BASICALLY_BUILD_LIBRARIES;

		// Links to the compiler are followed, so one can be in a directory of PATH
		auto const executable =
		  llvm::sys::fs::getMainExecutable( program, reinterpret_cast<void *>( &find_installation ) );
		auto directory = llvm::SmallString<256>( llvm::sys::path::parent_path( executable ) );
		llvm::sys::path::append( directory, "..", "lib", "basically" );
		llvm::sys::path::remove_dots( directory, true );
		auto const in_directory = [&]( char const *name ) {
			auto path = directory;
			llvm::sys::path::append( path, name );
			return std::string( path.str( ) );
		};
		if( not executable.empty( ) and llvm::sys::fs::exists( in_directory( "libbasically_runtime.a" ) ) ) {
			files.shared_dirs = { std::string( directory.str( ) ) };
			files.static_utf8proc = in_directory( "libutf8proc.a" );
			files.static_runtime = in_directory( "libbasically_runtime.a" );
			auto const if_present = [&]( char const *name ) {
				auto path = in_directory( name );
				return llvm::sys::fs::exists( path ) ? path : std::string( );
			};
			files.asan_runtime = if_present( "libbasically_runtime_asan.a" );
			files.tsan_runtime = if_present( "libbasically_runtime_tsan.a" );
			files.prelude = in_directory( "prelude" );
			files.libraries = in_directory( "libraries" );
		}
		files.cxx_library = std::string( BASICALLY_CXX_LIBRARY );
	}

	installation const &installed_files( ) {
		return files;
	}
} // namespace daw::basically::compile
