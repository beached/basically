// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//
// The copies of nodes that a pack expands, see pack_expansion.h

#include "daw/basically/ast/pack_expansion.h"
#include "daw/basically/ast/ast_node.h"
#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/ast/ast_node_expression_postfix.h"
#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/ast/ast_node_statement_break.h"
#include "daw/basically/ast/ast_node_statement_continue.h"
#include "daw/basically/ast/ast_node_statement_loop_for_each.h"
#include "daw/basically/ast/ast_node_statement_loop_loop_endloop.h"

#include <cstdint>
#include <utility>

namespace daw::basically::ast {
	namespace {
		/// A BREAK or CONTINUE in a FOREACH over a pack, outside any loop of its
		/// own, would leave the copy of the body, not the FOREACH
		void require_own_loop( char const *what ) {
			if( auto const *x = current_expansion; x and x->unrolled > 0 and x->loops == 0 ) {
				impl::do_error( std::format( "{} is not supported directly in a FOREACH over the pack "
				                             "{} yet",
				                             what, x->pack ) );
			}
		}

		/// Copies a loop's parts, counting it as a loop inside a FOREACH body
		/// copied for a pack
		template<typename F>
		[[nodiscard]] auto as_loop( F copy ) {
			auto *x = current_expansion;
			if( x ) {
				++x->loops;
			}
			auto result = copy( );
			if( x ) {
				--x->loops;
			}
			return result;
		}
	} // namespace

	daw::unique_ptr<ASTNode> ASTNodeStatementBreak::clone( ) const {
		require_own_loop( "BREAK" );
		return daw::make_unique<ASTNodeStatementBreak>( );
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementContinue::clone( ) const {
		require_own_loop( "CONTINUE" );
		return daw::make_unique<ASTNodeStatementContinue>( );
	}

	daw::unique_ptr<ASTNode> ASTNodeIdentifier::clone( ) const {
		if( auto const *x = current_expansion; x ) {
			// In a FOREACH body copied for the pack, its variable is the argument
			if( not x->variable.empty( ) and identifier_name == x->variable ) {
				return daw::make_unique<ASTNodeIdentifier>( x->element );
			}
			if( identifier_name == x->pack ) {
				impl::do_error( std::format( "The pack {} can only be used by FOREACH and Size( )",
				                             x->pack ) );
			}
		}
		return daw::make_unique<ASTNodeIdentifier>( identifier_name );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionMethodCall::clone( ) const {
		if( auto const *x = current_expansion; x and method == "Size" and params.empty( ) ) {
			// The pack's Size( ) is the number of its arguments
			if( auto const *id = dynamic_cast<ASTNodeIdentifier const *>( object.get( ) );
			    id and id->identifier_name == x->pack ) {
				return daw::make_unique<ASTNodeExpressionValueInt64>(
				  static_cast<std::int64_t>( x->count ) );
			}
		}
		return daw::make_unique<ASTNodeExpressionMethodCall>(
		  clone_node( object ), method, postfix_impl::clone_all( params ) );
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementLoopLoopEndLoop::clone( ) const {
		return as_loop( [&] {
			return daw::make_unique<ASTNodeStatementLoopLoopEndLoop>( clone_node( loop_body ),
			                                                         clone_node( step_body ) );
		} );
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementLoopForEach::clone( ) const {
		auto *x = current_expansion;
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( group.get( ) );
		if( not x or not id or id->identifier_name != x->pack ) {
			return as_loop( [&] {
				return daw::make_unique<ASTNodeStatementLoopForEach>( element, clone_node( group ),
				                                                     clone_node( loop_body ) );
			} );
		}
		// A copy of the body for each argument, in order, each its own block
		auto result = daw::make_unique<ASTNodeBlock>( );
		auto saved = std::make_pair( std::exchange( x->variable, element ),
		                             std::exchange( x->element, std::string( ) ) );
		auto const saved_loops = std::exchange( x->loops, 0U );
		++x->unrolled;
		for( std::size_t n = 0; n < x->count; ++n ) {
			x->element = pack_element( x->pack, n );
			result->append( clone_node( loop_body ) );
		}
		--x->unrolled;
		x->loops = saved_loops;
		x->variable = std::move( saved.first );
		x->element = std::move( saved.second );
		return result;
	}
} // namespace daw::basically::ast
