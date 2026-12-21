// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/defines.h"
#include "daw/basically/errors.h"

#include <daw/daw_formatters.h>
#include <daw/daw_unique_ptr.h>

#include <format>
#include <iterator>
#include <limits>
#include <llvm/IR/Value.h>
#include <memory>
#include <string>
#include <string_view>

namespace daw::basically::compile {
	struct generate_code_state;
}

namespace daw::basically::ast {
	struct ASTNode {
		explicit ASTNode( ) = default;
		constexpr virtual ~ASTNode( ) = default;

		[[nodiscard]] virtual llvm::Value *
		generate_code( compile::generate_code_state &state ) const {
			not_implemented( );
		}

		[[nodiscard]] virtual std::string to_json( ) const = 0;

		/// A copy of the node and its children, as the parser made them.  Used to
		/// make a typed copy of a generic function.  Nodes that cannot appear in a
		/// generic function do not implement it
		[[nodiscard]] virtual daw::unique_ptr<ASTNode> clone( ) const;

		/*
		[[nodiscard]] virtual constexpr unsigned precedence( ) const noexcept {
		  return std::numeric_limits<unsigned>::max( );
		}*/

		ASTNode( ASTNode const & ) = delete;
		ASTNode( ASTNode && ) = delete;
		ASTNode &operator=( ASTNode const & ) = delete;
		ASTNode &operator=( ASTNode && ) = delete;
	};

	using ASTNodePtr = daw::unique_ptr<ASTNode>;

	/// The node's kind, the "type" of its JSON, for error messages
	[[nodiscard]] inline std::string node_kind( ASTNode const &node ) {
		auto const json = node.to_json( );
		constexpr std::string_view key = R"("type":")";
		auto const first = json.find( key );
		if( first == std::string::npos ) {
			return "node";
		}
		auto const start = first + key.size( );
		return json.substr( start, json.find( '"', start ) - start );
	}

	inline daw::unique_ptr<ASTNode> ASTNode::clone( ) const {
		impl::do_error( "A generic function cannot yet contain a " +
		                node_kind( *this ) );
	}

	/// Clone a possibly null node, keeping its static type
	template<std::derived_from<ASTNode> T>
	[[nodiscard]] daw::unique_ptr<T> clone_node( daw::unique_ptr<T> const &p ) {
		if( not p ) {
			return nullptr;
		}
		auto copy = p->clone( );
		auto *typed = dynamic_cast<T *>( copy.get( ) );
		daw_fail_if( not typed, "Clone produced a different kind of node" );
		(void)copy.release( );
		return daw::unique_ptr<T>( typed );
	}

	template<std::derived_from<ASTNode> T>
	constexpr std::string to_json( daw::unique_ptr<T> const &p ) {
		if( p ) {
			return p->to_json( );
		}
		return "null";
	}

	template<typename T>
	requires( requires( T const &v ) { v.to_json( ); } ) constexpr std::string
	  to_json( T const &n ) {
		return n.to_json( );
	}

	template<typename Container>
	requires( requires( Container const &c ) {
		std::begin( c );
		std::end( c );
	} ) constexpr std::string to_json( Container const &c ) {
		std::string s = "[";
		bool first = true;
		for( auto const &elem : c ) {
			if( not first ) {
				s += ',';
			} else {
				first = false;
			}
			s += ast::to_json( elem );
		}
		s += ']';
		return s;
	}
} // namespace daw::basically::ast
