// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_function.h"
#include "ast_node_let.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeClass : ASTNode {
		daw::string_view name;
		daw::vector<ASTNodeLetPtr> variables{ };
		daw::vector<ASTNodeFunctionPtr> functions{ };

		explicit constexpr ASTNodeClass( daw::string_view class_name ) noexcept
		  : name( class_name ) {}

		constexpr void append_variable( ASTNodeLetPtr node ) {
			variables.push_back( std::move( node ) );
		}

		constexpr void append_function( ASTNodeFunctionPtr node ) {
			functions.push_back( std::move( node ) );
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return fmt::format(
			  R"({{"type":"class","identifier":"{}","variables":{},"functions":{}}})",
			  static_cast<std::string_view>( name ), ast::to_json( variables ),
			  ast::to_json( functions ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::compiler_state &state ) const override;
	};

	using ASTNodeClassPtr = daw::unique_ptr<ASTNodeClass>;
} // namespace daw::basically::ast
