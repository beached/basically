// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically.h"

#include <daw/daw_string_view.h>

using namespace daw::string_view_literals;

int main( int, char **argv ) {
	auto n = daw::basically::parser::parse( argv[0] );
	(void)n;
}
