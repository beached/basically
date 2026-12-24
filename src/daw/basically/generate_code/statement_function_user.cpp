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

#include <llvm/IR/IntrinsicsAArch64.h>
#include <llvm/IR/IntrinsicsX86.h>
#include <llvm/IR/CFG.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/InlineAsm.h>
#include <llvm/IR/Intrinsics.h>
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
		                                       llvm::Value *units, llvm::Value *offset ) {
			auto &b = state.builder;
			state.trap_if( b.CreateICmpUGE( offset, state.array_size( state.text_type( ), units ) ), "utf8.offset" );
			return b.CreateGEP( llvm::Type::getInt8Ty( state.ctx ), state.terminated_data( units ),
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
				auto *remaining = b.CreateSub( state.array_size( state.text_type( ), units ), offset );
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
				auto *size = state.array_size( state.text_type( ), units );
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
				  b.CreateCall( map_function, { state.terminated_data( units ), size, mapped,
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
				b.CreateCall( state.reserve_functions.at( f.params[1]->checked_type ),
				              { units, b.CreateAdd( size, llvm::ConstantInt::get( i64, 4 ) ),
				                state.first_capacity( f.params[1]->checked_type ) } );
				auto *end =
				  b.CreateGEP( llvm::Type::getInt8Ty( ctx ), state.terminated_data( units ), size );
				auto encode = state.module->getOrInsertFunction(
				  "utf8proc_encode_char", llvm::FunctionType::get( i64, { i32, ptr }, false ) );
				auto *count = b.CreateCall( encode, { value( 0 ), end } );
				state.set_array_size( f.params[1]->checked_type, units, b.CreateAdd( size, count ) );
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
		                          ASTNodeStatementFunction const &f, bool new_line ) {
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
			auto store_part = [&]( unsigned n, llvm::Value *from, llvm::Value *count ) {
				auto *p = b.CreateConstInBoundsGEP2_32( parts_type, parts, 0, n );
				b.CreateStore( from, b.CreateStructGEP( part, p, 0 ) );
				b.CreateStore( count, b.CreateStructGEP( part, p, 1 ) );
			};
			if( new_line ) {
				parts = state.create_local( parts_type, "parts" );
				store_part( 1, b.CreateGlobalString( "\n", "newline" ), llvm::ConstantInt::get( i64, 1 ) );
			}
			auto *zero = llvm::ConstantInt::get( i64, 0 );
			auto *start = b.GetInsertBlock( );
			auto *write_some = llvm::BasicBlock::Create( ctx, "write.some", func );
			auto *wrote = llvm::BasicBlock::Create( ctx, "write.wrote", func );
			auto *done = llvm::BasicBlock::Create( ctx, "write.done", func );
			auto *failed = llvm::BasicBlock::Create( ctx, "write.failed", func );
			// The new line is one more unit, so an offset of size still writes it
			auto const is_more = [&]( llvm::Value *at ) {
				return new_line ? b.CreateICmpSLE( at, size ) : b.CreateICmpSLT( at, size );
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
				written = only_reads(
				  b.CreateCall( writev, { file, parts, llvm::ConstantInt::get( i32, 2 ) } ) );
			} else {
				auto write = state.module->getOrInsertFunction(
				  "write", llvm::FunctionType::get( i64, { i32, ptr, i64 }, false ) );
				written = only_reads( b.CreateCall( write, { file, from, left } ) );
			}
			b.CreateCondBr( b.CreateICmpSLT( written, llvm::ConstantInt::get( i64, 1 ) ), failed, wrote );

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
		[[nodiscard]] std::optional<arithmetic_intrinsic_info> arithmetic_intrinsic( std::string_view name ) {
			using compile::ArithmeticOp;
			using compile::OnOverflow;
			constexpr std::pair<std::string_view, ArithmeticOp> ops[] = { { "add_", ArithmeticOp::Add },
			                                                              { "sub_", ArithmeticOp::Subtract },
			                                                              { "mul_", ArithmeticOp::Multiply },
			                                                              { "div_", ArithmeticOp::Divide },
			                                                              { "rem_", ArithmeticOp::Remainder } };
			constexpr std::pair<std::string_view, OnOverflow> modes[] = { { "checked", OnOverflow::Trap },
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

		/// std.math.reciprocal_sqrt_estimate of a Float32 or a vector of them
		[[nodiscard]] llvm::Value *reciprocal_sqrt_estimate( compile::generate_code_state &state,
		                                                     llvm::Value *value ) {
			auto &b = state.builder;
			auto const arch = llvm::Triple( state.module->getTargetTriple( ) ).getArch( );
			bool const is_x86 = arch == llvm::Triple::x86_64;
			if( not is_x86 and arch != llvm::Triple::aarch64 ) {
				auto *root = b.CreateIntrinsic( llvm::Intrinsic::sqrt, { value->getType( ) }, { value } );
				return b.CreateFDiv( llvm::ConstantFP::get( value->getType( ), 1.0 ), root );
			}
			auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( value->getType( ) );
			unsigned const lanes = vector ? vector->getNumElements( ) : 1U;
			// The instruction works on this many lanes
			unsigned const width = is_x86 and state.has_avx and lanes >= 8U ? 8U : 4U;
			auto *part_type = llvm::FixedVectorType::get( b.getFloatTy( ), width );
			auto estimate = [&]( llvm::Value *part ) -> llvm::Value * {
				if( not is_x86 ) {
					return b.CreateIntrinsic( llvm::Intrinsic::aarch64_neon_frsqrte, { part_type }, { part } );
				}
				auto const id = width == 8U ? llvm::Intrinsic::x86_avx_rsqrt_ps_256 : llvm::Intrinsic::x86_sse_rsqrt_ps;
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
					result = b.CreateInsertElement( result, b.CreateExtractElement( part, n ), n );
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
					result = b.CreateInsertElement( result, b.CreateExtractElement( part, n ), first + n );
				}
			}
			return result;
		}

		/// The math and vector intrinsics, on numbers or on each lane of vectors.
		/// Returns false for any other intrinsic
		[[nodiscard]] bool generate_math( compile::generate_code_state &state,
		                                  ASTNodeStatementFunction const &f, llvm::Function &func ) {
			auto &b = state.builder;
			auto const &name = f.intrinsic;
			auto const t = f.params.empty( ) ? nullptr : f.params[0]->checked_type;
			auto arg = [&]( unsigned n ) -> llvm::Value * { return func.getArg( n ); };
			auto give = [&]( llvm::Value *v ) {
				b.CreateRet( v );
				return true;
			};
			auto intrinsic = [&]( llvm::Intrinsic::ID id, std::vector<llvm::Value *> args ) {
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
					return give( name == "reduce_add" ? b.CreateAddReduce( v ) : b.CreateMulReduce( v ) );
				}
				auto *lane = llvm::cast<llvm::FixedVectorType>( v->getType( ) )->getElementType( );
				auto *reduced = name == "reduce_add"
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
					return give( name == "reduce_min" ? b.CreateFPMinimumReduce( v ) : b.CreateFPMaximumReduce( v ) );
				}
				return give( name == "reduce_min" ? b.CreateIntMinReduce( v, is_signed )
				                                  : b.CreateIntMaxReduce( v, is_signed ) );
			}
			if( name == "min" or name == "max" ) {
				bool const is_min = name == "min";
				auto const id = is_float  ? ( is_min ? llvm::Intrinsic::minimum : llvm::Intrinsic::maximum )
				                : is_signed ? ( is_min ? llvm::Intrinsic::smin : llvm::Intrinsic::smax )
				                            : ( is_min ? llvm::Intrinsic::umin : llvm::Intrinsic::umax );
				return intrinsic( id, { arg( 0 ), arg( 1 ) } );
			}
			if( auto const known = arithmetic_intrinsic( name ); known ) {
				return give( state.integer_arithmetic( known->op, known->mode, t, arg( 0 ), arg( 1 ) ) );
			}
			if( name == "count_ones" ) {
				return give( b.CreateZExtOrTrunc( b.CreateUnaryIntrinsic( llvm::Intrinsic::ctpop, arg( 0 ) ), func.getReturnType( ) ) );
			}
			if( name == "count_leading_zeros" or name == "count_trailing_zeros" ) {
				// The width for a 0
				auto const id = name == "count_leading_zeros" ? llvm::Intrinsic::ctlz : llvm::Intrinsic::cttz;
				return give( b.CreateZExtOrTrunc( b.CreateBinaryIntrinsic( id, arg( 0 ), b.getFalse( ) ), func.getReturnType( ) ) );
			}
			if( name == "reverse_bits" ) {
				return intrinsic( llvm::Intrinsic::bitreverse, { arg( 0 ) } );
			}
			if( name == "swap_bytes" ) {
				return arg( 0 )->getType( )->getScalarType( )->isIntegerTy( 8 ) ? give( arg( 0 ) ) : intrinsic( llvm::Intrinsic::bswap, { arg( 0 ) } );
			}
			if( name == "as_unsigned" or name == "as_signed" ) {
				return give( arg( 0 ) );
			}
			// How far to move the bits, of the value's type.  A vector's lanes can each
			// have their own
			auto count_for = [&]( llvm::Value *value ) {
				auto *type = value->getType( );
				auto *count = b.CreateSExtOrTrunc( arg( 1 ), arg( 1 )->getType( )->isVectorTy( ) ? type : type->getScalarType( ) );
				if( auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( type ); vector and not count->getType( )->isVectorTy( ) ) {
					return b.CreateVectorSplat( vector->getNumElements( ), count );
				}
				return count;
			};
			if( name == "rotate_left" or name == "rotate_right" ) {
				// A funnel shift takes the count modulo the width, a power of 2
				auto *count = count_for( arg( 0 ) );
				return intrinsic( name == "rotate_left" ? llvm::Intrinsic::fshl : llvm::Intrinsic::fshr,
				                  { arg( 0 ), arg( 0 ), count } );
			}
			if( name == "shl_wrapped" or name == "shr_wrapped" ) {
				auto *type = arg( 0 )->getType( );
				auto *count = b.CreateAnd( count_for( arg( 0 ) ),
				                           llvm::ConstantInt::get( type, type->getScalarSizeInBits( ) - 1U ) );
				return give( name == "shl_wrapped" ? b.CreateShl( arg( 0 ), count )
				             : is_signed           ? b.CreateAShr( arg( 0 ), count )
				                                   : b.CreateLShr( arg( 0 ), count ) );
			}
			if( name == "keep_bits" ) {
				auto *type = state.llvm_type( f.params[1]->checked_type );
				auto *from = b.CreateLoad( state.llvm_type( t ), state.storage.at( f.params[0].get( ) ) );
				b.CreateStore( b.CreateIntCast( from, type, is_signed ), state.storage.at( f.params[1].get( ) ) );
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
				return intrinsic( llvm::Intrinsic::fma, { arg( 0 ), arg( 1 ), arg( 2 ) } );
			}
			if( name == "select" ) {
				return give( b.CreateSelect( arg( 0 ), arg( 1 ), arg( 2 ) ) );
			}
			if( name == "any" ) {
				return give( b.CreateOrReduce( arg( 0 ) ) );
			}
			if( name == "all" ) {
				return give( b.CreateAndReduce( arg( 0 ) ) );
			}
			if( name == "bits" ) {
				auto *mask = arg( 0 );
				auto const lanes = llvm::cast<llvm::FixedVectorType>( mask->getType( ) )->getNumElements( );
				if( state.module->getDataLayout( ).isBigEndian( ) ) {
					// Lane 0 would be the highest bit
					mask = b.CreateVectorReverse( mask );
				}
				return give( b.CreateZExt( b.CreateBitCast( mask, b.getIntNTy( lanes ) ), b.getInt64Ty( ) ) );
			}
			if( name == "store" ) {
				auto const array_t = f.params[1]->checked_type;
				state.store_lanes( array_t, state.storage.at( f.params[1].get( ) ), arg( 2 ), arg( 0 ) );
				b.CreateRetVoid( );
				return true;
			}
			return false;
		}

		/// kernel reads them from, and the result comes back in one
		void generate_syscall( compile::generate_code_state &state, llvm::Function &func ) {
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
					constraints = "={rax},{rax},{rdi},{rsi},{rdx},{r10},{r8},{r9},~{rcx},~{r11},~{memory}";
				} else if( arch == llvm::Triple::aarch64 ) {
					instruction = "svc #0";
					constraints = "={x0},{x8},{x0},{x1},{x2},{x3},{x4},{x5},~{memory}";
				} else if( arch == llvm::Triple::riscv64 ) {
					instruction = "ecall";
					constraints = "={x10},{x17},{x10},{x11},{x12},{x13},{x14},{x15},~{memory}";
				}
			}
			if( instruction.empty( ) ) {
				// Using it is an error, which is found once it is known whether
				// main reaches it
				state.unsupported.emplace_back(
				  &func, std::format( "std.sys.syscall is not supported for {}; it is for Linux on "
				                      "x86-64, AArch64 and RISC-V 64",
				                      triple.str( ) ) );
				b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				b.CreateUnreachable( );
				return;
			}
			auto *i64 = b.getInt64Ty( );
			auto *type = llvm::FunctionType::get( i64, std::vector<llvm::Type *>( 7, i64 ), false );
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
		void generate_asm( compile::generate_code_state &state, ASTNodeStatementFunction const &f,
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
			auto *result_type = output_types.empty( )       ? b.getVoidTy( )
			                    : output_types.size( ) == 1 ? output_types[0]
			                                                : llvm::StructType::get( state.ctx, output_types );
			auto *type = llvm::FunctionType::get( result_type, input_types, false );
			if( auto error = llvm::InlineAsm::verify( type, f.asm_constraints ); error ) {
				impl::do_error( std::format( "An ASM statement's constraints \"{}\" are not valid: {}",
				                             f.asm_constraints, llvm::toString( std::move( error ) ) ) );
			}
			auto *assembly = llvm::InlineAsm::get( type, f.asm_template, f.asm_constraints, true );
			auto *result = b.CreateCall( type, assembly, inputs );
			std::size_t output = 0;
			for( auto const &p : f.params ) {
				if( not p->is_mutable ) {
					continue;
				}
				auto const t = p->checked_type;
				llvm::Value *value =
				  output_types.size( ) == 1 ? static_cast<llvm::Value *>( result )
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
		[[nodiscard]] llvm::StructType *task_outcome( compile::generate_code_state &state, check::TypePtr result ) {
			return llvm::StructType::get( state.ctx, { state.error_type( ), state.llvm_type( result ) } );
		}

		/// The function the runtime library calls for a task.  Its second argument
		/// says what to do, see operation in runtime/basically_tasks.cpp
		[[nodiscard]] llvm::Function *task_entry( compile::generate_code_state &state,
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
			  llvm::FunctionType::get( b.getVoidTy( ), { b.getPtrTy( ), b.getInt32Ty( ) }, false ),
			  llvm::Function::InternalLinkage, "task.entry " + callable->display_name( ), state.module.get( ) );
			auto *block = fn->getArg( 0 );
			auto new_block = [&]( char const *name ) { return llvm::BasicBlock::Create( ctx, name, fn ); };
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
				args.push_back( state.passes_param_by_value( adapter, *adapter.params[0] )
				                  ? state.load_register_object( callable, object )
				                  : object );
			}
			if( state.can_throw( adapter ) ) {
				args.push_back( error );
			}
			llvm::Value *given = b.CreateCall( state.functions.at( &adapter ), args );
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
			b.CreateCondBr( b.CreateIsNotNull( b.CreateLoad( b.getInt64Ty( ), state.error_tag( error ) ) ), failed, ok );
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

		/// Moves the callable into a new task, which is not started yet
		void generate_task_new( compile::generate_code_state &state, ASTNodeStatementFunction const &f ) {
			auto &b = state.builder;
			auto const &param = *f.params[0];
			auto const &adapter = *static_cast<ASTNodeStatementFunctionUser const *>( param.callback_adapter );
			auto const &ci = state.class_info( param.checked_type );
			auto *from = state.storage.at( &param );
			auto const callable = ci.maybe->checked_type;
			auto *block_type = llvm::StructType::get(
			  state.ctx, { state.error_type( ), state.llvm_type( adapter.checked_result_type ),
			               state.llvm_type( callable ) } );
			auto const *outcome = state.module->getDataLayout( ).getStructLayout(
			  task_outcome( state, adapter.checked_result_type ) );
			daw_fail_if( state.module->getDataLayout( ).getStructLayout( block_type )->getElementOffset( 1 ) !=
			               outcome->getElementOffset( 1 ),
			             "Unexpected layout of a task" );
			auto *ptr = b.getPtrTy( );
			auto *i64 = b.getInt64Ty( );
			auto make = state.module->getOrInsertFunction( "basically_task_new",
			                                               llvm::FunctionType::get( ptr, { ptr, i64, i64 }, false ) );
			auto find = state.module->getOrInsertFunction( "basically_task_block",
			                                               llvm::FunctionType::get( ptr, { ptr }, false ) );
			auto const &layout = state.module->getDataLayout( );
			auto *task = b.CreateCall( make, { task_entry( state, adapter, block_type ),
			                                   b.getInt64( layout.getTypeAllocSize( block_type ).getFixedValue( ) ),
			                                   b.getInt64( layout.getABITypeAlign( block_type ).value( ) ) } );
			auto *block = b.CreateCall( find, { task } );
			auto *object = b.CreateStructGEP( block_type, block, 2 );
			auto *value = state.member_address( from, ci.maybe );
			if( check::is_object( callable ) ) {
				state.move_object( callable, object, value );
			} else {
				b.CreateStore( b.CreateLoad( state.llvm_type( callable ), value ), object );
			}
			b.CreateStore( b.getFalse( ), state.member_address( from, ci.present ) );
			b.CreateRet( task );
		}

		/// Waits for a task, frees it, and gives its result or throws its error
		void generate_task_take( compile::generate_code_state &state, ASTNodeStatementFunctionUser const &f ) {
			auto &b = state.builder;
			auto const &param = *f.params[0];
			auto const &ci = state.class_info( param.checked_type );
			auto *place = state.member_address( state.storage.at( &param ), ci.members[0] );
			auto const t = f.checked_result_type;
			auto *ptr = b.getPtrTy( );
			auto runtime = [&]( char const *name, llvm::Type *result ) {
				return state.module->getOrInsertFunction( name, llvm::FunctionType::get( result, { ptr }, false ) );
			};
			auto *task = b.CreateLoad( ptr, place, "task" );
			// The Task's destructor then has nothing to do
			b.CreateStore( llvm::ConstantPointerNull::get( ptr ), place );
			b.CreateCall( runtime( "basically_task_wait", b.getVoidTy( ) ), { task } );
			auto *block = b.CreateCall( runtime( "basically_task_block", ptr ), { task } );
			auto free_task = runtime( "basically_task_free", b.getVoidTy( ) );
			auto *outcome = task_outcome( state, t );
			if( state.can_throw( f ) ) {
				auto *func = b.GetInsertBlock( )->getParent( );
				auto *failed = llvm::BasicBlock::Create( state.ctx, "failed", func );
				auto *ok = llvm::BasicBlock::Create( state.ctx, "ok", func );
				auto *error = b.CreateStructGEP( outcome, block, 0, "error" );
				b.CreateCondBr( b.CreateIsNotNull( b.CreateLoad( b.getInt64Ty( ), state.error_tag( error ) ) ), failed,
				                ok );
				b.SetInsertPoint( failed );
				b.CreateMemCpy( state.current_error_slot( ), llvm::Align( 8 ), error, llvm::Align( 8 ),
				                llvm::ConstantExpr::getSizeOf( state.error_type( ) ) );
				b.CreateCall( free_task, { task } );
				state.give_error( );
				b.SetInsertPoint( ok );
			}
			auto *value = b.CreateStructGEP( outcome, block, 1, "result" );
			if( check::is_object( t ) ) {
				if( state.passes_result( f ) ) {
					state.move_object( t, state.current_sret, value );
				}
				b.CreateCall( free_task, { task } );
				state.give_result( nullptr );
			} else {
				auto *result = b.CreateLoad( state.llvm_type( t ), value );
				b.CreateCall( free_task, { task } );
				state.give_result( result );
			}
		}

		/// The body of a DECLAREd INTRINSIC.  The checking pass has checked its
		/// signature
		void generate_intrinsic( compile::generate_code_state &state,
		                         ASTNodeStatementFunction const &f,
		                         llvm::Function &func ) {
			auto &b = state.builder;
			std::string_view const name = f.intrinsic;
			if( state.evaluating and ( name == "write_line" or name == "write_units" or name == "syscall" or
			                           name == "asm" or name == "array_address" or name == "task_new" or
			                           name == "task_take" ) ) {
				state.forbidden( name == "task_new" or name == "task_take" ? std::string( "it uses a task" )
				                 : name == "syscall" ? std::string( "it makes a system call" )
				                 : name == "asm"   ? std::string( "it runs assembly" )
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
					auto const units = state.units_of( state.storage.at( f.params[0].get( ) ) );
					auto handler = state.module->getOrInsertFunction(
					  "basically_ctfe_error",
					  llvm::FunctionType::get( b.getVoidTy( ), { b.getPtrTy( ), b.getInt64Ty( ) }, false ) );
					b.CreateCall( handler, { units.data, units.size } );
				} else {
					auto const units = state.units_of( state.storage.at( f.params[0].get( ) ) );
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
				state.trap_with( std::format( "{} %lld out of range for size %lld", name.substr( 5 ) ),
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
					auto const units = state.units_of( state.storage.at( f.params[0].get( ) ) );
					if( state.evaluating ) {
						auto handler = state.module->getOrInsertFunction(
						  "basically_ctfe_violation",
						  llvm::FunctionType::get( b.getVoidTy( ), { b.getPtrTy( ), b.getInt64Ty( ) }, false ) );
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
				auto *element_size = llvm::ConstantExpr::getSizeOf( state.llvm_type( state.element_of( t ) ) );
				b.CreateMemMove( func.getArg( 1 ), llvm::MaybeAlign( ), state.array_data( t, values ), llvm::MaybeAlign( ),
				                 b.CreateMul( state.array_size( t, values ), element_size ) );
				b.CreateRetVoid( );
				return;
			}
			if( name == "bit_cast" or name == "read_as" or name == "write_as" ) {
				state.generate_plain( static_cast<ASTNodeStatementFunctionUser const &>( f ), func );
				return;
			}
			if( name == "handle_store" ) {
				// The memory need not be aligned, and can be used as any type
				auto const t = f.params[1]->checked_type;
				auto *value = check::is_object( t )
				                ? b.CreateLoad( state.llvm_type( t ), state.storage.at( f.params[1].get( ) ) )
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
				state.trap_if( b.CreateOr( b.CreateICmpUGT( first, limit ), b.CreateICmpUGT( limit, size ) ),
				               "array.promise", "will_write_promise requires 0 <= first <= limit <= size()" );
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
				b.CreateRet( state.array_data( f.params[0]->checked_type, state.storage.at( f.params[0].get( ) ) ) );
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
				b.CreateRet( state.buffer_alignment( t, state.storage.at( f.params[0].get( ) ) ) );
				return;
			}
			if( name == "borrow_units" ) {
				// An array with a capacity of 0 owns nothing.  The units are constant
				state.store_array( state.current_sret, func.getArg( 1 ), func.getArg( 2 ), b.getInt64( 0 ) );
				b.CreateRetVoid( );
				return;
			}
			if( name == "handle_offset" ) {
				b.CreateRet( b.CreateGEP( b.getInt8Ty( ), func.getArg( 0 ), func.getArg( 1 ) ) );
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
			if( name.starts_with( "llvm." ) or name == "target_has" or name == "shuffle" ) {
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
				b.CreateRet( b.CreatePtrToInt( state.array_data( t, values ), b.getInt64Ty( ) ) );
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
			if( name == "task_new" ) {
				generate_task_new( state, f );
				return;
			}
			if( name == "task_take" ) {
				generate_task_take( state, dynamic_cast<ASTNodeStatementFunctionUser const &>( f ) );
				return;
			}
			if( name == "has_boxed" ) {
				b.CreateRet( state.has_maybe( state.class_info( f.params[0]->checked_type ),
				                              state.storage.at( f.params[0].get( ) ) ) );
				return;
			}
			if( name == "view_at" ) {
				auto const &vci = state.class_info( f.params[0]->checked_type );
				auto *view_slot = state.storage.at( f.params[0].get( ) );
				auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
				auto *target_ptr = b.CreateLoad( ptr_ty, state.member_address( view_slot, vci.members[0] ), "view.target" );
				auto *idx = b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.idx" );
				auto const elem_t = vci.view_element_type;
				if( vci.is_contiguous_view ) {
					auto *elem_ptr = state.element_at( vci.viewed_type, target_ptr, idx );
					if( check::is_object( elem_t ) ) {
						state.copy_object( elem_t, state.current_sret, elem_ptr );
						b.CreateRetVoid( );
					} else {
						b.CreateRet( b.CreateLoad( state.llvm_type( elem_t ), elem_ptr ) );
					}
					return;
				}
				auto *start = b.CreateLoad( b.getInt64Ty( ), state.member_address( view_slot, vci.members[1] ), "view.start" );
				auto *abs_idx = b.CreateAdd( start, idx );
				if( check::is_object( elem_t ) ) {
					(void)state.call_with( *vci.view_getter, { abs_idx }, target_ptr, state.current_sret );
					b.CreateRetVoid( );
				} else {
					b.CreateRet( state.call_with( *vci.view_getter, { abs_idx }, target_ptr, nullptr ) );
				}
				return;
			}
			if( name == "view_set" ) {
				auto const &vci = state.class_info( f.params[0]->checked_type );
				auto *view_slot = state.storage.at( f.params[0].get( ) );
				auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
				auto *target_ptr = b.CreateLoad( ptr_ty, state.member_address( view_slot, vci.members[0] ), "view.target" );
				auto *idx = b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.idx" );
				auto const elem_t = vci.view_element_type;
				auto *val_slot = state.storage.at( f.params[2].get( ) );
				if( vci.is_contiguous_view ) {
					auto *elem_ptr = state.element_at( vci.viewed_type, target_ptr, idx );
					if( check::is_object( elem_t ) ) {
						state.destroy_object( elem_t, elem_ptr );
						state.copy_object( elem_t, elem_ptr, val_slot );
					} else {
						b.CreateStore( b.CreateLoad( state.llvm_type( elem_t ), val_slot ), elem_ptr );
					}
					b.CreateRetVoid( );
					return;
				}
				auto *start = b.CreateLoad( b.getInt64Ty( ), state.member_address( view_slot, vci.members[1] ), "view.start" );
				auto *abs_idx = b.CreateAdd( start, idx );
				auto *val_arg = check::passed_by_pointer( elem_t )
				                  ? val_slot
				                  : b.CreateLoad( state.llvm_type( elem_t ), val_slot );
				(void)state.call_with( *vci.view_setter, { abs_idx, val_arg }, target_ptr, nullptr );
				b.CreateRetVoid( );
				return;
			}
			if( name == "make_mutable_view" ) {
				auto const &vci = state.class_info( f.checked_result_type );
				auto *data = b.CreateLoad( b.getPtrTy( ), state.storage.at( f.params[0].get( ) ), "view.base" );
				auto *start = b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.start" );
				auto *count = b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[2].get( ) ), "view.count" );
				auto *start_ptr = state.element_at( vci.viewed_type, data, start );
				b.CreateStore( start_ptr, state.member_address( state.current_sret, vci.members[0] ) );
				b.CreateStore( count, state.member_address( state.current_sret, vci.members[1] ) );
				b.CreateRetVoid( );
				return;
			}
			if( name == "view_advance" ) {
				auto const &vci = state.class_info( f.params[0]->checked_type );
				auto *view_slot = state.storage.at( f.params[0].get( ) );
				auto *n = b.CreateLoad( b.getInt64Ty( ), state.storage.at( f.params[1].get( ) ), "view.n" );
				if( vci.is_contiguous_view ) {
					auto *ptr_ty = llvm::PointerType::getUnqual( state.ctx );
					auto *target_slot = state.member_address( view_slot, vci.members[0] );
					auto *data = b.CreateLoad( ptr_ty, target_slot, "view.data" );
					b.CreateStore( state.element_at( vci.viewed_type, data, n ), target_slot );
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
				b.CreateStore( check::is_float( t ) ? b.CreateFNeg( value ) : b.CreateNeg( value ),
				               place );
				b.CreateRetVoid( );
				return;
			}
			auto const op = name == "add_overflows"   ? compile::ArithmeticOp::Add
			                : name == "sub_overflows" ? compile::ArithmeticOp::Subtract
			                : name == "mul_overflows" ? compile::ArithmeticOp::Multiply
			                                          : compile::ArithmeticOp::Divide;
			b.CreateRet(
			  state.arithmetic_overflows( op, f.params[0]->checked_type, func.getArg( 0 ), func.getArg( 1 ) ) );
		}

		/// How C passes or gives a struct by value, which depends on the target
		struct c_struct_passing {
			/// In memory: a pointer to a copy is passed, and a result is written
			/// through a pointer the caller passes
			bool in_memory = false;
			/// For in_memory parameters: x86-64 passes the copy on the stack
			/// (byval), and AArch64 passes a pointer to a copy the caller makes
			bool byval = false;
			/// Otherwise the types of the registers, which hold the struct's bytes
			/// in order.  On x86-64 each is a parameter of its own; on AArch64 there
			/// is one, which LLVM puts in consecutive registers
			std::vector<llvm::Type *> parts{ };
		};

		/// The scalar members of a struct, at their offsets, with those of the
		/// structs in it
		void struct_leaves( llvm::DataLayout const &layout, llvm::Type *t, std::uint64_t base,
		                    std::vector<std::pair<std::uint64_t, llvm::Type *>> &leaves ) {
			if( auto *st = llvm::dyn_cast<llvm::StructType>( t ); st ) {
				auto const *sl = layout.getStructLayout( st );
				for( unsigned n = 0; n < st->getNumElements( ); ++n ) {
					struct_leaves( layout, st->getElementType( n ), base + sl->getElementOffset( n ),
					               leaves );
				}
			} else if( auto *at = llvm::dyn_cast<llvm::ArrayType>( t ); at ) {
				auto const size = layout.getTypeAllocSize( at->getElementType( ) );
				for( std::uint64_t n = 0; n < at->getNumElements( ); ++n ) {
					struct_leaves( layout, at->getElementType( ), base + n * size, leaves );
				}
			} else {
				leaves.emplace_back( base, t );
			}
		}

		/// The C rules for a struct passed or given by value, for the targets
		/// that have them: x86-64 other than Windows, and AArch64
		[[nodiscard]] std::optional<c_struct_passing>
		classify_struct( compile::generate_code_state &state, llvm::StructType *st ) {
			auto &ctx = state.ctx;
			auto const &layout = state.module->getDataLayout( );
			auto const triple = llvm::Triple( state.module->getTargetTriple( ) );
			auto const size = layout.getTypeAllocSize( st ).getFixedValue( );
			auto leaves = std::vector<std::pair<std::uint64_t, llvm::Type *>>( );
			struct_leaves( layout, st, 0, leaves );
			auto result = c_struct_passing( );
			if( triple.getArch( ) == llvm::Triple::x86_64 and not triple.isOSWindows( ) ) {
				// Up to 16 bytes go in registers, an 8 bytes at a time: an SSE one
				// when all of its members are floats, and an integer one otherwise
				if( size > 16 ) {
					result.in_memory = true;
					result.byval = true;
					return result;
				}
				for( std::uint64_t begin = 0; begin < size; begin += 8 ) {
					auto const bytes = std::min<std::uint64_t>( 8, size - begin );
					auto floats = std::vector<llvm::Type *>( );
					bool all_floats = true;
					for( auto const &[offset, t] : leaves ) {
						if( offset >= begin and offset < begin + 8 ) {
							if( t->isFloatingPointTy( ) ) {
								floats.push_back( t );
							} else {
								all_floats = false;
							}
						}
					}
					if( all_floats and floats.size( ) == 2 ) {
						result.parts.push_back( llvm::FixedVectorType::get( floats[0], 2 ) );
					} else if( all_floats and floats.size( ) == 1 ) {
						result.parts.push_back( floats[0] );
					} else {
						result.parts.push_back(
						  llvm::IntegerType::get( ctx, static_cast<unsigned>( bytes * 8 ) ) );
					}
				}
				return result;
			}
			if( triple.isAArch64( ) ) {
				// Up to 4 floats of one type go in consecutive float registers
				bool const same_floats =
				  not leaves.empty( ) and leaves.size( ) <= 4 and
				  std::all_of( leaves.begin( ), leaves.end( ), [&]( auto const &leaf ) {
					  return leaf.second->isFloatingPointTy( ) and leaf.second == leaves[0].second;
				  } );
				if( same_floats ) {
					result.parts.push_back( llvm::ArrayType::get( leaves[0].second, leaves.size( ) ) );
				} else if( size <= 8 ) {
					result.parts.push_back( llvm::Type::getInt64Ty( ctx ) );
				} else if( size <= 16 ) {
					result.parts.push_back( llvm::ArrayType::get( llvm::Type::getInt64Ty( ctx ), 2 ) );
				} else {
					result.in_memory = true;
				}
				return result;
			}
			return std::nullopt;
		}

		/// Room for a struct's bytes, and the registers that hold them, which
		/// can be more
		[[nodiscard]] llvm::Value *register_room( compile::generate_code_state &state,
		                                          std::uint64_t size ) {
			auto *room = state.create_local(
			  llvm::ArrayType::get( llvm::Type::getInt8Ty( state.ctx ), std::max<std::uint64_t>( size, 16 ) ),
			  "registers" );
			room->setAlignment( llvm::Align( 16 ) );
			return room;
		}

		/// The body of a DECLAREd LIB function: a call of the C function with the
		/// parameters converted to what C expects
		void generate_foreign( compile::generate_code_state &state,
		                       ASTNodeStatementFunctionUser const &f ) {
			auto &b = state.builder;
			// Only the runtime library's functions, which only work out values, and
			// those the prelude's String keeps its text with can run while compiling
			bool const for_text = ast::is_system( f.file ) and
			                      ( f.name == "__Malloc" or f.name == "__Realloc" or f.name == "__Free" );
			if( state.evaluating and f.foreign_library != "basically_runtime" and not for_text ) {
				state.stop_evaluation(
				  std::format( "it calls the LIB function {} from \"{}\"", f.foreign_name, f.foreign_library ), true,
				  true );
				b.CreateUnreachable( );
				return;
			}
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
				case check::TypeKind::Enum:
					return info.bits >= 32U                 ? llvm::Attribute::None
					       : check::lane_is_signed( t ) ? llvm::Attribute::SExt
					                                    : llvm::Attribute::ZExt;
				case check::TypeKind::Float:
				case check::TypeKind::CodePoint:
				case check::TypeKind::Handle:
				case check::TypeKind::Array:
				case check::TypeKind::FixedArray:
				case check::TypeKind::Class:
				case check::TypeKind::Any:
				case check::TypeKind::Vector:
					return llvm::Attribute::None;
				}
				return llvm::Attribute::None;
			};
			auto *i64 = llvm::Type::getInt64Ty( state.ctx );
			auto *ptr = llvm::PointerType::getUnqual( state.ctx );
			auto const units_t = state.text_type( );
			auto types = std::vector<llvm::Type *>( );
			auto values = std::vector<llvm::Value *>( );
			auto extensions = std::vector<llvm::Attribute::AttrKind>( );
			/// A size as the integer type t, which it must fit in
			auto narrow = [&]( llvm::Value *size, check::TypePtr t ) -> llvm::Value * {
				auto const info = check::get_type_info( t );
				auto const bits = info.kind == check::TypeKind::SignedInteger ? info.bits - 1U
				                                                              : info.bits;
				if( bits < 63U ) {
					auto const most = ( std::uint64_t{ 1 } << bits ) - 1U;
					state.trap_if( b.CreateICmpUGT( size, llvm::ConstantInt::get( i64, most ) ),
					               "length.range" );
				}
				return b.CreateTrunc( size, state.llvm_type( t ) );
			};
			/// The number of elements of an array, or units of a CString, which
			/// C is given as its LENGTH
			auto length_of = [&]( ASTNodeStatementFunctionParam const &p ) {
				auto *place = state.storage.at( &p );
				if( p.is_c_string ) {
					return state.units_of( place ).size;
				}
				return state.array_size( p.checked_type, place );
			};
			/// A MUTABLE CString: the units C writes into, sized to its capacity,
			/// which are decoded into the String after the call
			struct written_text {
				ASTNodeStatementFunctionParam const *param;
				llvm::Value *units;
				llvm::Value *capacity;
			};
			auto written = std::vector<written_text>( );
			// Char8[] copies to destroy after the call
			auto copies = std::vector<llvm::Value *>( );
			// Attributes of C's parameters, by index: byval and sret
			auto attributes = std::vector<std::pair<unsigned, llvm::Attribute>>( );
			auto const result_t = f.checked_result_type;
			// A LAYOUT C class C gives by value.  A CString is a String here, so not one
			auto const *struct_result =
			  result_t and check::is_class( result_t ) and not f.foreign_c_string_result
			    ? llvm::cast<llvm::StructType>( state.llvm_type( result_t ) )
			    : nullptr;
			auto unsupported_target = [&]( std::string_view what ) {
				impl::do_error( std::format( "DECLARE FUNCTION {}: {} by value is not supported for {} "
				                             "yet",
				                             f.name, what,
				                             llvm::Triple( state.module->getTargetTriple( ) ).str( ) ) );
			};
			auto result_passing = std::optional<c_struct_passing>( );
			if( struct_result ) {
				result_passing =
				  classify_struct( state, const_cast<llvm::StructType *>( struct_result ) );
				if( not result_passing ) {
					unsupported_target( "giving a class" );
				}
				if( result_passing->in_memory ) {
					// The caller's storage for the result, which is new
					attributes.emplace_back(
					  0U, llvm::Attribute::getWithStructRetType(
					        state.ctx, const_cast<llvm::StructType *>( struct_result ) ) );
					values.push_back( state.current_sret );
					types.push_back( ptr );
					extensions.push_back( llvm::Attribute::None );
				}
			}
			// The position among C's parameters, as declared: a struct passed in
			// registers can be more than one of LLVM's
			std::size_t position = 0;
			auto next_length = f.foreign_lengths.begin( );
			auto add_lengths = [&] {
				while( next_length != f.foreign_lengths.end( ) and next_length->position == position ) {
					values.push_back( narrow( length_of( *next_length->of ), next_length->type ) );
					types.push_back( values.back( )->getType( ) );
					extensions.push_back( extend( next_length->type ) );
					++next_length;
					++position;
				}
			};
			for( auto const &p : f.params ) {
				add_lengths( );
				++position;
				auto const t = p->checked_type;
				auto *place = state.storage.at( p.get( ) );
				auto extension = llvm::Attribute::None;
				if( p->callback_adapter ) {
					// A pointer to the C function that calls the callable, which
					// holds nothing.  Errors cannot pass through C
					auto const *user = static_cast<ASTNodeStatementFunctionUser const *>( p->callback_adapter );
					auto const &adapter = *user;
					if( state.can_throw( *user ) ) {
						impl::do_error( std::format( "DECLARE FUNCTION {}: the {} given for the CFUNCTION {} can "
						                             "throw, and an error cannot pass through C.  Catch its errors "
						                             "in the callable",
						                             f.name, p->checked_type->display_name( ), p->name ) );
					}
					auto *fn = state.functions.at( user );
					// C extends narrow integers, and expects them extended
					if( auto const r = adapter.checked_result_type; r ) {
						if( auto const e = extend( r ); e != llvm::Attribute::None ) {
							fn->addRetAttr( e );
						}
					}
					for( unsigned n = 0; n < adapter.params.size( ); ++n ) {
						if( auto const e = extend( adapter.params[n]->checked_type ); e != llvm::Attribute::None ) {
							fn->addParamAttr( n, e );
						}
					}
					values.push_back( fn );
				} else if( p->by_value ) {
					auto *st = llvm::cast<llvm::StructType>( state.llvm_type( t ) );
					auto passing = classify_struct( state, st );
					if( not passing ) {
						unsupported_target( "passing a class" );
					}
					auto const size = state.module->getDataLayout( ).getTypeAllocSize( st ).getFixedValue( );
					auto const align = std::max<std::uint64_t>(
					  8, state.module->getDataLayout( ).getABITypeAlign( st ).value( ) );
					if( passing->in_memory and passing->byval ) {
						// The copy on the stack is aligned to at least 8, as clang does
						auto const index = static_cast<unsigned>( values.size( ) );
						attributes.emplace_back( index, llvm::Attribute::getWithByValType( state.ctx, st ) );
						attributes.emplace_back(
						  index, llvm::Attribute::getWithAlignment( state.ctx, llvm::Align( align ) ) );
						values.push_back( place );
					} else if( passing->in_memory ) {
						auto *copy = state.create_local( st, "copy" );
						b.CreateMemCpy( copy, llvm::MaybeAlign( ), place, llvm::MaybeAlign( ), size );
						values.push_back( copy );
					} else {
						// The bytes are copied first, as the registers can hold more
						auto *room = register_room( state, size );
						b.CreateMemCpy( room, llvm::MaybeAlign( 16 ), place, llvm::MaybeAlign( ), size );
						std::uint64_t offset = 0;
						for( std::size_t n = 0; n < passing->parts.size( ); ++n ) {
							auto *part = passing->parts[n];
							if( auto *floats = llvm::dyn_cast<llvm::ArrayType>( part );
							    floats and floats->getElementType( )->isFloatingPointTy( ) ) {
								// Floats in consecutive registers, which on the stack, when
								// the registers run out, are aligned to at least 8
								attributes.emplace_back(
								  static_cast<unsigned>( values.size( ) ),
								  llvm::Attribute::getWithStackAlignment( state.ctx, llvm::Align( align ) ) );
							}
							values.push_back( b.CreateLoad(
							  part, b.CreateConstInBoundsGEP1_64( b.getInt8Ty( ), room, offset ) ) );
							offset += 8;
							if( n + 1 < passing->parts.size( ) ) {
								types.push_back( part );
								extensions.push_back( llvm::Attribute::None );
							}
						}
					}
				} else if( p->is_c_string and p->is_mutable ) {
					// New units of the capacity, all 0, for C to write into
					auto *given = b.CreateLoad( state.llvm_type( p->capacity->checked_type ),
					                            state.storage.at( p->capacity ) );
					auto *capacity = check::is_signed_integer( p->capacity->checked_type )
					                   ? b.CreateSExtOrTrunc( given, i64 )
					                   : b.CreateZExtOrTrunc( given, i64 );
					state.trap_if( b.CreateICmpSLT( capacity, llvm::ConstantInt::get( i64, 0 ) ),
					               "capacity.negative" );
					auto *units = state.create_local( state.llvm_type( units_t ), "written" );
					b.CreateStore( llvm::Constant::getNullValue( state.llvm_type( units_t ) ), units );
					b.CreateCall( state.resize_functions.at( units_t ), { units, capacity } );
					written.push_back( { p.get( ), units, capacity } );
					values.push_back( state.terminated_data( units ) );
				} else if( p->is_c_string ) {
					// The String's own units.  A U+0000 in them would end the text early
					auto const units = state.units_of( place );
					auto *text = units.data;
					auto strlen_fn = state.module->getOrInsertFunction(
					  "strlen", llvm::FunctionType::get( i64, { text->getType( ) }, false ) );
					state.trap_if( b.CreateICmpNE( b.CreateCall( strlen_fn, { text } ),
					                               units.size ),
					               "cstring.zero" );
					values.push_back( text );
				} else if( check::is_array( t ) ) {
					// A pointer to the first element
					if( p->is_mutable ) {
						state.own_elements( t, place );
					}
					auto *data = state.array_data( t, place );
					if( not p->is_mutable and t == units_t and not ast::is_system( f.file ) ) {
						// C is given text that ends in a 0, which part of an array does
						// not, so that is copied.  The prelude's give C the size
						auto *copy = state.create_local( state.llvm_type( units_t ), "copy" );
						b.CreateStore( llvm::Constant::getNullValue( state.llvm_type( units_t ) ), copy );
						auto *fn = b.GetInsertBlock( )->getParent( );
						auto *before = b.GetInsertBlock( );
						auto *is_view = llvm::BasicBlock::Create( state.ctx, "view", fn );
						auto *ready = llvm::BasicBlock::Create( state.ctx, "units", fn );
						b.CreateCondBr( b.CreateICmpSLT( state.array_capacity( t, place ), b.getInt64( 0 ) ), is_view,
						                ready );
						b.SetInsertPoint( is_view );
						state.copy_object( t, copy, place );
						auto *copied = state.array_data( t, copy );
						auto *made = b.GetInsertBlock( );
						b.CreateBr( ready );
						b.SetInsertPoint( ready );
						auto *either = b.CreatePHI( b.getPtrTy( ), 2, "units" );
						either->addIncoming( data, before );
						either->addIncoming( copied, made );
						data = either;
						copies.push_back( copy );
					}
					values.push_back( data );
				} else if( p->is_mutable or check::is_class( t ) or check::is_fixed_array( t ) ) {
					// A class is passed as a pointer to it: const T * when read-only.  A
					// fixed array as a pointer to its first element, as C passes one
					values.push_back( place );
				} else {
					values.push_back( b.CreateLoad( state.llvm_type( t ), place ) );
					extension = extend( t );
				}
				types.push_back( values.back( )->getType( ) );
				extensions.push_back( extension );
			}
			add_lengths( );
			bool const array_result = result_t and check::is_array( result_t );
			bool const pointer_result = array_result or f.foreign_c_string_result;
			// A struct C gives in registers: one, or on x86-64 two as a pair
			llvm::Type *registers_type = nullptr;
			if( result_passing and not result_passing->in_memory ) {
				auto const &parts = result_passing->parts;
				registers_type =
				  parts.size( ) == 1 ? parts[0] : llvm::StructType::get( state.ctx, parts );
			}
			// For an array, C gives a pointer to its elements, and for a CString a
			// pointer to its units
			auto *result_type = registers_type ? registers_type
			                    : struct_result ? llvm::Type::getVoidTy( state.ctx )
			                    : pointer_result ? ptr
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
			// byval and sret change how the call is made, so the declaration says
			// them too
			for( auto const &[index, attribute] : attributes ) {
				result->addParamAttr( index, attribute );
				if( auto *declared = llvm::dyn_cast<llvm::Function>( callee.getCallee( ) ); declared ) {
					declared->addParamAttr( index, attribute );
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
			auto const string_t = state.prog->string_type;
			/// Text from C as a String, made in dest.  Units that are not valid
			/// UTF-8 become U+FFFD, as they do in command line parameters
			auto decode = [&]( llvm::Value *units, llvm::Value *dest ) {
				(void)state.call_with( *state.prog->string_from_argument, { units }, nullptr, dest );
			};
			for( auto const &w : written ) {
				// The text C wrote ends at its first 0, or at the capacity
				auto strnlen_fn = state.module->getOrInsertFunction(
				  "strnlen", llvm::FunctionType::get( i64, { ptr, i64 }, false ) );
				auto *size = b.CreateCall( strnlen_fn, { state.terminated_data( w.units ), w.capacity } );
				state.set_array_size( units_t, w.units, size );
				auto *text = state.create_local( state.llvm_type( string_t ), "text" );
				decode( w.units, text );
				auto *place = state.storage.at( w.param );
				state.destroy_object( string_t, place );
				b.CreateStore( b.CreateLoad( state.llvm_type( string_t ), text ), place );
				state.destroy_object( units_t, w.units );
			}
			/// Gives C's memory to the FREE function, unless it is null
			auto give_to_free = [&]( llvm::Value *memory ) {
				auto const *freer = dynamic_cast<ASTNodeStatementFunctionUser const *>( f.foreign_free );
				if( not freer ) {
					return;
				}
				auto *fn = b.GetInsertBlock( )->getParent( );
				auto *give = llvm::BasicBlock::Create( state.ctx, "free", fn );
				auto *done = llvm::BasicBlock::Create( state.ctx, "freed", fn );
				b.CreateCondBr( b.CreateIsNull( memory ), done, give );
				b.SetInsertPoint( give );
				b.CreateCall( state.functions.at( freer ), { memory } );
				b.CreateBr( done );
				b.SetInsertPoint( done );
			};
			if( struct_result ) {
				if( registers_type ) {
					// The registers hold the struct's bytes in order
					auto const size =
					  state.module->getDataLayout( ).getTypeAllocSize( registers_type ).getFixedValue( );
					auto const struct_size =
					  state.module->getDataLayout( )
					    .getTypeAllocSize( const_cast<llvm::StructType *>( struct_result ) )
					    .getFixedValue( );
					auto *room = register_room( state, std::max( size, struct_size ) );
					b.CreateStore( result, room );
					b.CreateMemCpy( state.current_sret, llvm::MaybeAlign( ), room, llvm::MaybeAlign( 16 ),
					                struct_size );
				}
				b.CreateRetVoid( );
			} else if( f.foreign_c_string_result ) {
				// The units are copied first, as C may free or reuse them.  A null
				// pointer is no text
				auto *fn = b.GetInsertBlock( )->getParent( );
				auto *before = b.GetInsertBlock( );
				auto *measure = llvm::BasicBlock::Create( state.ctx, "cstring.measure", fn );
				auto *measured = llvm::BasicBlock::Create( state.ctx, "cstring.measured", fn );
				b.CreateCondBr( b.CreateIsNull( result ), measured, measure );
				b.SetInsertPoint( measure );
				auto strlen_fn = state.module->getOrInsertFunction(
				  "strlen", llvm::FunctionType::get( i64, { ptr }, false ) );
				auto *length = b.CreateCall( strlen_fn, { result } );
				b.CreateBr( measured );
				b.SetInsertPoint( measured );
				auto *count = b.CreatePHI( i64, 2, "count" );
				count->addIncoming( llvm::ConstantInt::get( i64, 0 ), before );
				count->addIncoming( length, measure );
				auto *units = state.create_local( state.llvm_type( units_t ), "units" );
				state.fill_from_c( units_t, units, result, count );
				decode( units, state.current_sret );
				state.destroy_object( units_t, units );
				give_to_free( result );
				b.CreateRetVoid( );
			} else if( array_result ) {
				// The elements are copied, so nothing is left pointing into C memory,
				// then C's array is given to the FREE function
				auto const *length = f.foreign_result_length;
				auto const length_t = length->checked_type;
				auto *count = b.CreateLoad( state.llvm_type( length_t ), state.storage.at( length ) );
				state.fill_from_c( result_t, state.current_sret, result,
				                   check::is_signed_integer( length_t )
				                     ? b.CreateSExtOrTrunc( count, b.getInt64Ty( ) )
				                     : b.CreateZExtOrTrunc( count, b.getInt64Ty( ) ) );
				give_to_free( result );
				b.CreateRetVoid( );
			} else if( result_t ) {
				if( check::is_enum( result_t ) ) {
					// C can give any number
					state.require_enum_value( result_t, result );
				}
				b.CreateRet( result );
			} else {
				b.CreateRetVoid( );
			}
			// Last, as what C gives can be part of one, and has been copied by now
			if( not copies.empty( ) ) {
				for( auto &block : *b.GetInsertBlock( )->getParent( ) ) {
					if( auto *ret = llvm::dyn_cast_or_null<llvm::ReturnInst>( block.getTerminator( ) ); ret ) {
						b.SetInsertPoint( ret );
						for( auto *copy : copies ) {
							state.destroy_object( units_t, copy );
						}
					}
				}
			}
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementFunctionUser::generate_code(
	  compile::generate_code_state &state ) const {
		// Generic functions have no code of their own; their typed instances do
		daw_fail_if( is_generic( ), "Unexpected generic function" );
		auto const here = impl::location_scope( line, file );
		auto *func = state.functions.at( this );
		auto &b = state.builder;
		auto *entry = llvm::BasicBlock::Create( state.ctx, "entry", func );
		b.SetInsertPoint( entry );
		state.current_function = this;
		state.debug_begin_function( *this, func );

		unsigned next_arg = 0;
		state.current_sret = nullptr;
		state.current_me = nullptr;
		// An empty object is not passed: the function has a stand-in for it,
		// see is_empty_object
		auto stand_in = [&]( check::TypePtr t, std::string const &name ) -> llvm::Value * {
			return state.create_local( state.llvm_type( t ), name );
		};
		if( checked_result_type and check::is_object( checked_result_type ) ) {
			if( state.passes_result( *this ) ) {
				state.current_sret = func->getArg( next_arg++ );
				state.current_sret->setName( "result" );
			} else {
				state.current_sret = stand_in( checked_result_type, "result" );
			}
		}
		if( owner ) {
			auto const owner_t = state.prog->types.find( owner->name, 0 );
			// self's declaration is the function itself
			if( state.passes_me( *this ) ) {
				auto *arg = func->getArg( next_arg++ );
				arg->setName( "self" );
				if( state.passes_me_by_value( *this ) ) {
					auto *slot = state.create_local( state.llvm_type( owner_t ), "self" );
					state.store_register_object( owner_t, arg, slot );
					state.current_me = slot;
				} else {
					state.current_me = arg;
				}
			} else {
				state.current_me = stand_in( owner_t, "self" );
			}
			state.storage[this] = state.current_me;
			// Shown as the object, which self points to
			state.debug_variable( *this, "self", state.prog->classes.at( owner_t ).type,
			                      state.current_me, state.passes_me( *this ) ? next_arg : 0 );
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
			if( not state.passes_param( param ) ) {
				auto *place = stand_in( param.checked_type, param.name );
				state.storage[&param] = place;
				// Not an argument of the machine function, so a local to a debugger
				state.debug_variable( param, param.name, param.checked_type, place, 0 );
				continue;
			}
			auto *arg = func->getArg( next_arg++ );
			arg->setName( param.name );
			if( state.passes_param_by_value( *this, param ) ) {
				auto *slot = state.create_local( state.llvm_type( param.checked_type ), param.name );
				state.store_register_object( param.checked_type, arg, slot );
				state.storage[&param] = slot;
				state.debug_variable( param, param.name, param.checked_type, slot, next_arg );
				continue;
			}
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
		state.load_captures( *this );
		state.try_targets.clear( );
		state.error_slot = nullptr;
		if( state.can_throw( *this ) ) {
			// Where it puts an error
			state.error_slot = func->getArg( next_arg++ );
			state.error_slot->setName( "error" );
		}
		state.caller_place = nullptr;
		if( state.passes_place( *this ) ) {
			state.caller_place = func->getArg( next_arg++ );
			state.caller_place->setName( "place" );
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
		state.emit_contracts( *this, false );
		if( owner and owner->invariant_fn and not is_constructor and
		    ( is_destructor or access != ast::Access::Private ) ) {
			state.emit_invariants( *owner, state.current_me, true );
		}
		auto const saved_old = state.capture_contract_old( *this );
		(void)body->generate_code( state );

		if( not state.block_terminated( ) ) {
			auto *last = b.GetInsertBlock( );
			if( not checked_result_type ) {
				state.emit_cleanups( 0 );
				state.give_result( nullptr );
			} else if( last != entry and llvm::pred_empty( last ) ) {
				b.CreateUnreachable( );
			} else {
				impl::do_error( "FUNCTION " + name +
				                " can reach its end without a RETURN" );
			}
		}
		state.restore_contract_old( saved_old );
		state.scopes.clear( );
		state.current_function = nullptr;
		state.current_me = nullptr;
		state.current_sret = nullptr;
		state.debug_end_function( );
		return nullptr;
	}
} // namespace daw::basically::ast
