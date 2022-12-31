// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "../errors.h"

#include <daw/daw_unique_ptr.h>

#include <llvm/IR/Value.h>
#include <memory>

namespace daw::basically::ast {
	struct ASTNode {
		explicit ASTNode( ) = default;
		constexpr virtual ~ASTNode( ) = default;

		[[nodiscard]] virtual llvm::Value *generate_code( ) const = 0;

		ASTNode( ASTNode const & ) = delete;
		ASTNode( ASTNode && ) = delete;
		ASTNode &operator=( ASTNode const & ) = delete;
		ASTNode &operator=( ASTNode && ) = delete;
	};

	using ASTNodePtr = daw::unique_ptr<ASTNode>;
} // namespace daw::basically::ast
