// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <utility>

namespace daw::basically::ast {
	struct ASTNodeBlock : ASTNode {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Block;
		}

		daw::vector<ASTNodePtr> body{ };

		explicit ASTNodeBlock( )
		  : ASTNode( NodeKind::Block ) {}

		constexpr void append( ASTNodePtr node ) {
			daw_fail_if( not node, "WTF" );
			body.push_back( std::move( node ) );
		}

		constexpr void merge_after( daw::unique_ptr<ASTNodeBlock> other_body ) {
			daw_fail_if( not other_body, "WTF" );
			for( auto &&item : other_body->body ) {
				body.push_back( std::move( item ) );
			}
		}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"block","body":{}}})",
			                    ast::to_json( body ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeBlock>( );
			for( auto const &item : body ) {
				result->append( clone_node( item ) );
			}
			return result;
		}
	};

	using ASTNodeBlockPtr = daw::unique_ptr<ASTNodeBlock>;
} // namespace daw::basically::ast
