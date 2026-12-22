// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>
#include <llvm/IR/Intrinsics.h>

#include <string_view>

namespace daw::basically::ast {
	namespace {
		/// The units of a Char8[] from offset on, after checking that offset is
		/// one of its elements
		[[nodiscard]] llvm::Value *units_from( compile::generate_code_state &state,
		                                       llvm::Value *units, llvm::Value *offset ) {
			auto &b = state.builder;
			state.trap_if( b.CreateICmpUGE( offset, state.array_size( units ) ), "utf8.offset" );
			return b.CreateGEP( llvm::Type::getInt8Ty( state.ctx ), state.array_data( units ),
			                    offset );
		}

		/// The utf8proc functions, for the prelude's Unicode support.  Their
		/// arguments are the units of a Char8[], and their results are stored
		/// the way Basically stores them
		[[nodiscard]] bool generate_utf8proc( compile::generate_code_state &state,
		                                      ASTNodeStatementFunction const &f,
		                                      std::string_view name ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *i1 = llvm::Type::getInt1Ty( ctx );
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			// A parameter's storage: the argument for one passed by pointer or
			// MUTABLE, otherwise the local holding its value
			auto place = [&]( std::size_t n ) { return state.storage.at( f.params[n].get( ) ); };
			auto value = [&]( std::size_t n ) {
				return b.CreateLoad( state.llvm_type( f.params[n]->checked_type ), place( n ) );
			};
			if( name == "utf8proc_iterate" ) {
				auto *units = place( 0 );
				auto *offset = value( 1 );
				auto *from = units_from( state, units, offset );
				auto *remaining = b.CreateSub( state.array_size( units ), offset );
				auto *decoded = state.create_local( i32, "decoded" );
				auto iterate = state.module->getOrInsertFunction(
				  "utf8proc_iterate", llvm::FunctionType::get( i64, { ptr, i64, ptr }, false ) );
				auto *count = b.CreateCall( iterate, { from, remaining, decoded } );
				// The code point is only stored when the units are valid
				auto *valid = b.CreateICmpSGT( count, llvm::ConstantInt::get( i64, 0 ) );
				b.CreateStore( b.CreateSelect( valid, b.CreateLoad( i32, decoded ),
				                               b.CreateLoad( i32, place( 2 ) ) ),
				               place( 2 ) );
				b.CreateRet( count );
				return true;
			}
			if( name == "utf8proc_grapheme_break_stateful" ) {
				auto *type = llvm::FunctionType::get( i1, { i32, i32, ptr }, false );
				auto grapheme_break =
				  state.module->getOrInsertFunction( "utf8proc_grapheme_break_stateful", type );
				if( auto *callee = llvm::dyn_cast<llvm::Function>( grapheme_break.getCallee( ) ) ) {
					// A C bool is returned zero extended
					callee->addRetAttr( llvm::Attribute::ZExt );
				}
				auto *call = b.CreateCall( grapheme_break, { value( 0 ), value( 1 ), place( 2 ) } );
				call->addRetAttr( llvm::Attribute::ZExt );
				b.CreateRet( call );
				return true;
			}
			if( name == "utf8proc_NFC" ) {
				auto *units = place( 0 );
				auto *result = state.current_sret;
				auto *size = state.array_size( units );
				auto *func = b.GetInsertBlock( )->getParent( );
				auto *empty = llvm::BasicBlock::Create( ctx, "nfc.empty", func );
				auto *map = llvm::BasicBlock::Create( ctx, "nfc.map", func );
				b.CreateCondBr( b.CreateICmpEQ( size, llvm::ConstantInt::get( i64, 0 ) ), empty, map );
				b.SetInsertPoint( empty );
				auto *zero = llvm::ConstantInt::get( i64, 0 );
				state.store_array( result, llvm::ConstantPointerNull::get( ptr ), zero, zero );
				b.CreateRetVoid( );
				b.SetInsertPoint( map );
				// utf8proc_map allocates the result with malloc and adds a
				// terminating 0, as arrays do
				auto *mapped = state.create_local( ptr, "mapped" );
				auto map_function = state.module->getOrInsertFunction(
				  "utf8proc_map", llvm::FunctionType::get( i64, { ptr, i64, ptr, i32 }, false ) );
				constexpr unsigned stable = 1U << 1U;
				constexpr unsigned compose = 1U << 3U;
				auto *count =
				  b.CreateCall( map_function, { state.array_data( units ), size, mapped,
				                                llvm::ConstantInt::get( i32, stable | compose ) } );
				state.trap_if( b.CreateICmpSLT( count, zero ), "utf8.invalid" );
				state.store_array( result, b.CreateLoad( ptr, mapped ), count, count );
				b.CreateRetVoid( );
				return true;
			}
			if( name == "utf8proc_encode_char" ) {
				// A code point has at most 4 units
				auto *units = place( 1 );
				auto *size = state.array_size( units );
				b.CreateCall( state.reserve_functions.at( f.params[1]->checked_type ),
				              { units, b.CreateAdd( size, llvm::ConstantInt::get( i64, 4 ) ) } );
				auto *end =
				  b.CreateGEP( llvm::Type::getInt8Ty( ctx ), state.array_data( units ), size );
				auto encode = state.module->getOrInsertFunction(
				  "utf8proc_encode_char", llvm::FunctionType::get( i64, { i32, ptr }, false ) );
				auto *count = b.CreateCall( encode, { value( 0 ), end } );
				b.CreateStore( b.CreateAdd( size, count ), state.array_field( units, 1 ) );
				state.terminate( f.params[1]->checked_type, units );
				b.CreateRetVoid( );
				return true;
			}
			return false;
		}

		/// Writes the units of a Char8[] from offset on, and a new line, with one
		/// call of writev, so that they do not have to be put together first
		void generate_write_line( compile::generate_code_state &state,
		                          ASTNodeStatementFunction const &f ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto *file = b.CreateLoad( i32, state.storage.at( f.params[0].get( ) ) );
			auto *units = state.storage.at( f.params[1].get( ) );
			auto *offset = b.CreateLoad( i64, state.storage.at( f.params[2].get( ) ) );
			auto *size = state.array_size( units );
			// An offset of size leaves just the new line
			state.trap_if( b.CreateICmpUGT( offset, size ), "write.offset" );
			auto *part = llvm::StructType::get( ctx, { ptr, i64 } );
			auto *parts_type = llvm::ArrayType::get( part, 2 );
			auto *parts = state.create_local( parts_type, "parts" );
			auto store_part = [&]( unsigned n, llvm::Value *data, llvm::Value *count ) {
				auto *p = b.CreateConstInBoundsGEP2_32( parts_type, parts, 0, n );
				b.CreateStore( data, b.CreateStructGEP( part, p, 0 ) );
				b.CreateStore( count, b.CreateStructGEP( part, p, 1 ) );
			};
			store_part( 0,
			            b.CreateGEP( llvm::Type::getInt8Ty( ctx ), state.terminated_data( units ),
			                         offset ),
			            b.CreateSub( size, offset ) );
			store_part( 1, b.CreateGlobalString( "\n", "newline" ),
			            llvm::ConstantInt::get( i64, 1 ) );
			auto writev = state.module->getOrInsertFunction(
			  "writev", llvm::FunctionType::get( i64, { i32, ptr, i32 }, false ) );
			b.CreateRet(
			  b.CreateCall( writev, { file, parts, llvm::ConstantInt::get( i32, 2 ) } ) );
		}

		/// The body of a DECLAREd INTRINSIC.  The checking pass has checked its
		/// signature
		void generate_intrinsic( compile::generate_code_state &state,
		                         ASTNodeStatementFunction const &f,
		                         llvm::Function &func ) {
			auto &b = state.builder;
			std::string_view const name = f.intrinsic;
			if( generate_utf8proc( state, f, name ) ) {
				return;
			}
			if( name == "write_line" ) {
				generate_write_line( state, f );
				return;
			}
			if( name == "trap" ) {
				// A precondition violation terminates the program
				func.addFnAttr( llvm::Attribute::NoReturn );
				b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				b.CreateUnreachable( );
				return;
			}
			if( name == "copy_from_handle" ) {
				// Replaces the array's elements with count copied from C memory
				auto const t = f.params[2]->checked_type;
				auto *into = state.storage.at( f.params[2].get( ) );
				state.destroy_object( t, into );
				state.fill_from_c( t, into, func.getArg( 0 ), func.getArg( 1 ) );
				b.CreateRetVoid( );
				return;
			}
			if( name == "is_null" ) {
				b.CreateRet( b.CreateIsNull( func.getArg( 0 ) ) );
				return;
			}
			if( name == "swap" ) {
				// Exchanges the bytes, so objects are moved, not copied
				auto const t = f.params[0]->checked_type;
				auto *st = state.llvm_type( t );
				auto *a = state.storage.at( f.params[0].get( ) );
				auto *other = state.storage.at( f.params[1].get( ) );
				auto *va = b.CreateLoad( st, a );
				auto *vb = b.CreateLoad( st, other );
				b.CreateStore( vb, a );
				b.CreateStore( va, other );
				b.CreateRetVoid( );
				return;
			}
			if( name == "negate" ) {
				// fneg flips the sign of 0.0 and NaN too, which 0.0 - value does not
				auto const t = f.params[0]->checked_type;
				auto *place = state.storage.at( f.params[0].get( ) );
				auto *value = b.CreateLoad( state.llvm_type( t ), place );
				b.CreateStore( check::is_float( t ) ? b.CreateFNeg( value ) : b.CreateNeg( value ),
				               place );
				b.CreateRetVoid( );
				return;
			}
			bool const is_signed = check::is_signed_integer( f.params[0]->checked_type );
			auto const id =
			  name == "add_overflows"
			    ? ( is_signed ? llvm::Intrinsic::sadd_with_overflow
			                  : llvm::Intrinsic::uadd_with_overflow )
			  : name == "sub_overflows"
			    ? ( is_signed ? llvm::Intrinsic::ssub_with_overflow
			                  : llvm::Intrinsic::usub_with_overflow )
			    : ( is_signed ? llvm::Intrinsic::smul_with_overflow
			                  : llvm::Intrinsic::umul_with_overflow );
			auto *result = b.CreateIntrinsic(
			  id, { func.getArg( 0 )->getType( ) }, { func.getArg( 0 ), func.getArg( 1 ) } );
			b.CreateRet( b.CreateExtractValue( result, 1 ) );
		}

		/// The body of a DECLAREd LIB function: a call of the C function with the
		/// parameters converted to what C expects
		void generate_foreign( compile::generate_code_state &state,
		                       ASTNodeStatementFunctionUser const &f ) {
			auto &b = state.builder;
			// C passes integers narrower than an int extended to one
			auto extend = [&]( check::TypePtr t ) {
				auto const info = check::get_type_info( t );
				switch( info.kind ) {
				case check::TypeKind::SignedInteger:
					return info.bits >= 32U ? llvm::Attribute::None : llvm::Attribute::SExt;
				case check::TypeKind::Boolean:
				case check::TypeKind::UnsignedInteger:
				case check::TypeKind::Byte:
				case check::TypeKind::Char8:
					return info.bits >= 32U ? llvm::Attribute::None : llvm::Attribute::ZExt;
				case check::TypeKind::Float:
				case check::TypeKind::CodePoint:
				case check::TypeKind::Handle:
				case check::TypeKind::Array:
				case check::TypeKind::Class:
				case check::TypeKind::Any:
					return llvm::Attribute::None;
				}
				return llvm::Attribute::None;
			};
			auto types = std::vector<llvm::Type *>( );
			auto values = std::vector<llvm::Value *>( );
			auto extensions = std::vector<llvm::Attribute::AttrKind>( );
			for( auto const &p : f.params ) {
				auto const t = p->checked_type;
				auto *place = state.storage.at( p.get( ) );
				auto extension = llvm::Attribute::None;
				if( p->is_c_string ) {
					// The String's own units.  A U+0000 in them would end the text early
					auto *units = state.member_address( place, state.prog->string_units );
					auto *text = state.terminated_data( units );
					auto *i64 = llvm::Type::getInt64Ty( state.ctx );
					auto strlen_fn = state.module->getOrInsertFunction(
					  "strlen", llvm::FunctionType::get( i64, { text->getType( ) }, false ) );
					state.trap_if( b.CreateICmpNE( b.CreateCall( strlen_fn, { text } ),
					                               state.array_size( units ) ),
					               "cstring.zero" );
					values.push_back( text );
				} else if( check::is_array( t ) ) {
					// A pointer to the first element
					if( p->is_mutable ) {
						state.own_elements( t, place );
					}
					values.push_back( state.is_terminated( t ) ? state.terminated_data( place )
					                                           : state.array_data( place ) );
				} else if( p->is_mutable or check::is_class( t ) ) {
					// A class is passed as a pointer to it: const T * when read-only
					values.push_back( place );
				} else {
					values.push_back( b.CreateLoad( state.llvm_type( t ), place ) );
					extension = extend( t );
				}
				types.push_back( values.back( )->getType( ) );
				extensions.push_back( extension );
			}
			auto const result_t = f.checked_result_type;
			bool const array_result = result_t and check::is_array( result_t );
			// For an array, C gives a pointer to its elements
			auto *result_type = array_result ? llvm::PointerType::getUnqual( state.ctx )
			                    : result_t   ? state.llvm_type( result_t )
			                                 : llvm::Type::getVoidTy( state.ctx );
			auto callee = state.module->getOrInsertFunction(
			  f.foreign_name, llvm::FunctionType::get( result_type, types, false ) );
			state.foreign_libraries[f.foreign_name] = f.foreign_library;
			auto *result = b.CreateCall( callee, values );
			for( std::size_t n = 0; n < extensions.size( ); ++n ) {
				if( extensions[n] != llvm::Attribute::None ) {
					result->addParamAttr( static_cast<unsigned>( n ), extensions[n] );
				}
			}
			if( result_t and extend( result_t ) != llvm::Attribute::None ) {
				result->addRetAttr( extend( result_t ) );
			}
			for( auto const &p : f.params ) {
				if( p->is_mutable and check::is_array( p->checked_type ) ) {
					// C could have written over the terminating 0
					state.terminate( p->checked_type, state.storage.at( p.get( ) ) );
				}
			}
			if( array_result ) {
				// The elements are copied, so nothing is left pointing into C memory,
				// then C's array is given to the FREE function
				auto const *length = f.foreign_result_length;
				auto const length_t = length->checked_type;
				auto *count = b.CreateLoad( state.llvm_type( length_t ), state.storage.at( length ) );
				state.fill_from_c( result_t, state.current_sret, result,
				                   check::is_signed_integer( length_t )
				                     ? b.CreateSExtOrTrunc( count, b.getInt64Ty( ) )
				                     : b.CreateZExtOrTrunc( count, b.getInt64Ty( ) ) );
				if( auto const *freer =
				      dynamic_cast<ASTNodeStatementFunctionUser const *>( f.foreign_free );
				    freer ) {
					auto *fn = b.GetInsertBlock( )->getParent( );
					auto *give = llvm::BasicBlock::Create( state.ctx, "free", fn );
					auto *done = llvm::BasicBlock::Create( state.ctx, "freed", fn );
					b.CreateCondBr( b.CreateIsNull( result ), done, give );
					b.SetInsertPoint( give );
					b.CreateCall( state.functions.at( freer ), { result } );
					b.CreateBr( done );
					b.SetInsertPoint( done );
				}
				b.CreateRetVoid( );
			} else if( result_t ) {
				b.CreateRet( result );
			} else {
				b.CreateRetVoid( );
			}
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		// Generic functions have no code of their own; their typed instances do
		daw_fail_if( is_generic( ), "Unexpected generic function" );
		auto *func = state.functions.at( this );
		auto &b = state.builder;
		auto *entry = llvm::BasicBlock::Create( state.ctx, "entry", func );
		b.SetInsertPoint( entry );
		state.current_function = this;
		state.debug_begin_function( *this, func );

		unsigned next_arg = 0;
		state.current_sret = nullptr;
		state.current_me = nullptr;
		if( checked_result_type and check::is_object( checked_result_type ) ) {
			state.current_sret = func->getArg( next_arg++ );
			state.current_sret->setName( "result" );
		}
		if( owner ) {
			// self's declaration is the function itself
			state.current_me = func->getArg( next_arg++ );
			state.current_me->setName( "self" );
			state.storage[this] = state.current_me;
			// Shown as the object, which self points to
			state.debug_variable( *this, "self", state.prog->classes.at(
			                                       state.prog->types.find( owner->name, 0 ) ).type,
			                      state.current_me, next_arg );
		}
		state.scopes.clear( );
		state.temporaries.clear( );
		state.push_scope( );

		// Parameters are stored in locals, so that a function can change its
		// copy.  String, array and class parameters are passed as read-only
		// pointers, except those the function owns, which the caller gives it its
		// own copy of
		for( std::size_t n = 0; n < params.size( ); ++n ) {
			auto const &param = *params[n];
			auto *arg = func->getArg( next_arg++ );
			arg->setName( param.name );
			if( check::is_object( param.checked_type ) and param.is_owned ) {
				// The caller gave it its own object, which it destroys
				state.storage[&param] = arg;
				state.debug_variable( param, param.name, param.checked_type, arg, next_arg );
				state.make_drop_flag( &param, param.checked_type );
				state.add_cleanup( arg, param.checked_type, &param );
				continue;
			}
			if( param.is_mutable or check::passed_by_pointer( param.checked_type ) ) {
				// The argument's storage is used directly
				state.storage[&param] = arg;
				state.debug_variable( param, param.name, param.checked_type, arg, next_arg );
				continue;
			}
			auto *slot =
			  state.create_local( state.llvm_type( param.checked_type ), param.name );
			b.CreateStore( arg, slot );
			state.storage[&param] = slot;
			state.debug_variable( param, param.name, param.checked_type, slot, next_arg );
		}
		state.try_targets.clear( );
		state.error_slot = nullptr;
		if( state.can_throw( *this ) ) {
			// Where it puts an error, which is empty when it is called
			state.error_slot = func->getArg( next_arg++ );
			state.error_slot->setName( "error" );
		}

		state.debug_line( line );
		if( not intrinsic.empty( ) ) {
			generate_intrinsic( state, *this, *func );
			state.current_function = nullptr;
			state.debug_end_function( );
			return nullptr;
		}

		if( not foreign_name.empty( ) ) {
			generate_foreign( state, *this );
			state.current_function = nullptr;
			state.debug_end_function( );
			return nullptr;
		}

		// The objects the function's block destroys when it ends are destroyed
		// at its ENDFUNCTION
		state.debug_line( end_line );
		(void)body->generate_code( state );

		if( not state.block_terminated( ) ) {
			auto *last = b.GetInsertBlock( );
			if( not checked_result_type ) {
				state.emit_cleanups( 0 );
				b.CreateRetVoid( );
			} else if( last != entry and llvm::pred_empty( last ) ) {
				b.CreateUnreachable( );
			} else {
				impl::do_error( "FUNCTION " + name +
				                " can reach its end without a RETURN" );
			}
		}
		state.scopes.clear( );
		state.current_function = nullptr;
		state.current_me = nullptr;
		state.current_sret = nullptr;
		state.debug_end_function( );
		return nullptr;
	}
} // namespace daw::basically::ast
