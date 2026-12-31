// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	/// x IS T is worked out at compile time, except for an Any, which is
	/// tested by the type of the error it holds
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionIsType::generate_code(
	  compile::generate_code_state &state ) const {
		if( variant_index ) {
			auto &b = state.builder;
			auto const &ci = state.class_info( expression->checked_type );
			auto const mark = state.temporaries.size( );
			auto *tag = state.variant_tag( ci, state.address_of( *expression ) );
			state.flush_temporaries( mark );
			return b.CreateICmpEQ( tag,
			                       llvm::ConstantInt::get(
			                         state.variant_tag_type( ci ), *variant_index ) );
		}
		if( any_variable ) {
			auto &b = state.builder;
			auto const reaching = state.prog->caught.find( any_variable );
			if( reaching == state.prog->caught.end( ) or
			    not reaching->second.contains( tested ) ) {
				// Nothing that reaches the CATCH throws it
				return b.getFalse( );
			}
			auto *tag = b.CreateLoad(
			  b.getInt64Ty( ), state.error_tag( state.storage.at( any_variable ) ) );
			return b.CreateICmpEQ( tag, b.getInt64( state.tag_of( tested ) ) );
		}
		return llvm::ConstantInt::get( llvm::Type::getInt1Ty( state.ctx ),
		                               result ? 1U : 0U );
	}
} // namespace daw::basically::ast
