// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/parser.h"
#include "daw/basically/ast.h"
#include "daw/basically/parser/parser_state.h"

#include <daw/daw_string_view.h>
#include <daw/daw_unique_ptr.h>

namespace daw::basically::parser {
	ast::ASTNodePtr parse( daw::string_view source ) {
		return { };
	}
} // namespace daw::basically::parser