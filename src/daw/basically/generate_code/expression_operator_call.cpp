// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_operator_builtins.h"
#include "daw/basically/ast/ast_node_expression_operator_call.h"
#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/compile/generate_code_state.h"

#include <daw/daw_concepts.h>
#include <daw/daw_cxmath.h>

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinAdd::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateAdd( lval, rval );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinMul::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateMul( lval, rval );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinExp::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateMul( lval, rval );
	}

	namespace {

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
		auto rptr =
		  dynamic_cast<ast::ASTNodeExpressionValueInteger *>( right.get( ) );
		if( not rptr ) {
			not_implemented( );
		}
		if( left ) {
			auto lptr =
			  dynamic_cast<ast::ASTNodeExpressionValueInteger *>( left.get( ) );
			if( not lptr ) {
				not_implemented( );
			}
			// binary infix
			if( identifier.size( ) > 1 ) {
				not_implemented( );
			}
			switch( identifier[0] ) {
			case '+':
				return ASTNodeExpressionOperatorBuiltinAdd( lptr, rptr )
				  .generate_code( state );
			case '*':
				return ASTNodeExpressionOperatorBuiltinMul( lptr, rptr )
				  .generate_code( state );
			default:
				not_implemented( );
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
