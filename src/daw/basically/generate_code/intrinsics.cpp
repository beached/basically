// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_class.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/CFG.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/InlineAsm.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/IntrinsicsAArch64.h>
#include <llvm/IR/IntrinsicsWebAssembly.h>
#include <llvm/IR/IntrinsicsX86.h>
#include <llvm/TargetParser/Triple.h>

#include <algorithm>
#include <format>
#include <optional>
#include <utility>
#include <vector>

#include <string_view>

namespace daw::basically::ast {
	namespace {
		/// The units of a Char8[] from offset on, after checking that offset is
		/// one of its elements
		[[nodiscard]] llvm::Value *units_from( compile::generate_code_state &state,
		                                       llvm::Value *units,
		                                       llvm::Value *offset ) {
			auto &b = state.builder;
			state.trap_if( b.CreateICmpUGE(
			                 offset, state.array_size( state.text_type( ), units ) ),
			               "utf8.offset" );
			return b.CreateGEP( llvm::Type::getInt8Ty( state.ctx ),
			                    state.terminated_data( units ),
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
			auto place = [&]( std::size_t n ) {
				return state.storage.at( f.params[n].get( ) );
			};
			auto value = [&]( std::size_t n ) {
				return b.CreateLoad( state.llvm_type( f.params[n]->checked_type ),
				                     place( n ) );
			};
			if( name == "utf8proc_iterate" ) {
				auto *units = place( 0 );
				auto *offset = value( 1 );
				auto *from = units_from( state, units, offset );
				auto *remaining =
				  b.CreateSub( state.array_size( state.text_type( ), units ), offset );
				auto *decoded = state.create_local( i32, "decoded" );
				auto iterate = state.module->getOrInsertFunction(
				  "utf8proc_iterate",
				  llvm::FunctionType::get( i64, { ptr, i64, ptr }, false ) );
				auto *count = b.CreateCall( iterate, { from, remaining, decoded } );
				// The code point is only stored when the units are valid
				auto *valid =
				  b.CreateICmpSGT( count, llvm::ConstantInt::get( i64, 0 ) );
				b.CreateStore( b.CreateSelect( valid,
				                               b.CreateLoad( i32, decoded ),
				                               b.CreateLoad( i32, place( 2 ) ) ),
				               place( 2 ) );
				b.CreateRet( count );
				return true;
			}
			if( name == "utf8proc_grapheme_break_stateful" ) {
				auto *type = llvm::FunctionType::get( i1, { i32, i32, ptr }, false );
				auto grapheme_break = state.module->getOrInsertFunction(
				  "utf8proc_grapheme_break_stateful", type );
				if( auto *callee =
				      llvm::dyn_cast<llvm::Function>( grapheme_break.getCallee( ) ) ) {
					// A C bool is returned zero extended
					callee->addRetAttr( llvm::Attribute::ZExt );
				}
				auto *call = b.CreateCall( grapheme_break,
				                           { value( 0 ), value( 1 ), place( 2 ) } );
				call->addRetAttr( llvm::Attribute::ZExt );
				b.CreateRet( call );
				return true;
			}
			if( name == "utf8proc_NFC" ) {
				auto *units = place( 0 );
				auto *result = state.current_sret;
				auto *size = state.array_size( state.text_type( ), units );
				auto *func = b.GetInsertBlock( )->getParent( );
				auto *empty = llvm::BasicBlock::Create( ctx, "nfc.empty", func );
				auto *map = llvm::BasicBlock::Create( ctx, "nfc.map", func );
				b.CreateCondBr(
				  b.CreateICmpEQ( size, llvm::ConstantInt::get( i64, 0 ) ),
				  empty,
				  map );
				b.SetInsertPoint( empty );
				auto *zero = llvm::ConstantInt::get( i64, 0 );
				state.store_array(
				  result, llvm::ConstantPointerNull::get( ptr ), zero, zero );
				b.CreateRetVoid( );
				b.SetInsertPoint( map );
				// utf8proc_map allocates the result with malloc and adds a
				// terminating 0, as arrays do
				auto *mapped = state.create_local( ptr, "mapped" );
				auto map_function = state.module->getOrInsertFunction(
				  "utf8proc_map",
				  llvm::FunctionType::get( i64, { ptr, i64, ptr, i32 }, false ) );
				constexpr unsigned stable = 1U << 1U;
				constexpr unsigned compose = 1U << 3U;
				auto *count =
				  b.CreateCall( map_function,
				                { state.terminated_data( units ),
				                  size,
				                  mapped,
				                  llvm::ConstantInt::get( i32, stable | compose ) } );
				state.trap_if( b.CreateICmpSLT( count, zero ), "utf8.invalid" );
				state.store_array( result, b.CreateLoad( ptr, mapped ), count, count );
				b.CreateRetVoid( );
				return true;
			}
			if( name == "utf8proc_encode_char" ) {
				// A code point has at most 4 units
				auto *units = place( 1 );
				auto *size = state.array_size( state.text_type( ), units );
				state.ensure_object_functions_declared( f.params[1]->checked_type );
				b.CreateCall( state.reserve_functions.at( f.params[1]->checked_type ),
				              { units,
				                b.CreateAdd( size, llvm::ConstantInt::get( i64, 4 ) ),
				                state.first_capacity( f.params[1]->checked_type ) } );
				auto *end = b.CreateGEP(
				  llvm::Type::getInt8Ty( ctx ), state.terminated_data( units ), size );
				auto encode = state.module->getOrInsertFunction(
				  "utf8proc_encode_char",
				  llvm::FunctionType::get( i64, { i32, ptr }, false ) );
				auto *count = b.CreateCall( encode, { value( 0 ), end } );
				state.set_array_size(
				  f.params[1]->checked_type, units, b.CreateAdd( size, count ) );
				b.CreateRetVoid( );
				return true;
			}
			return false;
		}

		/// Writes the units of a Char8[] from offset on, and a new line, with one
		/// call of writev, so that they do not have to be put together first
		/// Writes all of the units, and for write_line a new line after them.  One
		/// write can take only some, so it is called until everything is written,
		/// giving true, or one writes nothing or fails, giving false
		void generate_write_line( compile::generate_code_state &state,
		                          ASTNodeStatementFunction const &f,
		                          bool new_line ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto *func = b.GetInsertBlock( )->getParent( );
			// The loop is not copied into every function that prints
			func->addFnAttr( llvm::Attribute::NoInline );
			auto *file = b.CreateLoad( i32, state.storage.at( f.params[0].get( ) ) );
			auto *units = state.storage.at( f.params[1].get( ) );
			auto *size = state.array_size( state.text_type( ), units );
			auto *data = state.terminated_data( units );
			// write and writev only read the program's memory.  Without knowing that,
			// LLVM has to expect the text to have changed, and with it whether a
			// String owns memory to free.  They also set errno, which is left out:
			// LLVM would expect a String to be errno.  Reading errno is safe, as it
			// starts with a call of __errno_location, which LLVM knows nothing about
			auto only_reads = [&]( llvm::CallInst *call ) {
				call->setMemoryEffects( llvm::MemoryEffects::readOnly( ) |
				                        llvm::MemoryEffects::inaccessibleMemOnly( ) );
				call->setDoesNotThrow( );
				return call;
			};
			auto *part = llvm::StructType::get( ctx, { ptr, i64 } );
			auto *parts_type = llvm::ArrayType::get( part, 2 );
			llvm::Value *parts = nullptr;
			auto store_part =
			  [&]( unsigned n, llvm::Value *from, llvm::Value *count ) {
				  auto *p = b.CreateConstInBoundsGEP2_32( parts_type, parts, 0, n );
				  b.CreateStore( from, b.CreateStructGEP( part, p, 0 ) );
				  b.CreateStore( count, b.CreateStructGEP( part, p, 1 ) );
			  };
			if( new_line ) {
				parts = state.create_local( parts_type, "parts" );
				store_part( 1,
				            b.CreateGlobalString( "\n", "newline" ),
				            llvm::ConstantInt::get( i64, 1 ) );
			}
			auto *zero = llvm::ConstantInt::get( i64, 0 );
			auto *start = b.GetInsertBlock( );
			auto *write_some = llvm::BasicBlock::Create( ctx, "write.some", func );
			auto *wrote = llvm::BasicBlock::Create( ctx, "write.wrote", func );
			auto *done = llvm::BasicBlock::Create( ctx, "write.done", func );
			auto *failed = llvm::BasicBlock::Create( ctx, "write.failed", func );
			// The new line is one more unit, so an offset of size still writes it
			auto const is_more = [&]( llvm::Value *at ) {
				return new_line ? b.CreateICmpSLE( at, size )
				                : b.CreateICmpSLT( at, size );
			};
			b.CreateCondBr( is_more( zero ), write_some, done );

			b.SetInsertPoint( write_some );
			auto *offset = b.CreatePHI( i64, 2, "offset" );
			offset->addIncoming( zero, start );
			auto *from = b.CreateGEP( llvm::Type::getInt8Ty( ctx ), data, offset );
			auto *left = b.CreateSub( size, offset );
			llvm::Value *written = nullptr;
			if( new_line ) {
				store_part( 0, from, left );
				auto writev = state.module->getOrInsertFunction(
				  "writev", llvm::FunctionType::get( i64, { i32, ptr, i32 }, false ) );
				written = only_reads( b.CreateCall(
				  writev, { file, parts, llvm::ConstantInt::get( i32, 2 ) } ) );
			} else {
				auto write = state.module->getOrInsertFunction(
				  "write", llvm::FunctionType::get( i64, { i32, ptr, i64 }, false ) );
				written = only_reads( b.CreateCall( write, { file, from, left } ) );
			}
			b.CreateCondBr(
			  b.CreateICmpSLT( written, llvm::ConstantInt::get( i64, 1 ) ),
			  failed,
			  wrote );

			b.SetInsertPoint( wrote );
			auto *after = b.CreateAdd( offset, written );
			offset->addIncoming( after, wrote );
			auto *back = b.CreateCondBr( is_more( after ), write_some, done );
			// Each write takes at least one unit, so the warning for a program that
			// always stops can see past this
			state.mark_finite_loop( back );

			b.SetInsertPoint( done );
			b.CreateRet( b.getTrue( ) );
			b.SetInsertPoint( failed );
			b.CreateRet( b.getFalse( ) );
		}

		/// A system call: the number and six arguments go in the registers the
		struct arithmetic_intrinsic_info {
			compile::ArithmeticOp op;
			compile::OnOverflow mode;
		};

		/// add_wrapped, div_saturated, and so on, or empty for any other intrinsic
		[[nodiscard]] std::optional<arithmetic_intrinsic_info>
		arithmetic_intrinsic( std::string_view name ) {
			using compile::ArithmeticOp;
			using compile::OnOverflow;
			constexpr std::pair<std::string_view, ArithmeticOp> ops[] = {
			  { "add_", ArithmeticOp::Add },
			  { "sub_", ArithmeticOp::Subtract },
			  { "mul_", ArithmeticOp::Multiply },
			  { "div_", ArithmeticOp::Divide },
			  { "rem_", ArithmeticOp::Remainder } };
			constexpr std::pair<std::string_view, OnOverflow> modes[] = {
			  { "checked", OnOverflow::Trap },
			  { "wrapped", OnOverflow::Wrap },
			  { "saturated", OnOverflow::Saturate } };
			for( auto const &[prefix, op] : ops ) {
				if( not name.starts_with( prefix ) ) {
					continue;
				}
				for( auto const &[suffix, mode] : modes ) {
					if( name.substr( prefix.size( ) ) == suffix ) {
						return arithmetic_intrinsic_info{ op, mode };
					}
				}
			}
			return std::nullopt;
		}

		/// std.simd.swizzle: lane i is table[indices[i]] when indices[i] < lanes,
		/// else 0
		[[nodiscard]] llvm::Value *
		swizzle_bytes( compile::generate_code_state &state, llvm::Value *table,
		               llvm::Value *indices ) {
			auto &b = state.builder;
			auto *vec_ty = llvm::cast<llvm::FixedVectorType>( table->getType( ) );
			unsigned const lanes = vec_ty->getNumElements( );
			auto const arch =
			  llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
			bool const is_x86 =
			  arch == llvm::Triple::x86_64 or arch == llvm::Triple::x86;
			if( lanes == 16U ) {
				if( is_x86 and state.has_ssse3 ) {
					// pshufb zeroes when bit 7 is set; map any index >= 16 to >= 128
					auto *oob =
					  b.CreateICmpUGE( indices, llvm::ConstantInt::get( vec_ty, 16 ) );
					auto *mask = b.CreateOr( indices, b.CreateSExt( oob, vec_ty ) );
					return b.CreateIntrinsic(
					  llvm::Intrinsic::x86_ssse3_pshuf_b_128, { }, { table, mask } );
				}
				if( arch == llvm::Triple::aarch64 ) {
					return b.CreateIntrinsic( llvm::Intrinsic::aarch64_neon_tbl1,
					                          { vec_ty },
					                          { table, indices } );
				}
				if( ( arch == llvm::Triple::wasm32 or arch == llvm::Triple::wasm64 ) and
				    state.has_simd128 ) {
					return b.CreateIntrinsic(
					  llvm::Intrinsic::wasm_swizzle, { }, { table, indices } );
				}
			}
			if( lanes == 32U ) {
				if( is_x86 and state.has_avx2 ) {
					auto broadcast16 = [&]( int base ) {
						int mask_arr[32];
						for( int i = 0; i < 32; ++i ) {
							mask_arr[i] = base + ( i & 15 );
						}
						return b.CreateShuffleVector( table, mask_arr );
					};
					auto *sixteen = llvm::ConstantInt::get( vec_ty, 16 );
					auto *lo_mask = b.CreateOr(
					  indices,
					  b.CreateSExt( b.CreateICmpUGE( indices, sixteen ), vec_ty ) );
					auto *lo_res = b.CreateIntrinsic( llvm::Intrinsic::x86_avx2_pshuf_b,
					                                  { },
					                                  { broadcast16( 0 ), lo_mask } );
					auto *hi_idx = b.CreateSub( indices, sixteen );
					auto *hi_mask = b.CreateOr(
					  hi_idx,
					  b.CreateSExt( b.CreateICmpUGE( hi_idx, sixteen ), vec_ty ) );
					auto *hi_res = b.CreateIntrinsic( llvm::Intrinsic::x86_avx2_pshuf_b,
					                                  { },
					                                  { broadcast16( 16 ), hi_mask } );
					return b.CreateOr( lo_res, hi_res );
				}
				if( arch == llvm::Triple::aarch64 ) {
					int m0[16], m1[16], cat[32];
					for( int i = 0; i < 16; ++i ) {
						m0[i] = i;
						m1[i] = 16 + i;
						cat[i] = i;
						cat[16 + i] = 16 + i;
					}
					auto *v16 = llvm::FixedVectorType::get( b.getInt8Ty( ), 16 );
					auto *t0 = b.CreateShuffleVector( table, m0 );
					auto *t1 = b.CreateShuffleVector( table, m1 );
					auto *i0 = b.CreateShuffleVector( indices, m0 );
					auto *i1 = b.CreateShuffleVector( indices, m1 );
					auto *r0 = b.CreateIntrinsic(
					  llvm::Intrinsic::aarch64_neon_tbl2, { v16 }, { t0, t1, i0 } );
					auto *r1 = b.CreateIntrinsic(
					  llvm::Intrinsic::aarch64_neon_tbl2, { v16 }, { t0, t1, i1 } );
					return b.CreateShuffleVector( r0, r1, cat );
				}
			}
			if( lanes == 64U ) {
				if( is_x86 and state.has_avx512bw ) {
					auto broadcast16 = [&]( int base ) {
						int mask_arr[64];
						for( int i = 0; i < 64; ++i ) {
							mask_arr[i] = base + ( i & 15 );
						}
						return b.CreateShuffleVector( table, mask_arr );
					};
					auto *sixteen = llvm::ConstantInt::get( vec_ty, 16 );
					llvm::Value *acc = nullptr;
					for( int q = 0; q < 4; ++q ) {
						auto *shifted =
						  q == 0 ? indices
						         : b.CreateSub(
						             indices,
						             llvm::ConstantInt::get(
						               vec_ty, static_cast<std::uint64_t>( q * 16 ) ) );
						auto *mask = b.CreateOr(
						  shifted,
						  b.CreateSExt( b.CreateICmpUGE( shifted, sixteen ), vec_ty ) );
						auto *part =
						  b.CreateIntrinsic( llvm::Intrinsic::x86_avx512_pshuf_b_512,
						                     { },
						                     { broadcast16( q * 16 ), mask } );
						acc = acc ? b.CreateOr( acc, part ) : part;
					}
					return acc;
				}
				if( arch == llvm::Triple::aarch64 ) {
					auto slice16 = [&]( llvm::Value *v, int base ) {
						int m[16];
						for( int i = 0; i < 16; ++i ) {
							m[i] = base + i;
						}
						return b.CreateShuffleVector( v, m );
					};
					auto *v16 = llvm::FixedVectorType::get( b.getInt8Ty( ), 16 );
					auto *t0 = slice16( table, 0 );
					auto *t1 = slice16( table, 16 );
					auto *t2 = slice16( table, 32 );
					auto *t3 = slice16( table, 48 );
					llvm::Value *r[4];
					for( int q = 0; q < 4; ++q ) {
						r[q] = b.CreateIntrinsic(
						  llvm::Intrinsic::aarch64_neon_tbl4,
						  { v16 },
						  { t0, t1, t2, t3, slice16( indices, q * 16 ) } );
					}
					int cat32[32], cat64[64];
					for( int i = 0; i < 32; ++i ) {
						cat32[i] = i;
					}
					for( int i = 0; i < 64; ++i ) {
						cat64[i] = i;
					}
					auto *lo = b.CreateShuffleVector( r[0], r[1], cat32 );
					auto *hi = b.CreateShuffleVector( r[2], r[3], cat32 );
					return b.CreateShuffleVector( lo, hi, cat64 );
				}
			}
			// Portable fallback for any target or width
			auto *i8 = b.getInt8Ty( );
			auto *zero_i8 = llvm::ConstantInt::get( i8, 0 );
			auto *limit = llvm::ConstantInt::get( i8, lanes );
			auto *arr_ty = llvm::ArrayType::get( i8, lanes );
			auto *slot = state.create_local( arr_ty, "swizzle.table" );
			b.CreateAlignedStore( table, slot, llvm::Align( 1 ) );
			llvm::Value *result = llvm::PoisonValue::get( vec_ty );
			for( unsigned i = 0; i < lanes; ++i ) {
				auto *idx = b.CreateExtractElement( indices, i );
				auto *in_range = b.CreateICmpULT( idx, limit );
				auto *clamped = b.CreateSelect( in_range, idx, zero_i8 );
				auto *ptr = b.CreateInBoundsGEP(
				  arr_ty,
				  slot,
				  { b.getInt32( 0 ), b.CreateZExt( clamped, b.getInt32Ty( ) ) } );
				auto *val =
				  b.CreateSelect( in_range, b.CreateLoad( i8, ptr ), zero_i8 );
				result = b.CreateInsertElement( result, val, i );
			}
			return result;
		}

		/// std.simd.lookup16: lane i is table16[indices[i] & 0x0F], for 16, 32 or
		/// 64 lanes
		[[nodiscard]] llvm::Value *
		lookup16_bytes( compile::generate_code_state &state, llvm::Value *table16,
		                llvm::Value *indices ) {
			auto &b = state.builder;
			auto *idx_ty = llvm::cast<llvm::FixedVectorType>( indices->getType( ) );
			unsigned const lanes = idx_ty->getNumElements( );
			auto *masked =
			  b.CreateAnd( indices, llvm::ConstantInt::get( idx_ty, 0x0F ) );
			auto const arch =
			  llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
			bool const is_x86 =
			  arch == llvm::Triple::x86_64 or arch == llvm::Triple::x86;
			if( lanes == 16U ) {
				if( is_x86 and state.has_ssse3 ) {
					return b.CreateIntrinsic(
					  llvm::Intrinsic::x86_ssse3_pshuf_b_128, { }, { table16, masked } );
				}
				if( arch == llvm::Triple::aarch64 ) {
					return b.CreateIntrinsic( llvm::Intrinsic::aarch64_neon_tbl1,
					                          { idx_ty },
					                          { table16, masked } );
				}
				if( ( arch == llvm::Triple::wasm32 or arch == llvm::Triple::wasm64 ) and
				    state.has_simd128 ) {
					return b.CreateIntrinsic(
					  llvm::Intrinsic::wasm_swizzle, { }, { table16, masked } );
				}
			}
			if( lanes == 32U and is_x86 and state.has_avx2 ) {
				int rep[32];
				for( int i = 0; i < 32; ++i ) {
					rep[i] = i & 15;
				}
				auto *tbl32 = b.CreateShuffleVector( table16, rep );
				return b.CreateIntrinsic(
				  llvm::Intrinsic::x86_avx2_pshuf_b, { }, { tbl32, masked } );
			}
			if( lanes == 64U and is_x86 and state.has_avx512bw ) {
				int rep[64];
				for( int i = 0; i < 64; ++i ) {
					rep[i] = i & 15;
				}
				auto *tbl64 = b.CreateShuffleVector( table16, rep );
				return b.CreateIntrinsic(
				  llvm::Intrinsic::x86_avx512_pshuf_b_512, { }, { tbl64, masked } );
			}
			// Split into 16-byte chunks so NEON, SSE4.2/SSSE3, and Wasm all use 16B
			// hardware lookup
			if( lanes > 16U ) {
				auto slice16 = [&]( int base ) {
					int m[16];
					for( int i = 0; i < 16; ++i ) {
						m[i] = base + i;
					}
					return b.CreateShuffleVector( masked, m );
				};
				unsigned const chunks = lanes / 16U;
				llvm::Value *parts[4];
				for( unsigned q = 0; q < chunks; ++q ) {
					parts[q] = lookup16_bytes(
					  state, table16, slice16( static_cast<int>( q * 16U ) ) );
				}
				int cat32[32];
				for( int i = 0; i < 32; ++i ) {
					cat32[i] = i;
				}
				auto *lo = b.CreateShuffleVector( parts[0], parts[1], cat32 );
				if( chunks == 2U ) {
					return lo;
				}
				auto *hi = b.CreateShuffleVector( parts[2], parts[3], cat32 );
				int cat64[64];
				for( int i = 0; i < 64; ++i ) {
					cat64[i] = i;
				}
				return b.CreateShuffleVector( lo, hi, cat64 );
			}
			// Portable 16-byte fallback
			auto *i8 = b.getInt8Ty( );
			auto *arr_ty = llvm::ArrayType::get( i8, 16 );
			auto *slot = state.create_local( arr_ty, "lookup16.table" );
			b.CreateAlignedStore( table16, slot, llvm::Align( 1 ) );
			llvm::Value *result = llvm::PoisonValue::get( idx_ty );
			for( unsigned i = 0; i < 16U; ++i ) {
				auto *idx = b.CreateExtractElement( masked, i );
				auto *ptr = b.CreateInBoundsGEP(
				  arr_ty,
				  slot,
				  { b.getInt32( 0 ), b.CreateZExt( idx, b.getInt32Ty( ) ) } );
				result = b.CreateInsertElement( result, b.CreateLoad( i8, ptr ), i );
			}
			return result;
		}

		/// std.math.reciprocal_sqrt_estimate of a Float32 or a vector of them
		[[nodiscard]] llvm::Value *
		reciprocal_sqrt_estimate( compile::generate_code_state &state,
		                          llvm::Value *value ) {
			auto &b = state.builder;
			auto const arch =
			  llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
			bool const is_x86 = arch == llvm::Triple::x86_64;
			if( not is_x86 and arch != llvm::Triple::aarch64 ) {
				auto *root = b.CreateIntrinsic(
				  llvm::Intrinsic::sqrt, { value->getType( ) }, { value } );
				return b.CreateFDiv( llvm::ConstantFP::get( value->getType( ), 1.0 ),
				                     root );
			}
			auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( value->getType( ) );
			unsigned const lanes = vector ? vector->getNumElements( ) : 1U;
			// The instruction works on this many lanes
			unsigned const width = is_x86 and state.has_avx and lanes >= 8U ? 8U : 4U;
			auto *part_type = llvm::FixedVectorType::get( b.getFloatTy( ), width );
			auto estimate = [&]( llvm::Value *part ) -> llvm::Value * {
				if( not is_x86 ) {
					return b.CreateIntrinsic(
					  llvm::Intrinsic::aarch64_neon_frsqrte, { part_type }, { part } );
				}
				auto const id = width == 8U ? llvm::Intrinsic::x86_avx_rsqrt_ps_256
				                            : llvm::Intrinsic::x86_sse_rsqrt_ps;
				return b.CreateIntrinsic( id, { }, { part } );
			};
			if( lanes == width ) {
				return estimate( value );
			}
			if( lanes < width ) {
				// The other lanes are 1.0, and are not used
				llvm::Value *part = llvm::ConstantFP::get( part_type, 1.0 );
				for( unsigned n = 0; n < lanes; ++n ) {
					auto *lane = vector ? b.CreateExtractElement( value, n ) : value;
					part = b.CreateInsertElement( part, lane, n );
				}
				part = estimate( part );
				if( not vector ) {
					return b.CreateExtractElement( part, std::uint64_t{ 0 } );
				}
				llvm::Value *result = llvm::PoisonValue::get( vector );
				for( unsigned n = 0; n < lanes; ++n ) {
					result = b.CreateInsertElement(
					  result, b.CreateExtractElement( part, n ), n );
				}
				return result;
			}
			// A wider vector is done width lanes at a time
			llvm::Value *result = llvm::PoisonValue::get( vector );
			for( unsigned first = 0; first < lanes; first += width ) {
				auto mask = llvm::SmallVector<int, 8>( );
				for( unsigned n = 0; n < width; ++n ) {
					mask.push_back( static_cast<int>( first + n ) );
				}
				auto *part = estimate( b.CreateShuffleVector( value, mask ) );
				for( unsigned n = 0; n < width; ++n ) {
					result = b.CreateInsertElement(
					  result, b.CreateExtractElement( part, n ), first + n );
				}
			}
			return result;
		}

		/// The math and vector intrinsics, on numbers or on each lane of vectors.
		/// Returns false for any other intrinsic
		[[nodiscard]] bool generate_math( compile::generate_code_state &state,
		                                  ASTNodeStatementFunction const &f,
		                                  llvm::Function &func ) {
			auto &b = state.builder;
			auto const &name = f.intrinsic;
			auto const t = f.params.empty( ) ? nullptr : f.params[0]->checked_type;
			auto arg = [&]( unsigned n ) -> llvm::Value * {
				return func.getArg( n );
			};
			auto give = [&]( llvm::Value *v ) {
				b.CreateRet( v );
				return true;
			};
			auto intrinsic =
			  [&]( llvm::Intrinsic::ID id, std::vector<llvm::Value *> args ) {
				  return give( b.CreateIntrinsic( id, { args[0]->getType( ) }, args ) );
			  };
			bool const is_float = t and check::lane_is_float( t );
			bool const is_signed = t and check::lane_is_signed( t );
			if( name == "lanes" ) {
				return give( b.getInt64( check::get_type_info( t ).lanes ) );
			}
			if( name == "reduce_add" or name == "reduce_mul" ) {
				auto *v = arg( 0 );
				if( not is_float ) {
					return give( name == "reduce_add" ? b.CreateAddReduce( v )
					                                  : b.CreateMulReduce( v ) );
				}
				auto *lane =
				  llvm::cast<llvm::FixedVectorType>( v->getType( ) )->getElementType( );
				auto *reduced =
				  name == "reduce_add"
				    ? b.CreateFAddReduce( llvm::ConstantFP::getNegativeZero( lane ), v )
				    : b.CreateFMulReduce( llvm::ConstantFP::get( lane, 1.0 ), v );
				// In whatever order suits the target
				llvm::cast<llvm::Instruction>( reduced )->setHasAllowReassoc( true );
				return give( reduced );
			}
			if( name == "reduce_min" or name == "reduce_max" ) {
				auto *v = arg( 0 );
				if( is_float ) {
					// NaN when any lane is NaN
					return give( name == "reduce_min" ? b.CreateFPMinimumReduce( v )
					                                  : b.CreateFPMaximumReduce( v ) );
				}
				return give( name == "reduce_min"
				               ? b.CreateIntMinReduce( v, is_signed )
				               : b.CreateIntMaxReduce( v, is_signed ) );
			}
			if( name == "min" or name == "max" ) {
				bool const is_min = name == "min";
				auto const id =
				  is_float
				    ? ( is_min ? llvm::Intrinsic::minimum : llvm::Intrinsic::maximum )
				  : is_signed
				    ? ( is_min ? llvm::Intrinsic::smin : llvm::Intrinsic::smax )
				    : ( is_min ? llvm::Intrinsic::umin : llvm::Intrinsic::umax );
				return intrinsic( id, { arg( 0 ), arg( 1 ) } );
			}
			if( auto const known = arithmetic_intrinsic( name ); known ) {
				return give( state.integer_arithmetic(
				  known->op, known->mode, t, arg( 0 ), arg( 1 ) ) );
			}
			if( name == "count_ones" ) {
				return give( b.CreateZExtOrTrunc(
				  b.CreateUnaryIntrinsic( llvm::Intrinsic::ctpop, arg( 0 ) ),
				  func.getReturnType( ) ) );
			}
			if( name == "count_leading_zeros" or name == "count_trailing_zeros" ) {
				// The width for a 0
				auto const id = name == "count_leading_zeros" ? llvm::Intrinsic::ctlz
				                                              : llvm::Intrinsic::cttz;
				return give( b.CreateZExtOrTrunc(
				  b.CreateBinaryIntrinsic( id, arg( 0 ), b.getFalse( ) ),
				  func.getReturnType( ) ) );
			}
			if( name == "reverse_bits" ) {
				return intrinsic( llvm::Intrinsic::bitreverse, { arg( 0 ) } );
			}
			if( name == "swap_bytes" ) {
				return arg( 0 )->getType( )->getScalarType( )->isIntegerTy( 8 )
				         ? give( arg( 0 ) )
				         : intrinsic( llvm::Intrinsic::bswap, { arg( 0 ) } );
			}
			if( name == "as_unsigned" or name == "as_signed" ) {
				return give( arg( 0 ) );
			}
			// How far to move the bits, of the value's type.  A vector's lanes can
			// each have their own
			auto count_for = [&]( llvm::Value *value ) {
				auto *type = value->getType( );
				auto *count = b.CreateSExtOrTrunc(
				  arg( 1 ),
				  arg( 1 )->getType( )->isVectorTy( ) ? type : type->getScalarType( ) );
				if( auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( type );
				    vector and not count->getType( )->isVectorTy( ) ) {
					return b.CreateVectorSplat( vector->getNumElements( ), count );
				}
				return count;
			};
			if( name == "rotate_left" or name == "rotate_right" ) {
				// A funnel shift takes the count modulo the width, a power of 2
				auto *count = count_for( arg( 0 ) );
				return intrinsic( name == "rotate_left" ? llvm::Intrinsic::fshl
				                                        : llvm::Intrinsic::fshr,
				                  { arg( 0 ), arg( 0 ), count } );
			}
			if( name == "shl_wrapped" or name == "shr_wrapped" ) {
				auto *type = arg( 0 )->getType( );
				auto *count = b.CreateAnd(
				  count_for( arg( 0 ) ),
				  llvm::ConstantInt::get( type, type->getScalarSizeInBits( ) - 1U ) );
				return give( name == "shl_wrapped" ? b.CreateShl( arg( 0 ), count )
				             : is_signed           ? b.CreateAShr( arg( 0 ), count )
				                                   : b.CreateLShr( arg( 0 ), count ) );
			}
			if( name == "keep_bits" ) {
				auto *type = state.llvm_type( f.params[1]->checked_type );
				auto *from = b.CreateLoad( state.llvm_type( t ),
				                           state.storage.at( f.params[0].get( ) ) );
				b.CreateStore( b.CreateIntCast( from, type, is_signed ),
				               state.storage.at( f.params[1].get( ) ) );
				b.CreateRetVoid( );
				return true;
			}
			if( name == "abs" ) {
				if( is_float ) {
					return intrinsic( llvm::Intrinsic::fabs, { arg( 0 ) } );
				}
				// The minimum value stays itself rather than being poison
				return intrinsic( llvm::Intrinsic::abs, { arg( 0 ), b.getFalse( ) } );
			}
			if( name == "reciprocal_sqrt_estimate" ) {
				return give( reciprocal_sqrt_estimate( state, arg( 0 ) ) );
			}
			if( name == "sqrt" ) {
				return intrinsic( llvm::Intrinsic::sqrt, { arg( 0 ) } );
			}
			if( name == "floor" ) {
				return intrinsic( llvm::Intrinsic::floor, { arg( 0 ) } );
			}
			if( name == "ceil" ) {
				return intrinsic( llvm::Intrinsic::ceil, { arg( 0 ) } );
			}
			if( name == "round" ) {
				return intrinsic( llvm::Intrinsic::round, { arg( 0 ) } );
			}
			if( name.starts_with( "algebraic_" ) ) {
				// The result can be regrouped with those of others, and fused with
				// them, such as a multiply and an add into one instruction
				auto flags = llvm::FastMathFlags( );
				flags.setAllowReassoc( );
				flags.setAllowContract( );
				auto const guard = llvm::IRBuilderBase::FastMathFlagGuard( b );
				if( name == "algebraic_divide" ) {
					// x / y can be x * ( 1 / y )
					flags.setAllowReciprocal( );
				}
				b.setFastMathFlags( flags );
				if( name == "algebraic_add" ) {
					return give( b.CreateFAdd( arg( 0 ), arg( 1 ) ) );
				}
				if( name == "algebraic_subtract" ) {
					return give( b.CreateFSub( arg( 0 ), arg( 1 ) ) );
				}
				if( name == "algebraic_multiply" ) {
					return give( b.CreateFMul( arg( 0 ), arg( 1 ) ) );
				}
				return give( b.CreateFDiv( arg( 0 ), arg( 1 ) ) );
			}
			if( name == "multiply_add" ) {
				return intrinsic( llvm::Intrinsic::fma,
				                  { arg( 0 ), arg( 1 ), arg( 2 ) } );
			}
			if( name == "select" ) {
				auto *sel = b.CreateSelect( arg( 0 ), arg( 1 ), arg( 2 ) );
				if( auto *inst = llvm::dyn_cast<llvm::Instruction>( sel );
				    inst and not sel->getType( )->isVectorTy( ) ) {
					inst->setMetadata( llvm::LLVMContext::MD_unpredictable,
					                   llvm::MDNode::get( state.ctx, { } ) );
				}
				return give( sel );
			}
			if( name == "any" ) {
				return give( b.CreateOrReduce( arg( 0 ) ) );
			}
			if( name == "all" ) {
				return give( b.CreateAndReduce( arg( 0 ) ) );
			}
			if( name == "bits" ) {
				auto *mask = arg( 0 );
				auto const lanes = llvm::cast<llvm::FixedVectorType>( mask->getType( ) )
				                     ->getNumElements( );
				if( state.module->getDataLayout( ).isBigEndian( ) ) {
					// Lane 0 would be the highest bit
					mask = b.CreateVectorReverse( mask );
				}
				return give( b.CreateZExt(
				  b.CreateBitCast( mask, b.getIntNTy( lanes ) ), b.getInt64Ty( ) ) );
			}
			if( name == "from_bits" ) {
				auto *mask_ty = llvm::cast<llvm::FixedVectorType>(
				  state.llvm_type( f.checked_result_type ) );
				auto const lanes = mask_ty->getNumElements( );
				auto *truncated = b.CreateTrunc( arg( 0 ), b.getIntNTy( lanes ) );
				llvm::Value *mask = b.CreateBitCast( truncated, mask_ty );
				if( state.module->getDataLayout( ).isBigEndian( ) ) {
					mask = b.CreateVectorReverse( mask );
				}
				return give( mask );
			}
			if( name == "pack_bits" ) {
				auto const arch =
				  llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
				if( f.params.size( ) == 4 and arch == llvm::Triple::aarch64 ) {
					// 4-way NEON vpaddq_u8 reduction: ~1/4 the instructions of 4 separate
					// bitmasks
					auto *v16i8 = llvm::FixedVectorType::get( b.getInt8Ty( ), 16 );
					llvm::Constant *w_elems[16] = { b.getInt8( 0x01 ),
					                                b.getInt8( 0x02 ),
					                                b.getInt8( 0x04 ),
					                                b.getInt8( 0x08 ),
					                                b.getInt8( 0x10 ),
					                                b.getInt8( 0x20 ),
					                                b.getInt8( 0x40 ),
					                                b.getInt8( 0x80 ),
					                                b.getInt8( 0x01 ),
					                                b.getInt8( 0x02 ),
					                                b.getInt8( 0x04 ),
					                                b.getInt8( 0x08 ),
					                                b.getInt8( 0x10 ),
					                                b.getInt8( 0x20 ),
					                                b.getInt8( 0x40 ),
					                                b.getInt8( 0x80 ) };
					auto *weights = llvm::ConstantVector::get( w_elems );
					auto masked_w = [&]( unsigned i ) {
						return b.CreateAnd( b.CreateSExt( arg( i ), v16i8 ), weights );
					};
					auto *s01 = b.CreateIntrinsic( llvm::Intrinsic::aarch64_neon_addp,
					                               { v16i8 },
					                               { masked_w( 0 ), masked_w( 1 ) } );
					auto *s23 = b.CreateIntrinsic( llvm::Intrinsic::aarch64_neon_addp,
					                               { v16i8 },
					                               { masked_w( 2 ), masked_w( 3 ) } );
					auto *s0123 = b.CreateIntrinsic(
					  llvm::Intrinsic::aarch64_neon_addp, { v16i8 }, { s01, s23 } );
					auto *final_v = b.CreateIntrinsic(
					  llvm::Intrinsic::aarch64_neon_addp, { v16i8 }, { s0123, s0123 } );
					auto *v2i64 = llvm::FixedVectorType::get( b.getInt64Ty( ), 2 );
					return give( b.CreateExtractElement(
					  b.CreateBitCast( final_v, v2i64 ), b.getInt32( 0 ) ) );
				}
				llvm::Value *combined = nullptr;
				int cat64[64];
				for( int i = 0; i < 64; ++i ) {
					cat64[i] = i;
				}
				if( f.params.size( ) == 2 ) {
					combined = b.CreateShuffleVector( arg( 0 ), arg( 1 ), cat64 );
				} else {
					int cat32[32];
					for( int i = 0; i < 32; ++i ) {
						cat32[i] = i;
					}
					auto *lo = b.CreateShuffleVector( arg( 0 ), arg( 1 ), cat32 );
					auto *hi = b.CreateShuffleVector( arg( 2 ), arg( 3 ), cat32 );
					combined = b.CreateShuffleVector( lo, hi, cat64 );
				}
				if( state.module->getDataLayout( ).isBigEndian( ) ) {
					combined = b.CreateVectorReverse( combined );
				}
				return give( b.CreateBitCast( combined, b.getInt64Ty( ) ) );
			}
			if( name == "is_zero" ) {
				auto *v = arg( 0 );
				auto *reduced = b.CreateOrReduce( v );
				return give( b.CreateICmpEQ(
				  reduced, llvm::ConstantInt::get( reduced->getType( ), 0 ) ) );
			}
			if( name == "swizzle" ) {
				return give( swizzle_bytes( state, arg( 0 ), arg( 1 ) ) );
			}
			if( name == "lookup16" ) {
				return give( lookup16_bytes( state, arg( 0 ), arg( 1 ) ) );
			}
			if( name == "mul_high" ) {
				auto *a = arg( 0 );
				auto *b_val = arg( 1 );
				auto *vec_ty = llvm::cast<llvm::FixedVectorType>( a->getType( ) );
				auto const lane_bits = vec_ty->getElementType( )->getIntegerBitWidth( );
				auto *wide_ty = llvm::FixedVectorType::get(
				  b.getIntNTy( lane_bits * 2U ), vec_ty->getNumElements( ) );
				auto *ea =
				  is_signed ? b.CreateSExt( a, wide_ty ) : b.CreateZExt( a, wide_ty );
				auto *eb = is_signed ? b.CreateSExt( b_val, wide_ty )
				                     : b.CreateZExt( b_val, wide_ty );
				auto *prod = b.CreateMul( ea, eb );
				auto *shifted =
				  b.CreateLShr( prod, llvm::ConstantInt::get( wide_ty, lane_bits ) );
				return give( b.CreateTrunc( shifted, vec_ty ) );
			}
			if( name == "mul_add_pairs" ) {
				auto *v = arg( 0 );
				auto *w = arg( 1 );
				auto *in_ty = llvm::cast<llvm::FixedVectorType>( v->getType( ) );
				auto const in_lanes = in_ty->getNumElements( );
				auto const arch =
				  llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
				bool const is_x86 =
				  arch == llvm::Triple::x86_64 or arch == llvm::Triple::x86;
				if( in_lanes == 16U ) {
					if( is_x86 and state.has_ssse3 ) {
						return give( b.CreateIntrinsic(
						  llvm::Intrinsic::x86_ssse3_pmadd_ub_sw_128, { }, { v, w } ) );
					}
					auto *w16 = llvm::FixedVectorType::get( b.getInt16Ty( ), 16 );
					auto *prod =
					  b.CreateMul( b.CreateZExt( v, w16 ), b.CreateZExt( w, w16 ) );
					int evens[8] = { 0, 2, 4, 6, 8, 10, 12, 14 };
					int odds[8] = { 1, 3, 5, 7, 9, 11, 13, 15 };
					return give( b.CreateAdd( b.CreateShuffleVector( prod, evens ),
					                          b.CreateShuffleVector( prod, odds ) ) );
				}
				// 8 x i16 -> 4 x i32
				if( arch == llvm::Triple::x86_64 ) {
					return give( b.CreateIntrinsic(
					  llvm::Intrinsic::x86_sse2_pmadd_wd, { }, { v, w } ) );
				}
				auto *w32 = llvm::FixedVectorType::get( b.getInt32Ty( ), 8 );
				auto *ext_v =
				  is_signed ? b.CreateSExt( v, w32 ) : b.CreateZExt( v, w32 );
				auto *ext_w =
				  is_signed ? b.CreateSExt( w, w32 ) : b.CreateZExt( w, w32 );
				auto *prod = b.CreateMul( ext_v, ext_w );
				int evens[4] = { 0, 2, 4, 6 };
				int odds[4] = { 1, 3, 5, 7 };
				return give( b.CreateAdd( b.CreateShuffleVector( prod, evens ),
				                          b.CreateShuffleVector( prod, odds ) ) );
			}
			if( name == "pack_saturated" ) {
				auto *a = arg( 0 );
				auto *b_val = arg( 1 );
				auto *in_ty = llvm::cast<llvm::FixedVectorType>( a->getType( ) );
				auto const in_lanes = in_ty->getNumElements( );
				auto const out_lanes = in_lanes * 2U;
				auto *out_ty = llvm::cast<llvm::FixedVectorType>(
				  state.llvm_type( f.checked_result_type ) );
				auto const out_bits = out_ty->getElementType( )->getIntegerBitWidth( );
				llvm::SmallVector<int, 16> cat;
				for( unsigned i = 0; i < out_lanes; ++i ) {
					cat.push_back( static_cast<int>( i ) );
				}
				auto *wide = b.CreateShuffleVector( a, b_val, cat );
				auto *wide_ty = wide->getType( );
				llvm::Value *clamped = nullptr;
				if( is_signed ) {
					auto const lo_bound = -( std::int64_t{ 1 } << ( out_bits - 1U ) );
					auto const hi_bound = ( std::int64_t{ 1 } << ( out_bits - 1U ) ) - 1;
					clamped = b.CreateIntrinsic(
					  llvm::Intrinsic::smax,
					  { wide_ty },
					  { b.CreateIntrinsic(
					      llvm::Intrinsic::smin,
					      { wide_ty },
					      { wide, llvm::ConstantInt::getSigned( wide_ty, hi_bound ) } ),
					    llvm::ConstantInt::getSigned( wide_ty, lo_bound ) } );
				} else {
					auto const hi_bound = ( std::uint64_t{ 1 } << out_bits ) - 1U;
					clamped = b.CreateIntrinsic(
					  llvm::Intrinsic::umin,
					  { wide_ty },
					  { wide, llvm::ConstantInt::get( wide_ty, hi_bound ) } );
				}
				return give( b.CreateTrunc( clamped, out_ty ) );
			}
			if( name == "store" ) {
				auto const array_t = f.params[1]->checked_type;
				auto *vec_val =
				  b.CreateLoad( state.llvm_type( f.params[0]->checked_type ),
				                state.storage.at( f.params[0].get( ) ) );
				auto *idx_val = b.CreateLoad( b.getInt64Ty( ),
				                              state.storage.at( f.params[2].get( ) ) );
				state.store_lanes(
				  array_t, state.storage.at( f.params[1].get( ) ), idx_val, vec_val );
				b.CreateRetVoid( );
				return true;
			}
			if( name == "load_partial" ) {
				auto const src_t = f.params[0]->checked_type;
				auto *vec_ty = llvm::cast<llvm::FixedVectorType>(
				  state.llvm_type( f.checked_result_type ) );
				auto *idx_val = b.CreateLoad( b.getInt64Ty( ),
				                              state.storage.at( f.params[1].get( ) ) );
				auto *cnt_val = b.CreateLoad( b.getInt64Ty( ),
				                              state.storage.at( f.params[2].get( ) ) );
				return give(
				  state.load_partial_lanes( src_t,
				                            state.storage.at( f.params[0].get( ) ),
				                            idx_val,
				                            cnt_val,
				                            vec_ty ) );
			}
			if( name == "load_low" ) {
				auto const src_t = f.params[0]->checked_type;
				auto *vec_ty = llvm::cast<llvm::FixedVectorType>(
				  state.llvm_type( f.checked_result_type ) );
				auto *idx_val = b.CreateLoad( b.getInt64Ty( ),
				                              state.storage.at( f.params[1].get( ) ) );
				return give( state.load_low_lanes(
				  src_t, state.storage.at( f.params[0].get( ) ), idx_val, vec_ty ) );
			}
			return false;
		}

		/// kernel reads them from, and the result comes back in one
		void generate_syscall( compile::generate_code_state &state,
		                       llvm::Function &func ) {
			auto &b = state.builder;
			auto const triple = llvm::Triple( state.module->getTargetTriple( ) );
			std::string_view instruction;
			std::string_view constraints;
			if( triple.isOSLinux( ) ) {
				// LLVM's list of CPUs is long, and only these three have it
				auto const arch = triple.getArch( );
				if( arch == llvm::Triple::x86_64 ) {
					// The kernel changes rcx and r11
					instruction = "syscall";
					constraints =
					  "={rax},{rax},{rdi},{rsi},{rdx},{r10},{r8},{r9},~{rcx},~{r11},~{"
					  "memory}";
				} else if( arch == llvm::Triple::aarch64 ) {
					instruction = "svc #0";
					constraints = "={x0},{x8},{x0},{x1},{x2},{x3},{x4},{x5},~{memory}";
				} else if( arch == llvm::Triple::riscv64 ) {
					instruction = "ecall";
					constraints =
					  "={x10},{x17},{x10},{x11},{x12},{x13},{x14},{x15},~{memory}";
				}
			}
			if( instruction.empty( ) ) {
				// Using it is an error, which is found once it is known whether
				// main reaches it
				state.unsupported.emplace_back(
				  &func,
				  std::format(
				    "std.sys.syscall is not supported for {}; it is for Linux on "
				    "x86-64, AArch64 and RISC-V 64",
				    triple.str( ) ) );
				b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				b.CreateUnreachable( );
				return;
			}
			auto *i64 = b.getInt64Ty( );
			auto *type = llvm::FunctionType::get(
			  i64, std::vector<llvm::Type *>( 7, i64 ), false );
			auto *call = llvm::InlineAsm::get( type, instruction, constraints, true );
			auto args = std::vector<llvm::Value *>( );
			for( auto &arg : func.args( ) ) {
				args.push_back( &arg );
			}
			b.CreateRet( b.CreateCall( type, call, args ) );
		}

		/// The body made for an ASM statement: the outputs are MUTABLE parameters,
		/// written from the assembly's results, and the inputs are passed to it.
		/// A Boolean is a byte to the assembly
		void generate_asm( compile::generate_code_state &state,
		                   ASTNodeStatementFunction const &f,
		                   llvm::Function &func ) {
			auto &b = state.builder;
			auto operand_type = [&]( check::TypePtr t ) -> llvm::Type * {
				return check::is_boolean( t ) ? b.getInt8Ty( ) : state.llvm_type( t );
			};
			auto output_types = std::vector<llvm::Type *>( );
			auto input_types = std::vector<llvm::Type *>( );
			auto inputs = std::vector<llvm::Value *>( );
			for( auto const &p : f.params ) {
				auto const t = p->checked_type;
				auto *place = state.storage.at( p.get( ) );
				if( p->is_mutable ) {
					output_types.push_back( operand_type( t ) );
					continue;
				}
				llvm::Value *value = b.CreateLoad( state.llvm_type( t ), place );
				if( check::is_boolean( t ) ) {
					value = b.CreateZExt( value, b.getInt8Ty( ) );
				}
				input_types.push_back( value->getType( ) );
				inputs.push_back( value );
			}
			auto *result_type = output_types.empty( ) ? b.getVoidTy( )
			                    : output_types.size( ) == 1
			                      ? output_types[0]
			                      : llvm::StructType::get( state.ctx, output_types );
			auto *type = llvm::FunctionType::get( result_type, input_types, false );
			if( auto error = llvm::InlineAsm::verify( type, f.asm_constraints );
			    error ) {
				impl::do_error( std::format(
				  "An asm statement's constraints \"{}\" are not valid: {}",
				  f.asm_constraints,
				  llvm::toString( std::move( error ) ) ) );
			}
			auto *assembly =
			  llvm::InlineAsm::get( type, f.asm_template, f.asm_constraints, true );
			auto *result = b.CreateCall( type, assembly, inputs );
			std::size_t output = 0;
			for( auto const &p : f.params ) {
				if( not p->is_mutable ) {
					continue;
				}
				auto const t = p->checked_type;
				llvm::Value *value =
				  output_types.size( ) == 1
				    ? static_cast<llvm::Value *>( result )
				    : b.CreateExtractValue( result, static_cast<unsigned>( output ) );
				++output;
				if( check::is_boolean( t ) ) {
					value = b.CreateICmpNE( value, b.getInt8( 0 ) );
				}
				b.CreateStore( value, state.storage.at( p.get( ) ) );
			}
			b.CreateRetVoid( );
		}

		/// The start of a task's block: the error it threw, whose tag is 0 for
		/// none, and its result.  The callable is after them
		[[nodiscard]] llvm::StructType *
		task_outcome( compile::generate_code_state &state, check::TypePtr result ) {
			return llvm::StructType::get(
			  state.ctx,
			  { state.error_type( state.error_payload( ) ),
			    state.llvm_type( result ) } );
		}

		/// The function the runtime library calls for a task.  Its second argument
		/// says what to do, see __RunCallable in lib/std/task_runtime/task_runtime.bas
		[[nodiscard]] llvm::Function *
		task_entry( compile::generate_code_state &state,
		            ASTNodeStatementFunctionUser const &adapter,
		            llvm::StructType *block_type ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *saved_block = b.GetInsertBlock( );
			auto const saved_point = b.GetInsertPoint( );
			auto const saved_location = b.getCurrentDebugLocation( );
			b.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			auto const callable = adapter.params[0]->checked_type;
			auto const result = adapter.checked_result_type;
			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get(
			    b.getVoidTy( ), { b.getPtrTy( ), b.getInt32Ty( ) }, false ),
			  llvm::Function::InternalLinkage,
			  "task.entry " + callable->display_name( ),
			  state.module.get( ) );
			auto *block = fn->getArg( 0 );
			auto new_block = [&]( char const *name ) {
				return llvm::BasicBlock::Create( ctx, name, fn );
			};
			auto *entry = new_block( "entry" );
			auto *run = new_block( "run" );
			auto *abandon = new_block( "abandon" );
			auto *discard = new_block( "discard" );
			auto *invalid = new_block( "invalid" );
			b.SetInsertPoint( entry );
			auto *outcome = task_outcome( state, result );
			auto *error = b.CreateStructGEP( outcome, block, 0, "error" );
			auto *value = b.CreateStructGEP( outcome, block, 1, "result" );
			auto *object = b.CreateStructGEP( block_type, block, 2, "callable" );
			auto *sw = b.CreateSwitch( fn->getArg( 1 ), invalid, 3 );
			sw->addCase( b.getInt32( 0 ), run );
			sw->addCase( b.getInt32( 1 ), abandon );
			sw->addCase( b.getInt32( 2 ), discard );
			b.SetInsertPoint( invalid );
			b.CreateUnreachable( );

			b.SetInsertPoint( run );
			auto args = std::vector<llvm::Value *>( );
			if( state.passes_result( adapter ) ) {
				args.push_back( value );
			}
			if( state.passes_param( *adapter.params[0] ) ) {
				args.push_back(
				  state.passes_param_by_value( adapter, *adapter.params[0] )
				    ? state.load_register_object( callable, object )
				    : object );
			}
			if( state.can_throw( adapter ) ) {
				args.push_back( error );
			}
			llvm::Value *given = b.CreateCall( state.get_function( adapter ), args );
			// Whether it failed is kept as the tag, which is 0 when it did not.  The
			// slot can have an error the callable caught
			llvm::Value *outcome_tag = b.getInt64( 0 );
			if( state.can_throw( adapter ) ) {
				auto const split = state.split_outcome( given );
				given = split.result;
				auto *tag = b.CreateLoad( b.getInt64Ty( ), state.error_tag( error ) );
				outcome_tag = b.CreateSelect( split.failed, tag, b.getInt64( 0 ) );
			}
			b.CreateStore( outcome_tag, state.error_tag( error ) );
			if( not check::is_object( result ) ) {
				b.CreateStore( given, value );
			}
			if( adapter.params[0]->is_owned ) {
				// The adapter destroyed it
				b.CreateRetVoid( );
			} else {
				b.CreateBr( abandon );
			}

			b.SetInsertPoint( abandon );
			if( state.needs_destroy( callable ) ) {
				state.destroy_object( callable, object );
			}
			b.CreateRetVoid( );

			b.SetInsertPoint( discard );
			auto *failed = new_block( "failed" );
			auto *ok = new_block( "ok" );
			b.CreateCondBr( b.CreateIsNotNull( b.CreateLoad(
			                  b.getInt64Ty( ), state.error_tag( error ) ) ),
			                failed,
			                ok );
			b.SetInsertPoint( failed );
			state.destroy_error( error );
			b.CreateRetVoid( );
			b.SetInsertPoint( ok );
			if( state.needs_destroy( result ) ) {
				state.destroy_object( result, value );
			}
			b.CreateRetVoid( );
			b.SetInsertPoint( saved_block, saved_point );
			b.SetCurrentDebugLocation( saved_location );
			return fn;
		}

		/// The layout of the block of a task that runs the adapter's callable: the
		/// error and result, then the callable
		[[nodiscard]] llvm::StructType *
		task_block( compile::generate_code_state &state,
		            ASTNodeStatementFunctionUser const &adapter,
		            check::TypePtr callable ) {
			auto *block_type =
			  llvm::StructType::get( state.ctx,
			                         { state.error_type( state.error_payload( ) ),
			                           state.llvm_type( adapter.checked_result_type ),
			                           state.llvm_type( callable ) } );
			auto const *outcome = state.module->getDataLayout( ).getStructLayout(
			  task_outcome( state, adapter.checked_result_type ) );
			daw_fail_if( state.module->getDataLayout( )
			                 .getStructLayout( block_type )
			                 ->getElementOffset( 1 ) !=
			               outcome->getElementOffset( 1 ),
			             "Unexpected layout of a task" );
			return block_type;
		}

		/// task_layout gives the entry of a task for the callable, and the size and
		/// alignment of its block.  task_move_in moves the callable into a block
		void generate_task_new( compile::generate_code_state &state,
		                        ASTNodeStatementFunction const &f, bool lays_out ) {
			auto &b = state.builder;
			auto const &param = *f.params[0];
			auto const &adapter = *static_cast<ASTNodeStatementFunctionUser const *>(
			  param.callback_adapter );
			auto const &ci = state.class_info( param.checked_type );
			auto *from = state.storage.at( &param );
			auto const callable = ci.maybe->checked_type;
			auto *block_type = task_block( state, adapter, callable );
			if( lays_out ) {
				auto const &layout = state.module->getDataLayout( );
				b.CreateStore(
				  b.getInt64( layout.getTypeAllocSize( block_type ).getFixedValue( ) ),
				  state.storage.at( f.params[1].get( ) ) );
				b.CreateStore(
				  b.getInt64( layout.getABITypeAlign( block_type ).value( ) ),
				  state.storage.at( f.params[2].get( ) ) );
				b.CreateRet( task_entry( state, adapter, block_type ) );
				return;
			}
			auto *block =
			  b.CreateLoad( b.getPtrTy( ), state.storage.at( f.params[1].get( ) ) );
			auto *object = b.CreateStructGEP( block_type, block, 2 );
			auto *value = state.member_address( from, ci.maybe );
			if( check::is_object( callable ) ) {
				state.move_object( callable, object, value );
			} else {
				b.CreateStore( b.CreateLoad( state.llvm_type( callable ), value ),
				               object );
			}
			b.CreateStore( b.getFalse( ), state.member_address( from, ci.present ) );
			b.CreateRetVoid( );
		}

		/// Takes the result of a finished task out of its block, or throws its
		/// error.  The task is freed by the caller
		void generate_task_take( compile::generate_code_state &state,
		                         ASTNodeStatementFunctionUser const &f ) {
			auto &b = state.builder;
			auto const t = f.checked_result_type;
			auto *block = b.CreateLoad(
			  b.getPtrTy( ), state.storage.at( f.params[1].get( ) ), "block" );
			auto *outcome = task_outcome( state, t );
			if( state.can_throw( f ) ) {
				auto *func = b.GetInsertBlock( )->getParent( );
				auto *failed = llvm::BasicBlock::Create( state.ctx, "failed", func );
				auto *ok = llvm::BasicBlock::Create( state.ctx, "ok", func );
				auto *error = b.CreateStructGEP( outcome, block, 0, "error" );
				b.CreateCondBr( b.CreateIsNotNull( b.CreateLoad(
				                  b.getInt64Ty( ), state.error_tag( error ) ) ),
				                failed,
				                ok );
				b.SetInsertPoint( failed );
				b.CreateMemCpy( state.current_error_slot( ),
				                llvm::Align( 8 ),
				                error,
				                llvm::Align( 8 ),
				                llvm::ConstantExpr::getSizeOf(
				                  state.error_type( state.error_payload( f ) ) ) );
				state.give_error( );
				b.SetInsertPoint( ok );
			}
			auto *value = b.CreateStructGEP( outcome, block, 1, "result" );
			if( check::is_object( t ) ) {
				if( state.passes_result( f ) ) {
					state.move_object( t, state.current_sret, value );
				}
				state.give_result( nullptr );
			} else {
				auto *result = b.CreateLoad( state.llvm_type( t ), value );
				state.give_result( result );
			}
		}

		/// The number of the entry whose function is f's first parameter
		[[nodiscard]] std::size_t
		isolated_number( compile::generate_code_state &state,
		                 ASTNodeStatementFunction const &f ) {
			auto const *adapter = static_cast<ASTNodeStatementFunctionUser const *>(
			  f.params[0]->callback_adapter );
			auto const &entries = state.prog->isolated;
			for( std::size_t n = 0; n < entries.size( ); ++n ) {
				if( entries[n].adapter == adapter ) {
					return n;
				}
			}
			daw_fail_if( true, "Unknown isolated entry" );
			return 0;
		}

		/// Runs the entry with the number given, replying with the error it
		/// throws
		void generate_isolated_run( compile::generate_code_state &state,
		                            ASTNodeStatementFunction const &f ) {
			auto &b = state.builder;
			auto *function = b.GetInsertBlock( )->getParent( );
			auto new_block = [&]( char const *name ) {
				return llvm::BasicBlock::Create( state.ctx, name, function );
			};
			auto *number =
			  b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[0].get( ) ) );
			auto *done = new_block( "done" );
			auto const &entries = state.prog->isolated;
			auto *sw = b.CreateSwitch( number, done );
			for( std::size_t n = 0; n < entries.size( ); ++n ) {
				auto const &adapter = *entries[n].adapter;
				auto const callable = adapter.params[0]->checked_type;
				auto const result = adapter.checked_result_type;
				auto *entry = new_block( "entry" );
				sw->addCase( b.getInt64( n ), entry );
				b.SetInsertPoint( entry );
				// The function has no captures, so there is nothing in it
				auto *object =
				  state.create_local( state.llvm_type( callable ), "callable" );
				auto args = std::vector<llvm::Value *>( );
				if( state.passes_result( adapter ) ) {
					args.push_back(
					  state.create_local( state.llvm_type( result ), "served" ) );
				}
				if( state.passes_param( *adapter.params[0] ) ) {
					args.push_back(
					  state.passes_param_by_value( adapter, *adapter.params[0] )
					    ? state.load_register_object( callable, object )
							: object );
				}
				llvm::Value *error = nullptr;
				if( state.can_throw( adapter ) ) {
					error = state.create_local(
					  state.error_type( state.error_payload( adapter ) ), "error" );
					b.CreateStore( b.getInt64( 0 ), state.error_tag( error ) );
					args.push_back( error );
				}
				llvm::Value *given =
				  b.CreateCall( state.get_function( adapter ), args );
				if( not error ) {
					b.CreateBr( done );
					continue;
				}
				auto const split = state.split_outcome( given );
				auto *failed = new_block( "failed" );
				b.CreateCondBr( split.failed, failed, done );
				b.SetInsertPoint( failed );
				auto *unknown = new_block( "unknown" );
				auto *errors = b.CreateSwitch(
				  b.CreateLoad( b.getInt64Ty( ), state.error_tag( error ) ), unknown );
				for( auto const &e : entries[n].errors ) {
					auto *block = new_block( "send" );
					errors->addCase( b.getInt64( state.tag_of( e.type ) ), block );
					b.SetInsertPoint( block );
					auto sent = std::vector<llvm::Value *>( );
					// An object with nothing in it is not passed
					if( state.passes_param( *e.send->params[0] ) ) {
						auto *value = state.error_value( error, e.type );
						if( not check::is_object( e.type ) ) {
							value = b.CreateLoad( state.llvm_type( e.type ), value );
						} else if( state.passes_param_by_value( *e.send,
						                                        *e.send->params[0] ) ) {
							value = state.load_register_object( e.type, value );
						}
						sent.push_back( value );
					}
					b.CreateCall( state.get_function( *e.send ), sent );
					state.destroy_error( error );
					b.CreateBr( done );
				}
				b.SetInsertPoint( unknown );
				b.CreateBr( done );
			}
			b.SetInsertPoint( done );
			b.CreateRetVoid( );
		}

		/// Throws the error of a reply, as the type that it was thrown as
		void generate_isolated_throw( compile::generate_code_state &state,
		                              ASTNodeStatementFunctionUser const &f ) {
			auto &b = state.builder;
			auto const &entry = state.prog->isolated[isolated_number( state, f )];
			auto *id =
			  b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ) );
			auto *reply = state.storage.at( f.params[2].get( ) );
			for( auto const &e : entry.errors ) {
				auto const array = e.rethrow->params[0]->checked_type;
				auto *none = state.create_local( state.llvm_type( array ), "example" );
				state.construct_default( array, none );
				(void)state.call_with(
				  *e.rethrow, { none, id, reply }, nullptr, nullptr );
			}
			state.give_result( nullptr );
		}

		/// Whether a channel keeps a T in its slots.  A larger one, one that needs
		/// more alignment, or one whose move can copy what it captures, is on the
		/// heap, and the slot holds where it is.  As for errors
		[[nodiscard]] bool is_inline_message( compile::generate_code_state &state,
		                                      check::TypePtr t ) {
			auto const size = state.module->getDataLayout( )
			                    .getTypeAllocSize( state.llvm_type( t ) )
			                    .getFixedValue( );
			return size <= 256U and state.type_align( t ) <= 16U and
			       not state.holds_captures( t );
		}

		/// Moves a value of any type, so that src is not destroyed
		void move_value( compile::generate_code_state &state, check::TypePtr t,
		                 llvm::Value *dest, llvm::Value *src ) {
			if( check::is_object( t ) ) {
				state.move_object( t, dest, src );
			} else {
				state.builder.CreateStore(
				  state.builder.CreateLoad( state.llvm_type( t ), src ), dest );
			}
		}

		/// The parts of a channel operation that depend on the type of its values.
		/// A value goes in from, and comes out to, a __Maybe, which says whether it
		/// is there, so that it is destroyed exactly when it is.  The runtime
		/// copies a slot from, or to, what channel_offer and channel_slot give: the
		/// value, or for one that is on the heap, where it is, which is kept in box
		void generate_channel( compile::generate_code_state &state,
		                       ASTNodeStatementFunction const &f,
		                       std::string_view name ) {
			auto &b = state.builder;
			auto *ptr = b.getPtrTy( );
			auto const &held_param = *f.params[0];
			auto const &ci = state.class_info( held_param.checked_type );
			auto const t = ci.maybe->checked_type;
			auto const inline_value = is_inline_message( state, t );
			auto const size = state.module->getDataLayout( )
			                    .getTypeAllocSize( state.llvm_type( t ) )
			                    .getFixedValue( );
			if( name == "channel_layout" ) {
				auto const pointer = state.module->getDataLayout( ).getPointerSize( );
				// An empty type still takes a slot
				b.CreateStore( b.getInt64( inline_value
				                             ? std::max<std::uint64_t>( size, 1 )
				                             : pointer ),
				               state.storage.at( f.params[1].get( ) ) );
				b.CreateStore(
				  b.getInt64( inline_value ? state.type_align( t ) : pointer ),
				  state.storage.at( f.params[2].get( ) ) );
				b.CreateRetVoid( );
				return;
			}
			auto *held = state.storage.at( &held_param );
			auto *box = state.storage.at( f.params[1].get( ) );
			auto *value = state.member_address( held, ci.maybe );
			auto *present = state.member_address( held, ci.present );
			if( name == "channel_offer" or name == "channel_slot" ) {
				if( not inline_value ) {
					if( name == "channel_offer" ) {
						auto *made = state.capture_storage( t );
						move_value( state, t, made, value );
						b.CreateStore( made, box );
					}
					b.CreateRet( box );
				} else if( size == 0 ) {
					// Box, which is not used otherwise, is the byte that is copied
					b.CreateStore( llvm::ConstantPointerNull::get( ptr ), box );
					b.CreateRet( box );
				} else {
					b.CreateRet( value );
				}
				return;
			}
			bool const sends = name == "channel_offered";
			auto *done = b.CreateTrunc(
			  b.CreateLoad( state.llvm_type( f.params[2]->checked_type ),
			                state.storage.at( f.params[2].get( ) ) ),
			  b.getInt1Ty( ) );
			auto *func = b.GetInsertBlock( )->getParent( );
			auto *moved = llvm::BasicBlock::Create( state.ctx, "moved", func );
			auto *kept = llvm::BasicBlock::Create( state.ctx, "kept", func );
			auto *end = llvm::BasicBlock::Create( state.ctx, "end", func );
			b.CreateCondBr( done, moved, kept );
			b.SetInsertPoint( moved );
			if( not sends and not inline_value ) {
				auto *taken = b.CreateLoad( ptr, box );
				move_value( state, t, value, taken );
				state.free_boxed( taken );
			}
			// A value that was sent is the channel's
			b.CreateStore( b.getInt1( not sends ), present );
			b.CreateBr( end );
			b.SetInsertPoint( kept );
			if( sends and not inline_value ) {
				auto *made = b.CreateLoad( ptr, box );
				move_value( state, t, value, made );
				state.free_boxed( made );
			}
			b.CreateBr( end );
			b.SetInsertPoint( end );
			b.CreateRetVoid( );
		}

	} // namespace

	/// The body of a DECLAREd INTRINSIC.  The checking pass has checked its
	/// signature
	void generate_intrinsic( compile::generate_code_state &state,
	                         ASTNodeStatementFunction const &f,
	                         llvm::Function &func ) {
		auto &b = state.builder;
		std::string_view const name = f.intrinsic;
		if( state.evaluating and
		    ( name == "write_line" or name == "write_units" or name == "syscall" or
		      name == "asm" or name == "array_address" or
		      name.starts_with( "task_" ) or name == "global_slot" or
		      name == "tls_slot" or name.starts_with( "channel_" ) ) ) {
			// Refusing the words here also keeps thread local storage, which the
			// JIT may not have, out of what it is given
			state.forbidden(
			  name.starts_with( "channel_" ) ? std::string( "it uses a channel" )
			  : name.starts_with( "task_" )  ? std::string( "it uses a task" )
			  : name == "syscall"            ? std::string( "it makes a system call" )
			  : name == "asm"                ? std::string( "it runs assembly" )
			  : name == "global_slot" and f.name.starts_with( "__Runtime" )
			    ? std::string( "it uses a task" )
			  // The standard library's caches say what they are for
			  : name == "global_slot" and f.name.starts_with( "__Leap" )
			    ? std::string( "it uses leap seconds" )
			  : name == "global_slot" and f.name.starts_with( "__Signal" )
			    ? std::string( "it uses signals" )
			  : name == "global_slot" and f.name.starts_with( "__Zone" )
			    ? std::string( "it uses a time zone" )
			  : name == "global_slot" or name == "tls_slot"
			    ? std::string( "it uses a global" )
			  : name == "array_address"
			    ? std::string( "it takes the address of an array" )
			    : std::string( "it writes to standard output or error" ) );
			b.CreateUnreachable( );
			return;
		}
		if( name == "compile_error" ) {
			// While compiling, the message is a compile error.  When the program
			// runs, a precondition violation
			if( state.evaluating ) {
				auto const units =
				  state.units_of( state.storage.at( f.params[0].get( ) ) );
				auto handler = state.module->getOrInsertFunction(
				  "basically_ctfe_error",
				  llvm::FunctionType::get(
				    b.getVoidTy( ), { b.getPtrTy( ), b.getInt64Ty( ) }, false ) );
				b.CreateCall( handler, { units.data, units.size } );
			} else {
				auto const units =
				  state.units_of( state.storage.at( f.params[0].get( ) ) );
				state.trap( units.data, units.size );
			}
			b.CreateUnreachable( );
			return;
		}
		if( generate_utf8proc( state, f, name ) ) {
			return;
		}
		if( name == "write_line" or name == "write_units" ) {
			generate_write_line( state, f, name == "write_line" );
			return;
		}
		if( name == "trap_index" or name == "trap_start" ) {
			func.addFnAttr( llvm::Attribute::NoReturn );
			func.addFnAttr( llvm::Attribute::Cold );
			state.trap_with(
			  std::format( "{} %lld out of range for size %lld", name.substr( 5 ) ),
			  { func.getArg( 0 ), func.getArg( 1 ) } );
			b.CreateUnreachable( );
			return;
		}
		if( name == "trap" ) {
			// A precondition violation terminates the program
			func.addFnAttr( llvm::Attribute::NoReturn );
			func.addFnAttr( llvm::Attribute::Cold );
			if( f.params.empty( ) ) {
				state.trap( "precondition violation" );
			} else {
				auto const units =
				  state.units_of( state.storage.at( f.params[0].get( ) ) );
				if( state.evaluating ) {
					auto handler = state.module->getOrInsertFunction(
					  "basically_ctfe_violation",
					  llvm::FunctionType::get(
					    b.getVoidTy( ), { b.getPtrTy( ), b.getInt64Ty( ) }, false ) );
					b.CreateCall( handler, { units.data, units.size } );
				}
				state.trap( units.data, units.size );
			}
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
		if( name == "copy_to_handle" ) {
			auto const t = f.params[0]->checked_type;
			auto *values = state.storage.at( f.params[0].get( ) );
			auto *element_size = llvm::ConstantExpr::getSizeOf(
			  state.llvm_type( state.element_of( t ) ) );
			b.CreateMemMove(
			  func.getArg( 1 ),
			  llvm::MaybeAlign( ),
			  state.array_data( t, values ),
			  llvm::MaybeAlign( ),
			  b.CreateMul( state.array_size( t, values ), element_size ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "bit_cast" or name == "read_as" or name == "write_as" ) {
			state.generate_plain(
			  static_cast<ASTNodeStatementFunctionUser const &>( f ), func );
			return;
		}
		if( name == "handle_store" ) {
			// The memory need not be aligned, and can be used as any type
			auto const t = f.params[1]->checked_type;
			auto *value = check::is_object( t )
			                ? b.CreateLoad( state.llvm_type( t ),
			                                state.storage.at( f.params[1].get( ) ) )
			                : static_cast<llvm::Value *>( func.getArg( 1 ) );
			b.CreateAlignedStore( value, func.getArg( 0 ), llvm::Align( 1 ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "will_write_promise" ) {
			auto const t = f.params[0]->checked_type;
			auto *array = state.storage.at( f.params[0].get( ) );
			auto *size = state.array_size( t, array );
			auto *first = func.getArg( 1 );
			auto *limit = func.getArg( 2 );
			// Unsigned comparisons also reject either bound being negative.
			state.trap_if(
			  b.CreateOr( b.CreateICmpUGT( first, limit ),
			              b.CreateICmpUGT( limit, size ) ),
			  "array.promise",
			  "will_write_promise requires 0 <= first <= limit <= size()" );
			auto *data = state.array_data( t, array );
			auto *value = state.default_value( state.element_of( t ) );
			auto init = [&]( llvm::Value *i ) {
				b.CreateStore( value, state.element_at( t, data, i ) );
			};
			state.for_range( b.getInt64( 0 ), first, false, init );
			state.for_range( limit, size, false, init );
			b.CreateRetVoid( );
			return;
		}
		if( name == "array_handle" ) {
			b.CreateRet( state.array_data( f.params[0]->checked_type,
			                               state.storage.at( f.params[0].get( ) ) ) );
			return;
		}
		if( name == "array_own_handle" ) {
			auto const t = f.params[0]->checked_type;
			auto *values = state.storage.at( f.params[0].get( ) );
			state.own_elements( t, values );
			b.CreateRet( state.array_data( t, values ) );
			return;
		}
		if( name == "array_buffer_alignment" ) {
			auto const t = f.params[0]->checked_type;
			b.CreateRet(
			  state.buffer_alignment( t, state.storage.at( f.params[0].get( ) ) ) );
			return;
		}
		if( name == "borrow_units" ) {
			// An array with a capacity of 0 owns nothing.  The units are constant
			state.store_array( state.current_sret,
			                   func.getArg( 1 ),
			                   func.getArg( 2 ),
			                   b.getInt64( 0 ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "handle_offset" ) {
			b.CreateRet(
			  b.CreateGEP( b.getInt8Ty( ), func.getArg( 0 ), func.getArg( 1 ) ) );
			return;
		}
		if( name == "likely" or name == "unlikely" ) {
			// A call is replaced where it is made.  This is for the function as a
			// value
			b.CreateRet( func.getArg( 0 ) );
			return;
		}
		if( name == "failed_invariant" or name == "invariant_check" or
		    name == "invariant_message" or name == "invariant_argument" ) {
			state.generate_invariant_query( f, name );
			return;
		}
		if( name == "do_not_optimize" ) {
			// An empty piece of assembly that is given where the value is, so that
			// the value has to be made, and may be read and changed
			auto const t = f.params[0]->checked_type;
			llvm::Value *address = nullptr;
			if( check::is_object( t ) ) {
				address = state.storage.at( f.params[0].get( ) );
			} else {
				auto *value = static_cast<llvm::Value *>( func.getArg( 0 ) );
				address = b.CreateAlloca( value->getType( ) );
				b.CreateStore( value, address );
			}
			auto *type = llvm::FunctionType::get(
			  b.getVoidTy( ), { address->getType( ) }, false );
			b.CreateCall( llvm::InlineAsm::get( type, "", "r,~{memory}", true ),
			              { address } );
			b.CreateRetVoid( );
			return;
		}
		if( name == "is_null" ) {
			b.CreateRet( b.CreateIsNull( func.getArg( 0 ) ) );
			return;
		}
		if( name == "syscall" ) {
			generate_syscall( state, func );
			return;
		}
		if( generate_math( state, f, func ) ) {
			return;
		}
		if( name.starts_with( "llvm." ) or name.starts_with( "atomic_" ) or
		    name == "target_has" or name == "shuffle" or
		    name == "compile_read_file" or name == "assert" or name == "ensure" ) {
			// Their calls are made where they are used, so this is never called
			b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			b.CreateUnreachable( );
			return;
		}
		if( name == "asm" ) {
			generate_asm( state, f, func );
			return;
		}
		if( name == "array_address" ) {
			auto const t = f.params[0]->checked_type;
			auto *values = state.storage.at( f.params[0].get( ) );
			// The kernel may write to them, so they cannot be borrowed
			state.own_elements( t, values );
			b.CreateRet(
			  b.CreatePtrToInt( state.array_data( t, values ), b.getInt64Ty( ) ) );
			return;
		}
		if( name == "global_slot" or name == "tls_slot" ) {
			// A word of this declaration's own, which starts as null
			auto const per_thread = name == "tls_slot";
			auto *word = new llvm::GlobalVariable(
			  *state.module,
			  b.getPtrTy( ),
			  false,
			  llvm::GlobalValue::InternalLinkage,
			  llvm::ConstantPointerNull::get( b.getPtrTy( ) ),
			  func.getName( ) + ".word",
			  nullptr,
			  per_thread ? llvm::GlobalValue::GeneralDynamicTLSModel
			             : llvm::GlobalValue::NotThreadLocal );
			b.CreateRet( per_thread ? b.CreateThreadLocalAddress( word )
			                        : static_cast<llvm::Value *>( word ) );
			return;
		}
		if( name == "is_program" ) {
			b.CreateRet( llvm::ConstantInt::get( func.getReturnType( ),
			                                     state.prog->main ? 1 : 0 ) );
			return;
		}
		if( name == "call_task_entry" ) {
			auto *type = llvm::FunctionType::get(
			  b.getVoidTy( ), { b.getPtrTy( ), b.getInt32Ty( ) }, false );
			b.CreateCall(
			  type, func.getArg( 0 ), { func.getArg( 1 ), func.getArg( 2 ) } );
			b.CreateRetVoid( );
			return;
		}
		if( name == "handle_address" ) {
			b.CreateRet( b.CreatePtrToInt( func.getArg( 0 ), b.getInt64Ty( ) ) );
			return;
		}
		if( name == "address_handle" ) {
			b.CreateRet( b.CreateIntToPtr( func.getArg( 0 ), b.getPtrTy( ) ) );
			return;
		}
		if( name == "task_layout" or name == "task_move_in" ) {
			generate_task_new( state, f, name == "task_layout" );
			return;
		}
		if( name == "isolated_target" ) {
			b.CreateRetVoid( );
			return;
		}
		if( name == "isolated_entry" ) {
			b.CreateRet( b.getInt64( isolated_number( state, f ) ) );
			return;
		}
		if( name == "isolated_run" ) {
			generate_isolated_run( state, f );
			return;
		}
		if( name == "isolated_throw" ) {
			generate_isolated_throw(
			  state, dynamic_cast<ASTNodeStatementFunctionUser const &>( f ) );
			return;
		}
		if( name == "task_take" ) {
			generate_task_take(
			  state, dynamic_cast<ASTNodeStatementFunctionUser const &>( f ) );
			return;
		}
		if( name.starts_with( "channel_" ) ) {
			generate_channel( state, f, name );
			return;
		}
		if( name == "has_boxed" ) {
			b.CreateRet(
			  state.has_maybe( state.class_info( f.params[0]->checked_type ),
			                   state.storage.at( f.params[0].get( ) ) ) );
			return;
		}
		if( name == "view_at" ) {
			auto const &vci = state.class_info( f.params[0]->checked_type );
			auto *view_slot = state.storage.at( f.params[0].get( ) );
			auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
			auto *target_ptr =
			  b.CreateLoad( ptr_ty,
			                state.member_address( view_slot, vci.members[0] ),
			                "view.target" );
			auto *idx = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.idx" );
			auto const elem_t = vci.view_element_type;
			if( vci.is_contiguous_view ) {
				auto *elem_ptr = state.element_at( vci.viewed_type, target_ptr, idx );
				if( check::is_object( elem_t ) ) {
					if( not state.copyable( elem_t ) ) {
						b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
						b.CreateUnreachable( );
						return;
					}
					state.copy_object( elem_t, state.current_sret, elem_ptr );
					b.CreateRetVoid( );
				} else {
					b.CreateRet( b.CreateLoad( state.llvm_type( elem_t ), elem_ptr ) );
				}
				return;
			}
			auto *start =
			  b.CreateLoad( b.getInt64Ty( ),
			                state.member_address( view_slot, vci.members[1] ),
			                "view.start" );
			auto *abs_idx = b.CreateAdd( start, idx );
			if( check::is_object( elem_t ) ) {
				(void)state.call_with(
				  *vci.view_getter, { abs_idx }, target_ptr, state.current_sret );
				b.CreateRetVoid( );
			} else {
				b.CreateRet( state.call_with(
				  *vci.view_getter, { abs_idx }, target_ptr, nullptr ) );
			}
			return;
		}
		if( name == "view_set" ) {
			auto const &vci = state.class_info( f.params[0]->checked_type );
			auto *view_slot = state.storage.at( f.params[0].get( ) );
			auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
			auto *target_ptr =
			  b.CreateLoad( ptr_ty,
			                state.member_address( view_slot, vci.members[0] ),
			                "view.target" );
			auto *idx = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.idx" );
			auto const elem_t = vci.view_element_type;
			auto *val_slot = state.storage.at( f.params[2].get( ) );
			if( vci.is_contiguous_view ) {
				auto *elem_ptr = state.element_at( vci.viewed_type, target_ptr, idx );
				if( check::is_object( elem_t ) ) {
					if( not state.copyable( elem_t ) ) {
						b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
						b.CreateUnreachable( );
						return;
					}
					state.destroy_object( elem_t, elem_ptr );
					state.copy_object( elem_t, elem_ptr, val_slot );
				} else {
					b.CreateStore( b.CreateLoad( state.llvm_type( elem_t ), val_slot ),
					               elem_ptr );
				}
				b.CreateRetVoid( );
				return;
			}
			auto *start =
			  b.CreateLoad( b.getInt64Ty( ),
			                state.member_address( view_slot, vci.members[1] ),
			                "view.start" );
			auto *abs_idx = b.CreateAdd( start, idx );
			auto *val_arg = check::passed_by_pointer( elem_t )
			                  ? val_slot
			                  : b.CreateLoad( state.llvm_type( elem_t ), val_slot );
			(void)state.call_with(
			  *vci.view_setter, { abs_idx, val_arg }, target_ptr, nullptr );
			b.CreateRetVoid( );
			return;
		}
		if( name == "make_mutable_view" ) {
			auto const &vci = state.class_info( f.checked_result_type );
			auto *data = b.CreateLoad(
			  b.getPtrTy( ), state.storage.at( f.params[0].get( ) ), "view.base" );
			auto *start = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.start" );
			auto *count = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[2].get( ) ), "view.count" );
			auto *start_ptr = state.element_at( vci.viewed_type, data, start );
			b.CreateStore(
			  start_ptr, state.member_address( state.current_sret, vci.members[0] ) );
			b.CreateStore(
			  count, state.member_address( state.current_sret, vci.members[1] ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "sys_mutable_view" or name == "sys_readonly_view" ) {
			auto const &vci = state.class_info( f.checked_result_type );
			auto *data = b.CreateLoad(
			  b.getPtrTy( ), state.storage.at( f.params[0].get( ) ), "view.base" );
			auto *count = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.count" );
			auto *zero = b.getInt64( 0 );
			state.trap_if( b.CreateICmpSLT( count, zero ),
			               "view.count",
			               "count %lld is negative",
			               { count } );
			auto *non_empty = b.CreateICmpSGT( count, zero );
			state.trap_if( b.CreateAnd( non_empty, b.CreateIsNull( data ) ),
			               "view.null",
			               "null Handle with count %lld",
			               { count } );
			auto const align =
			  state.module->getDataLayout( )
			    .getABITypeAlign( state.llvm_type( vci.view_element_type ) )
			    .value( );
			if( align > 1 ) {
				auto *addr = b.CreatePtrToInt( data, b.getInt64Ty( ) );
				auto *misaligned =
				  b.CreateICmpNE( b.CreateAnd( addr, b.getInt64( align - 1 ) ), zero );
				state.trap_if( b.CreateAnd( non_empty, misaligned ),
				               "view.align",
				               "Handle is not %lld-byte aligned",
				               { b.getInt64( align ) } );
			}
			b.CreateStore(
			  data, state.member_address( state.current_sret, vci.members[0] ) );
			b.CreateStore(
			  count, state.member_address( state.current_sret, vci.members[1] ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "view_advance" ) {
			auto const &vci = state.class_info( f.params[0]->checked_type );
			auto *view_slot = state.storage.at( f.params[0].get( ) );
			auto *n = b.CreateLoad(
			  b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.n" );
			if( vci.is_contiguous_view ) {
				auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
				auto *target_slot = state.member_address( view_slot, vci.members[0] );
				auto *data = b.CreateLoad( ptr_ty, target_slot, "view.data" );
				b.CreateStore( state.element_at( vci.viewed_type, data, n ),
				               target_slot );
				auto *count_slot = state.member_address( view_slot, vci.members[1] );
				auto *count = b.CreateLoad( b.getInt64Ty( ), count_slot, "view.count" );
				b.CreateStore( b.CreateSub( count, n ), count_slot );
			} else {
				auto *start_slot = state.member_address( view_slot, vci.members[1] );
				auto *start = b.CreateLoad( b.getInt64Ty( ), start_slot, "view.start" );
				b.CreateStore( b.CreateAdd( start, n ), start_slot );
				auto *count_slot = state.member_address( view_slot, vci.members[2] );
				auto *count = b.CreateLoad( b.getInt64Ty( ), count_slot, "view.count" );
				b.CreateStore( b.CreateSub( count, n ), count_slot );
			}
			b.CreateRetVoid( );
			return;
		}
		if( name == "move_to_handle" ) {
			// The parameter is owned and is not destroyed here, so this moves it
			auto const t = f.params[1]->checked_type;
			auto *at = b.CreateLoad(
			  b.getPtrTy( ), state.storage.at( f.params[0].get( ) ), "at" );
			auto *value = state.storage.at( f.params[1].get( ) );
			if( check::is_object( t ) ) {
				state.move_object( t, at, value );
			} else {
				b.CreateStore( b.CreateLoad( state.llvm_type( t ), value ), at );
			}
			b.CreateRetVoid( );
			return;
		}
		if( name == "move_from_handle" ) {
			auto const t = f.checked_result_type;
			auto *at = b.CreateLoad(
			  b.getPtrTy( ), state.storage.at( f.params[0].get( ) ), "at" );
			if( check::is_object( t ) ) {
				state.move_object( t, state.current_sret, at );
				b.CreateRetVoid( );
			} else {
				b.CreateRet( b.CreateLoad( state.llvm_type( t ), at ) );
			}
			return;
		}
		if( name == "take_value" ) {
			// Moves the value out, and leaves none
			auto const &ci = state.class_info( f.params[0]->checked_type );
			auto *from = state.storage.at( f.params[0].get( ) );
			auto const t = f.checked_result_type;
			auto *value = state.member_address( from, ci.maybe );
			if( ci.is_boxed ) {
				state.clear_boxed( ci, from );
				if( check::is_object( t ) ) {
					state.move_object( t, state.current_sret, value );
					state.free_boxed( value );
					b.CreateRetVoid( );
				} else {
					auto *taken = b.CreateLoad( state.llvm_type( t ), value );
					state.free_boxed( value );
					b.CreateRet( taken );
				}
				return;
			}
			b.CreateStore( b.getFalse( ), state.member_address( from, ci.present ) );
			if( check::is_object( t ) ) {
				state.move_object( t, state.current_sret, value );
				b.CreateRetVoid( );
			} else {
				b.CreateRet( b.CreateLoad( state.llvm_type( t ), value ) );
			}
			return;
		}
		if( name == "swap" ) {
			// Exchanges the bytes, so objects are moved, not copied
			auto const t = f.params[0]->checked_type;
			auto *st = state.llvm_type( t );
			auto *a = state.storage.at( f.params[0].get( ) );
			auto *other = state.storage.at( f.params[1].get( ) );
			if( check::is_array( t ) ) {
				state.require_matching_array_alignment( t, a, other );
			}
			auto *va = state.mark_number( b.CreateLoad( st, a ) );
			auto *vb = state.mark_number( b.CreateLoad( st, other ) );
			(void)state.mark_number( b.CreateStore( vb, a ) );
			(void)state.mark_number( b.CreateStore( va, other ) );
			b.CreateRetVoid( );
			return;
		}
		if( name == "negate" ) {
			// fneg flips the sign of 0.0 and NaN too, which 0.0 - value does not
			auto const t = f.params[0]->checked_type;
			auto *place = state.storage.at( f.params[0].get( ) );
			auto *value = b.CreateLoad( state.llvm_type( t ), place );
			b.CreateStore( check::is_float( t ) ? b.CreateFNeg( value )
			                                    : b.CreateNeg( value ),
			               place );
			b.CreateRetVoid( );
			return;
		}
		auto const op = name == "add_overflows"   ? compile::ArithmeticOp::Add
		                : name == "sub_overflows" ? compile::ArithmeticOp::Subtract
		                : name == "mul_overflows" ? compile::ArithmeticOp::Multiply
		                                          : compile::ArithmeticOp::Divide;
		b.CreateRet( state.arithmetic_overflows(
		  op, f.params[0]->checked_type, func.getArg( 0 ), func.getArg( 1 ) ) );
	}
} // namespace daw::basically::ast
