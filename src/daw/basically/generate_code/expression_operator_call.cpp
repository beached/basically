// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_operator_call.h"
#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	namespace {
		llvm::Value *mul( ast::ASTNodeExpressionValueInteger const &lhs,
		                  ast::ASTNodeExpressionValueInteger const &rhs,
		                  compile::generate_code_state &state ) {
			daw_fail_if( lhs.is_signed( ) != rhs.is_signed( ),
			             "Must explicitly convert the signedness" );
			daw_fail_if( lhs.size( ) != rhs.size( ),
			             "Must explicitly convert so sizes match" );

			auto *lval = lhs.generate_code( state );
			auto *rval = rhs.generate_code( state );
			return state.builder.CreateMul( lval, rval, "multmp" );
		}

		llvm::Value *add( ast::ASTNodeExpressionValueInteger const &lhs,
		                  ast::ASTNodeExpressionValueInteger const &rhs,
		                  compile::generate_code_state &state ) {
			daw_fail_if( lhs.is_signed( ) != rhs.is_signed( ),
			             "Must explicitly convert the signedness" );
			daw_fail_if( lhs.size( ) != rhs.size( ),
			             "Must explicitly convert so sizes match" );

			auto *lval = lhs.generate_code( state );
			auto *rval = rhs.generate_code( state );
			return state.builder.CreateAdd( lval, rval, "addtmp" );
		}

		llvm::Value *neg( ast::ASTNodeExpressionValueInteger const &rhs,
		                  compile::generate_code_state &state ) {
			auto *val = rhs.generate_code( state );
			return state.builder.CreateNeg( val, "negtmp" );
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionOperatorCall::generate_code(
	  compile::generate_code_state &state ) const {
		daw_fail_if( identifier.empty( ), "Invalid identifier name" );
		daw_fail_if( not right, "Invalid operator" );
		auto rptr = dynamic_cast<ast::ASTNodeExpressionValueInteger const *>( right.get( ) );
		if( not rptr ) {
			not_implemented( );
		}
		if( left ) {
			auto lptr = dynamic_cast<ast::ASTNodeExpressionValueInteger const *>( left.get( ) );
			if( not lptr ) {
				not_implemented( );
			}
			// binary infix
			if( identifier.size( ) > 1 ) {
				not_implemented( );
			}
			switch( identifier[0] ) {
			case '+':
				return add( *lptr, *rptr, state );
			case '*':
				return mul( *lptr, *rptr, state );
			default:
				not_implemented( );
				break;
			}
		}
		if( identifier.size( ) > 1 ) {
			not_implemented( );
		}
		if( identifier[0] == '-' ) {
			return neg( *rptr, state );
		}
		// unary prefix
		not_implemented( );
	}
} // namespace daw::basically::ast
