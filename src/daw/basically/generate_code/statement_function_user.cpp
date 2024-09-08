// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	llvm::Type *ASTNodeExpressionTypeName::get_llvm_type(
	  compile::generate_code_state &state ) const {
		if( identifier == "Int8" ) {
			return llvm::Type::getInt8Ty( state.ctx );
		}
		if( identifier == "Int16" ) {
			return llvm::Type::getInt16Ty( state.ctx );
		}
		if( identifier == "Int32" ) {
			return llvm::Type::getInt32Ty( state.ctx );
		}
		if( identifier == "Int64" ) {
			return llvm::Type::getInt64Ty( state.ctx );
		}
		not_implemented( );
	}

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		auto param_types = daw::vector<llvm::Type *>( );
		for( auto const &param : params ) {
			param_types.push_back( param->type->get_llvm_type( state ) );
		}
		auto *fn_ty = llvm::FunctionType::get(
		  result_type->get_llvm_type( state ),
		  { param_types.data( ), param_types.size( ) }, false );
		auto *func = llvm::Function::Create( fn_ty, llvm::Function::ExternalLinkage,
		                                     name, state.module.get( ) );
		auto *block = llvm::BasicBlock::Create( state.ctx, "entry", func );
		auto builder = llvm::IRBuilder<>( block );
		auto args = std::vector<llvm::Argument *>( );
		{
			auto fargs_start = func->arg_begin( );
			auto fargs_end = func->arg_end( );
			auto param_start = params.begin( );
			while( fargs_start != fargs_end ) {
				fargs_start->setName( param_start->get( )->name );
				args.push_back( fargs_start );
				++fargs_start;
				++param_start;
			}
		}
		not_implemented( );
	}
} // namespace daw::basically::ast
