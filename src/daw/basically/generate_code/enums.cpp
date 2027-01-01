// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_enum.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/ADT/APInt.h>
#include <llvm/IR/Constants.h>

#include <algorithm>
#include <vector>

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionValueEnum::generate_code(
	  compile::generate_code_state &state ) const {
		daw_fail_if( not decl or not decl->is_numbered,
		             "Unexpected unchecked enum value" );
		return state.enum_constant( checked_type, decl->values[index].number );
	}
} // namespace daw::basically::ast

namespace daw::basically::compile {
	llvm::ConstantInt *generate_code_state::enum_constant( check::TypePtr t,
	                                                       __int128 number ) {
		// The low bits are the same for signed and unsigned numbers
		auto const bits = check::get_type_info( t ).bits;
		return llvm::ConstantInt::get(
		  ctx,
		  llvm::APInt( 64U, static_cast<std::uint64_t>( number ) )
		    .zextOrTrunc( bits ) );
	}

	void generate_code_state::require_enum_value( check::TypePtr t,
	                                              llvm::Value *v ) {
		auto numbers = std::vector<__int128>( );
		for( auto const &e : t->enum_decl->values ) {
			numbers.push_back( e.number );
		}
		std::sort( numbers.begin( ), numbers.end( ) );
		// One comparison for each run of consecutive numbers
		llvm::Value *listed = builder.getFalse( );
		for( std::size_t first = 0; first < numbers.size( ); ) {
			auto last = first;
			while( last + 1 < numbers.size( ) and
			       numbers[last + 1] == numbers[last] + 1 ) {
				++last;
			}
			auto *offset = builder.CreateSub( v, enum_constant( t, numbers[first] ) );
			auto *in_run = builder.CreateICmpULE(
			  offset, enum_constant( t, numbers[last] - numbers[first] ) );
			listed = builder.CreateOr( listed, in_run );
			first = last + 1;
		}
		trap_if( builder.CreateNot( listed ), "as.enum" );
	}
} // namespace daw::basically::compile
