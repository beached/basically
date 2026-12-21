// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_return.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeStatementReturn::generate_code(
	  compile::generate_code_state &state ) const {
		if( not expression ) {
			state.emit_cleanups( 0 );
			state.builder.CreateRetVoid( );
			return nullptr;
		}
		auto const t = state.current_function->checked_result_type;
		if( check::is_class( t ) ) {
			auto const *e = expression.get( );
			while( auto const *b = dynamic_cast<ASTNodeExpressionBracketed const *>( e ) ) {
				e = b->expression.get( );
			}
			auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e );
			auto const *local =
			  id ? dynamic_cast<ASTNodeStatementVar const *>( id->declaration ) : nullptr;
			if( local and not state.prog->member_of.contains( local ) ) {
				// A local is not used after it is returned, so it is moved, not
				// copied, and not destroyed
				auto *st = state.class_type( t );
				state.builder.CreateStore(
				  state.builder.CreateLoad( st, state.storage.at( local ) ),
				  state.current_sret );
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0, local );
			} else {
				state.generate_into( *expression, state.current_sret );
				state.flush_temporaries( 0 );
				state.emit_cleanups( 0 );
			}
			state.builder.CreateRetVoid( );
			return nullptr;
		}
		auto *value = state.generate_as( *expression, t );
		state.flush_temporaries( 0 );
		state.emit_cleanups( 0 );
		state.builder.CreateRet( value );
		return nullptr;
	}
} // namespace daw::basically::ast
