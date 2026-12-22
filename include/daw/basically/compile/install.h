// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include <string>
#include <vector>

namespace daw::basically::compile {
	/// Where the files that come with the compiler are
	struct installation {
		/// The directories of the shared utf8proc and runtime libraries
		std::vector<std::string> shared_dirs{ };
		/// The static ones
		std::string static_utf8proc{ };
		std::string static_runtime{ };
		/// What the static runtime library is linked with: a static C++ library,
		/// or an option such as -lstdc++
		std::string cxx_library{ };
		bool cxx_library_is_static = false;
		/// The prelude's source, for errors and debuggers.  The compiler has its
		/// own copy
		std::string prelude{ };
		/// The directory of the libraries that any program can import
		std::string libraries{ };
	};

	/// Finds them.  An installed compiler, bin/basically, has them in
	/// lib/basically beside bin, so the directory both are in can be moved.
	/// Otherwise they are where the compiler was built.  program is main's
	/// argv[0].  It must be called before installed_files( )
	void find_installation( char const *program );

	[[nodiscard]] installation const &installed_files( );
} // namespace daw::basically::compile
