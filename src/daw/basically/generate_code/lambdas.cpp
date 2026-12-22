// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

// A lambda's object has, for each variable it captures, two pointers: where
// the variable is, and the storage of the lambda's own copy of it, or null.
// The lambda an expression makes refers to the function's variables, so they
// and it change the same variable.  It is never moved, only copied, and a copy
// copies each variable into storage of its own, which it frees when it is
// destroyed.  So a lambda that leaves the function, which is always a copy,
// has its own variables, and none refers to a function that has ended

namespace daw::basically::compile {
	bool generate_code_state::holds_captures( check::TypePtr t ) const {
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return holds_captures( prog->types.element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		return it != prog->classes.end( ) and it->second.is_lambda and not it->second.captures.empty( );
	}

	void generate_code_state::build_lambda( ast::ASTNodeExpressionLambda const &l, llvm::Value *dest ) {
		auto const t = l.checked_type;
		auto const &ci = class_info( t );
		auto *st = class_type( t );
		auto *null = llvm::ConstantPointerNull::get( llvm::PointerType::getUnqual( ctx ) );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto *place = address_of( *ci.captures[n].source );
			auto const i = static_cast<unsigned>( 2 * n );
			builder.CreateStore( place, builder.CreateStructGEP( st, dest, i ) );
			builder.CreateStore( null, builder.CreateStructGEP( st, dest, i + 1 ) );
		}
	}

	void generate_code_state::load_captures( ast::ASTNodeStatementFunctionUser const &f ) {
		if( not f.owner or not current_me ) {
			return;
		}
		auto const t = prog->types.find( f.owner->name, 0 );
		auto const it = t ? prog->classes.find( t ) : prog->classes.end( );
		if( it == prog->classes.end( ) or not it->second.is_lambda ) {
			return;
		}
		auto *st = class_type( t );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto const &captures = it->second.captures;
		for( std::size_t n = 0; n < captures.size( ); ++n ) {
			auto const &decl = *captures[n].decl;
			auto *place = builder.CreateLoad(
			  ptr, builder.CreateStructGEP( st, current_me, static_cast<unsigned>( 2 * n ) ), decl.name );
			storage[&decl] = place;
			debug_variable( decl, decl.name, decl.checked_type, place, 0 );
		}
	}

	void generate_code_state::define_lambda_functions( check::TypePtr t ) {
		auto const &ci = class_info( t );
		auto *st = class_type( t );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto malloc_fn = module->getOrInsertFunction( "malloc", llvm::FunctionType::get( ptr, { i64 }, false ) );
		auto aligned_fn =
		  module->getOrInsertFunction( "aligned_alloc", llvm::FunctionType::get( ptr, { i64, i64 }, false ) );
		auto free_fn =
		  module->getOrInsertFunction( "free", llvm::FunctionType::get( builder.getVoidTy( ), { ptr }, false ) );
		auto const &layout = module->getDataLayout( );
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
		};

		// A copy has its own copy of each variable
		auto *copy = copy_functions.at( t );
		begin( copy );
		if( not ci.copyable ) {
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			builder.CreateUnreachable( );
		} else {
			auto *dest = copy->getArg( 0 );
			auto *src = copy->getArg( 1 );
			for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
				auto const ct = ci.captures[n].decl->checked_type;
				auto *type = llvm_type( ct );
				auto const size = layout.getTypeAllocSize( type ).getFixedValue( );
				auto const align = layout.getABITypeAlign( type ).value( );
				// aligned_alloc wants a size that is a multiple of the alignment
				auto *storage_ptr =
				  align > 16 ? builder.CreateCall( aligned_fn, { builder.getInt64( align ),
				                                                 builder.getInt64( ( size + align - 1 ) / align * align ) } )
				             : builder.CreateCall( malloc_fn, { builder.getInt64( std::max<std::uint64_t>( size, 1 ) ) } );
				auto const i = static_cast<unsigned>( 2 * n );
				auto *from = builder.CreateLoad( ptr, builder.CreateStructGEP( st, src, i ) );
				if( check::is_object( ct ) ) {
					copy_object( ct, storage_ptr, from );
				} else {
					builder.CreateStore( builder.CreateLoad( type, from ), storage_ptr );
				}
				builder.CreateStore( storage_ptr, builder.CreateStructGEP( st, dest, i ) );
				builder.CreateStore( storage_ptr, builder.CreateStructGEP( st, dest, i + 1 ) );
			}
			builder.CreateRetVoid( );
		}

		// Destroying one frees the copies it owns
		auto *destroy = destroy_functions.at( t );
		begin( destroy );
		auto *object = destroy->getArg( 0 );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const ct = ci.captures[n].decl->checked_type;
			auto *owned = builder.CreateLoad( ptr, builder.CreateStructGEP( st, object, static_cast<unsigned>( 2 * n + 1 ) ) );
			auto *fn = builder.GetInsertBlock( )->getParent( );
			auto *free_it = llvm::BasicBlock::Create( ctx, "free", fn );
			auto *next = llvm::BasicBlock::Create( ctx, "next", fn );
			builder.CreateCondBr( builder.CreateIsNotNull( owned ), free_it, next );
			builder.SetInsertPoint( free_it );
			if( check::is_object( ct ) ) {
				destroy_object( ct, owned );
			}
			builder.CreateCall( free_fn, { owned } );
			builder.CreateBr( next );
			builder.SetInsertPoint( next );
		}
		builder.CreateRetVoid( );
	}
} // namespace daw::basically::compile

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ASTNodeExpressionLambda::generate_code( compile::generate_code_state &state ) const {
		return state.object_temporary( *this );
	}
} // namespace daw::basically::ast
