// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast/ast_node_block.h"
#include "daw/basically/sources.h"
#include "lexer.h"

#include <daw/daw_string_view.h>

namespace daw::basically::parser {
#if not defined( DAW_BASICALLY_CX_IMPL )
	/// Parses the prelude, the libraries and the program into one block of
	/// declarations.  allow_reserved lets source use the names starting with __
	/// that are reserved for the prelude, to test them
	ast::ASTNodeBlockPtr parse( sources &all, bool allow_reserved = false );
#endif
} // namespace daw::basically::parser
