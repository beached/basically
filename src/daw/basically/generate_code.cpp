// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/Intrinsics.h>
#include <llvm/Support/raw_ostream.h>

#include <string>

namespace daw::basically::compile {
	llvm::StructType *generate_code_state::string_type( ) {
		if( auto *t = llvm::StructType::getTypeByName( ctx, "String" ); t ) {
			return t;
		}
		// UTF-8 bytes, size in bytes, capacity, and the metadata word that holds
		// the ASCII flag, the cached Char count and the index of Char offsets
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		return llvm::StructType::create( ctx, { ptr, i64, i64, i64 }, "String" );
	}

	llvm::StructType *generate_code_state::array_type( ) {
		if( auto *t = llvm::StructType::getTypeByName( ctx, "Array" ); t ) {
			return t;
		}
		// Elements, size and capacity, like std::vector
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		return llvm::StructType::create( ctx, { ptr, i64, i64 }, "Array" );
	}

	llvm::Type *generate_code_state::llvm_type( check::TypePtr t ) {
		auto const info = check::get_type_info( t );
		switch( info.kind ) {
		case check::TypeKind::Boolean:
			return llvm::Type::getInt1Ty( ctx );
		case check::TypeKind::SignedInteger:
		case check::TypeKind::UnsignedInteger:
		case check::TypeKind::Byte:
		case check::TypeKind::CodePoint:
			return llvm::Type::getIntNTy( ctx, info.bits );
		case check::TypeKind::Float:
			return info.bits == 32 ? llvm::Type::getFloatTy( ctx )
			                       : llvm::Type::getDoubleTy( ctx );
		case check::TypeKind::String:
			return string_type( );
		case check::TypeKind::Array:
			return array_type( );
		}
		not_implemented( );
	}

	llvm::Type *generate_code_state::llvm_param_type( check::TypePtr t ) {
		if( check::is_aggregate( t ) ) {
			return llvm::PointerType::getUnqual( ctx );
		}
		return llvm_type( t );
	}

	llvm::Value *generate_code_state::widen( llvm::Value *v, check::TypePtr from,
	                                         check::TypePtr to ) {
		daw_fail_if( not check::implicitly_convertible( from, to ),
		             "Unexpected implicit conversion" );
		if( from == to ) {
			return v;
		}
		auto const info = check::get_type_info( from );
		switch( info.kind ) {
		case check::TypeKind::SignedInteger:
			return builder.CreateSExt( v, llvm_type( to ) );
		case check::TypeKind::UnsignedInteger:
			return builder.CreateZExt( v, llvm_type( to ) );
		case check::TypeKind::Float:
			return builder.CreateFPExt( v, llvm_type( to ) );
		case check::TypeKind::Boolean:
		case check::TypeKind::String:
		case check::TypeKind::Byte:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Array:
			break;
		}
		not_implemented( );
	}

	llvm::Value *generate_code_state::generate_as( ast::ASTNodeExpression const &e,
	                                               check::TypePtr to ) {
		auto *v = e.generate_code( *this );
		daw_fail_if( not v, "Expected a value" );
		return widen( v, e.checked_type, to );
	}

	llvm::Value *generate_code_state::default_value( check::TypePtr t ) {
		return llvm::Constant::getNullValue( llvm_type( t ) );
	}

	llvm::Value *generate_code_state::call(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<ast::ASTNodeExpression const *> const &args ) {
		auto values = std::vector<llvm::Value *>( );
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			auto const &param = *f.params[n];
			// A left out argument is the parameter's default value
			auto const &arg = n < args.size( ) ? *args[n] : *param.default_value;
			if( param.is_mutable ) {
				// The checking pass made sure the argument is a variable
				auto const &id = dynamic_cast<ast::ASTNodeIdentifier const &>( arg );
				values.push_back( storage.at( id.declaration ) );
				continue;
			}
			values.push_back( generate_as( arg, param.checked_type ) );
		}
		return builder.CreateCall( functions.at( &f ), values );
	}

	llvm::AllocaInst *generate_code_state::create_local( llvm::Type *t,
	                                                     daw::string_view name ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto &entry = f->getEntryBlock( );
		auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
		return entry_builder.CreateAlloca( t, nullptr,
		                                   static_cast<std::string_view>( name ) );
	}

	void generate_code_state::trap_if( llvm::Value *condition,
	                                   daw::string_view name ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto const n = static_cast<std::string>( name );
		auto *trap = llvm::BasicBlock::Create( ctx, n, f );
		auto *cont = llvm::BasicBlock::Create( ctx, n + ".ok", f );
		builder.CreateCondBr( condition, trap, cont );
		builder.SetInsertPoint( trap );
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
		builder.CreateUnreachable( );
		builder.SetInsertPoint( cont );
	}

	bool generate_code_state::block_terminated( ) {
		return builder.GetInsertBlock( )->getTerminator( ) != nullptr;
	}

	std::string generate_code_state::mangled_name(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto result = f.name + "(";
		bool first = true;
		for( auto const &p : f.params ) {
			if( not first ) {
				result += ',';
			}
			first = false;
			result += p->checked_type->display_name( );
		}
		result += ')';
		return result;
	}

	namespace {
		/// The C entry point: builds the String[] for Main from argc and argv,
		/// calls Main and returns its result as the exit code
		void generate_c_main( generate_code_state &state,
		                      ast::ASTNodeStatementFunctionUser const &main ) {
			auto &ctx = state.ctx;
			auto &b = state.builder;
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto *string_t = state.string_type( );
			auto malloc_fn = state.module->getOrInsertFunction(
			  "malloc", llvm::FunctionType::get( ptr, { i64 }, false ) );
			auto strlen_fn = state.module->getOrInsertFunction(
			  "strlen", llvm::FunctionType::get( i64, { ptr }, false ) );

			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get( i32, { i32, ptr }, false ),
			  llvm::Function::ExternalLinkage, "main", state.module.get( ) );
			auto *argc = fn->getArg( 0 );
			auto *argv = fn->getArg( 1 );
			argc->setName( "argc" );
			argv->setName( "argv" );
			auto *entry = llvm::BasicBlock::Create( ctx, "entry", fn );
			auto *loop = llvm::BasicBlock::Create( ctx, "args", fn );
			auto *body = llvm::BasicBlock::Create( ctx, "args.body", fn );
			auto *done = llvm::BasicBlock::Create( ctx, "args.done", fn );

			b.SetInsertPoint( entry );
			auto *count = b.CreateSExt( argc, i64, "count" );
			auto *bytes =
			  b.CreateMul( count, llvm::ConstantExpr::getSizeOf( string_t ), "bytes" );
			auto *data = b.CreateCall( malloc_fn, { bytes }, "data" );
			auto *index = b.CreateAlloca( i64, nullptr, "index" );
			b.CreateStore( llvm::ConstantInt::get( i64, 0 ), index );
			b.CreateBr( loop );

			b.SetInsertPoint( loop );
			auto *i = b.CreateLoad( i64, index, "i" );
			b.CreateCondBr( b.CreateICmpSLT( i, count ), body, done );

			b.SetInsertPoint( body );
			auto *c_str = b.CreateLoad( ptr, b.CreateGEP( ptr, argv, { i } ), "c_str" );
			auto *len = b.CreateCall( strlen_fn, { c_str }, "len" );
			auto *buf = b.CreateCall( malloc_fn, { len }, "buf" );
			b.CreateMemCpy( buf, llvm::MaybeAlign( 1 ), c_str, llvm::MaybeAlign( 1 ), len );
			auto *elem = b.CreateGEP( string_t, data, { i }, "elem" );
			b.CreateStore( buf, b.CreateStructGEP( string_t, elem, 0 ) );
			b.CreateStore( len, b.CreateStructGEP( string_t, elem, 1 ) );
			b.CreateStore( len, b.CreateStructGEP( string_t, elem, 2 ) );
			b.CreateStore( llvm::ConstantInt::get( i64, 0 ),
			               b.CreateStructGEP( string_t, elem, 3 ) );
			b.CreateStore( b.CreateAdd( i, llvm::ConstantInt::get( i64, 1 ) ), index );
			b.CreateBr( loop );

			b.SetInsertPoint( done );
			auto *array_t = state.array_type( );
			auto *args = b.CreateAlloca( array_t, nullptr, "args" );
			b.CreateStore( data, b.CreateStructGEP( array_t, args, 0 ) );
			b.CreateStore( count, b.CreateStructGEP( array_t, args, 1 ) );
			b.CreateStore( count, b.CreateStructGEP( array_t, args, 2 ) );
			b.CreateRet( b.CreateCall( state.functions.at( &main ), { args } ) );
		}
	} // namespace

	std::string compile( check::program const &prog ) {
		auto state = generate_code_state( );
		// Declare every function first, so that calls can come before
		// definitions and functions can be recursive
		for( auto const *f : prog.functions ) {
			auto param_types = std::vector<llvm::Type *>( );
			for( auto const &p : f->params ) {
				// A MUTABLE parameter is a pointer to the argument
				param_types.push_back( p->is_mutable ? llvm::PointerType::getUnqual( state.ctx )
				                                     : state.llvm_param_type( p->checked_type ) );
			}
			auto *result = f->checked_result_type
			                 ? state.llvm_type( f->checked_result_type )
			                 : llvm::Type::getVoidTy( state.ctx );
			state.functions[f] = llvm::Function::Create(
			  llvm::FunctionType::get( result, param_types, false ),
			  llvm::Function::InternalLinkage, generate_code_state::mangled_name( *f ),
			  state.module.get( ) );
		}
		for( auto const *f : prog.functions ) {
			(void)f->generate_code( state );
		}
		if( prog.main ) {
			generate_c_main( state, *prog.main );
		}
		auto result = std::string( );
		auto os = llvm::raw_string_ostream( result );
		state.module->print( os, nullptr );
		auto errors = std::string( );
		auto es = llvm::raw_string_ostream( errors );
		if( llvm::verifyModule( *state.module, &es ) ) {
			impl::do_error( "Generated invalid IR:\n" + errors + "\n" + result );
		}
		return result;
	}
} // namespace daw::basically::compile
