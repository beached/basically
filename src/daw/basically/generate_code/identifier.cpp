// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/ast/ast_node_statement_declare.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionTypeName::generate_code(
	  compile::generate_code_state &state ) const {
		if( not constant ) {
			impl::do_error( "A type is not a value" );
		}
		return constant->generate_code( state );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeIdentifier::generate_code(
	  compile::generate_code_state &state ) const {
		if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>( declaration );
		    c ) {
			if( check::is_fixed_array( checked_type ) ) {
				return state.constant_array( *c );
			}
			if( check::is_object( checked_type ) ) {
				if( auto *g = state.constant_object( *c ); g ) {
					return g;
				}
			}
			auto *handler = state.begin_constant_value( );
			auto *result = state.generate_as( *c->value, checked_type );
			state.end_constant_value( *c, handler );
			return result;
		}
		if( auto const *d = ast::dyn_cast<ASTNodeStatementDeclare>( declaration );
		    d ) {
			auto const symbol = d->c_name.empty( ) ? d->name : d->c_name;
			auto &b = state.builder;
			auto *type = state.llvm_type( checked_type );
			if( state.evaluating ) {
				// What it holds can differ each time, as a lib function's result can
				state.forbidden(
				  std::format( "it reads the lib variable {} from \"{}\"",
					             symbol,
					             d->source_name ) );
				return llvm::PoisonValue::get( type );
			}
			state.foreign_libraries[symbol] = d->source_name;
			// C's bool is a byte
			auto *held = type->isIntegerTy( 1 ) ? b.getInt8Ty( ) : type;
			auto *variable = state.module->getOrInsertGlobal( symbol, held );
			llvm::Value *value = b.CreateLoad( held, variable, identifier_name );
			if( held != type ) {
				value = b.CreateICmpNE( value, b.getInt8( 0 ) );
			}
			return value;
		}
		auto *slot = state.address_of( *this );
		if( check::passed_by_pointer( checked_type ) ) {
			return slot;
		}
		return state.mark_number( state.builder.CreateLoad(
		  state.llvm_type( checked_type ), slot, identifier_name ) );
	}
} // namespace daw::basically::ast
