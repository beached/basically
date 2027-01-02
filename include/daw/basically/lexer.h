// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "lexer/lex_iter.h"
#include "lexer/lexer_types.h"

#include <daw/daw_string_view.h>
#include <daw/vector.h>

namespace daw::basically::lexer {
	/// Whether a word is a keyword or reserved, so cannot be used as a name
	[[nodiscard]] bool is_reserved_word( daw::string_view word ) noexcept;

#if not defined( DAW_BASICALLY_CX_IMPL )
	daw::vector<LexValue> lexer( daw::string_view source );
#endif
	/// Every word that is a keyword, in lower case
	daw::vector<daw::string_view> keyword_names( );
} // namespace daw::basically::lexer
