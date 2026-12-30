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
		/// The directories of the shared utf8proc library
		std::vector<std::string> shared_dirs{ };
		/// The static one
		std::string static_utf8proc{ };
		/// The directory of the prelude's source.  lib/std is in std beside it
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
