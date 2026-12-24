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

	} // namespace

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
} // namespace daw::basically::ast
