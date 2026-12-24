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
// and it change the same variable.  A copy copies each variable into storage of
// its own, which it frees when it is destroyed.  Moving one takes over the
// variables it owns, and copies those it refers to.  So a lambda that leaves the
// function, which is always copied or moved, has its own variables, and none
// refers to a function that has ended.
//
// A variable that nothing uses after a lambda that is moved on or returned is
// itself moved into the lambda, when that is made.  That is how a lambda has an
// object that cannot be copied

namespace daw::basically::compile {
	bool generate_code_state::holds_captures( check::TypePtr t ) const {
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return holds_captures( prog->types.element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		return it != prog->classes.end( ) and it->second.is_lambda and not it->second.captures.empty( );
	}

	llvm::Value *generate_code_state::capture_storage( check::TypePtr t ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *type = llvm_type( t );
		auto const &layout = module->getDataLayout( );
		auto const size = layout.getTypeAllocSize( type ).getFixedValue( );
		auto const align = layout.getABITypeAlign( type ).value( );
		if( align > 16 ) {
			// aligned_alloc wants a size that is a multiple of the alignment
			auto aligned_fn =
			  module->getOrInsertFunction( "aligned_alloc", llvm::FunctionType::get( ptr, { i64, i64 }, false ) );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( aligned_fn.getCallee( ) ); fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addParamAttr( 0, llvm::Attribute::AllocAlign );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr( llvm::Attribute::getWithAllocSizeArgs( ctx, 1, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			return builder.CreateCall(
			  aligned_fn, { builder.getInt64( align ), builder.getInt64( ( size + align - 1 ) / align * align ) } );
		}
		auto malloc_fn = module->getOrInsertFunction( "malloc", llvm::FunctionType::get( ptr, { i64 }, false ) );
		if( auto *fn = llvm::dyn_cast<llvm::Function>( malloc_fn.getCallee( ) ); fn ) {
			fn->addRetAttr( llvm::Attribute::NoAlias );
			fn->addFnAttr( llvm::Attribute::getWithAllocKind(
			  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
			fn->addFnAttr( llvm::Attribute::getWithAllocSizeArgs( ctx, 0, std::nullopt ) );
			fn->addFnAttr( "alloc-family", "malloc" );
		}
		return builder.CreateCall( malloc_fn, { builder.getInt64( std::max<std::uint64_t>( size, 1 ) ) } );
	}

	void generate_code_state::require_leavable( check::TypePtr t ) const {
		auto const &ci = class_info( t );
		for( auto const &c : ci.captures ) {
			if( prog->moves.contains( c.source.get( ) ) or ( not c.stays and copyable( c.decl->checked_type ) ) ) {
				continue;
			}
			auto const where =
			  current_function ? std::format( "In {}: ", current_function->name ) : std::string( );
			if( c.stays ) {
				impl::do_error( std::format( "{}The {} cannot be copied or returned, as {}", where, t->display_name( ),
				                             ci.not_copyable_reason ) );
			}
			impl::do_error( std::format(
			  "{}The {} cannot leave the function it is made in.  It refers to {}, which cannot be copied, and is not "
			  "moved into it, as it is not a local variable that only this lambda uses from there on",
			  where, t->display_name( ), c.decl->name ) );
		}
	}

	void generate_code_state::build_lambda( ast::ASTNodeExpressionLambda const &l, llvm::Value *dest ) {
		auto const t = l.checked_type;
		auto const &ci = class_info( t );
		auto *st = class_type( t );
		auto *null = llvm::ConstantPointerNull::get( llvm::PointerType::getUnqual( ctx ) );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const i = static_cast<unsigned>( 2 * n );
			if( auto *moved = take_moved( *ci.captures[n].source ); moved ) {
				// Nothing else uses it from here on, so it becomes the lambda's
				auto const ct = ci.captures[n].decl->checked_type;
				auto *owned = capture_storage( ct );
				move_object( ct, owned, moved );
				builder.CreateStore( owned, builder.CreateStructGEP( st, dest, i ) );
				builder.CreateStore( owned, builder.CreateStructGEP( st, dest, i + 1 ) );
				continue;
			}
			auto *place = address_of( *ci.captures[n].source );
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
		auto free_fn =
		  module->getOrInsertFunction( "free", llvm::FunctionType::get( builder.getVoidTy( ), { ptr }, false ) );
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
		};

		auto copy_value = [&]( check::TypePtr ct, llvm::Value *to, llvm::Value *from ) {
			if( check::is_object( ct ) ) {
				copy_object( ct, to, from );
			} else {
				builder.CreateStore( builder.CreateLoad( llvm_type( ct ), from ), to );
			}
		};

		// Moving one takes over the variables it owns, and copies the others
		auto *leave = leave_functions.at( t );
		begin( leave );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const &c = ci.captures[n];
			auto const ct = c.decl->checked_type;
			auto const i = static_cast<unsigned>( 2 * n );
			auto *to = leave->getArg( 0 );
			auto *from = leave->getArg( 1 );
			auto *owned = builder.CreateLoad( ptr, builder.CreateStructGEP( st, from, i + 1 ) );
			auto *entry = builder.GetInsertBlock( );
			auto *refers = llvm::BasicBlock::Create( ctx, "refers", leave );
			auto *next = llvm::BasicBlock::Create( ctx, "next", leave );
			builder.CreateCondBr( builder.CreateIsNotNull( owned ), next, refers );
			builder.SetInsertPoint( refers );
			llvm::Value *made = nullptr;
			if( not c.stays and copyable( ct ) ) {
				made = capture_storage( ct );
				copy_value( ct, made, builder.CreateLoad( ptr, builder.CreateStructGEP( st, from, i ) ) );
				refers = builder.GetInsertBlock( );
				builder.CreateBr( next );
			} else {
				// require_leavable makes sure that it owns this one
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				builder.CreateUnreachable( );
			}
			builder.SetInsertPoint( next );
			auto *place = builder.CreatePHI( ptr, 2 );
			place->addIncoming( owned, entry );
			if( made ) {
				place->addIncoming( made, refers );
			}
			builder.CreateStore( place, builder.CreateStructGEP( st, to, i ) );
			builder.CreateStore( place, builder.CreateStructGEP( st, to, i + 1 ) );
		}
		builder.CreateRetVoid( );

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
				auto *storage_ptr = capture_storage( ct );
				auto const i = static_cast<unsigned>( 2 * n );
				auto *from = builder.CreateLoad( ptr, builder.CreateStructGEP( st, src, i ) );
				copy_value( ct, storage_ptr, from );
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
