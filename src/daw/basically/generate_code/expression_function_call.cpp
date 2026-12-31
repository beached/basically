// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_function_call.h"
#include "daw/basically/ast/ast_node_expression_value_string.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionFunctionCall::generate_code(
	  compile::generate_code_state &state ) const {
		if( object_call ) {
			// A variable's OPERATOR ()
			return object_call->generate_code( state );
		}
		if( is_contract_old ) {
			auto *slot = state.old_values.at( this );
			if( check::passed_by_pointer( checked_type ) ) {
				return slot;
			}
			return state.builder.CreateLoad(
			  state.llvm_type( checked_type ), slot, "old" );
		}
		if( constructs or ( checked_type and check::is_object( checked_type ) ) ) {
			return state.object_temporary( *this );
		}
		if( constant_result ) {
			// std.target.has, known when compiling
			return state.builder.getInt1( *constant_result );
		}
		if( not lane_order.empty( ) ) {
			// std.simd.shuffle
			auto *first = params[0]->generate_code( state );
			auto *second = shuffles_two ? params[1]->generate_code( state )
			                            : llvm::PoisonValue::get( first->getType( ) );
			return state.builder.CreateShuffleVector( first, second, lane_order );
		}
		if( target ) {
			if( target->intrinsic == "assert" or target->intrinsic == "ensure" ) {
				bool const is_assert = target->intrinsic == "assert";
				if( is_assert and not state.check_std_post ) {
					return nullptr;
				}
				auto const cond_mark = state.temporaries.size( );
				auto *condition = params[0]->generate_code( state );
				state.flush_temporaries( cond_mark );
				if( state.block_terminated( ) ) {
					return nullptr;
				}
				if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
				    known and not known->isZero( ) ) {
					return nullptr;
				}
				auto const *kind = is_assert ? "assert" : "ensure";
				auto *fn = state.builder.GetInsertBlock( )->getParent( );
				auto *stop = llvm::BasicBlock::Create( state.ctx, kind, fn );
				auto *cont = llvm::BasicBlock::Create(
				  state.ctx, std::string( kind ) + ".ok", fn );
				state.builder.CreateCondBr( condition, cont, stop );
				state.builder.SetInsertPoint( stop );
				auto const header =
				  condition_text.empty( )
				    ? std::format( "{} failure", kind )
				    : std::format( "{} failure: {}", kind, condition_text );
				if( params.size( ) == 1U ) {
					if( state.evaluating ) {
						state.forbidden(
						  std::format( "it reached a precondition violation: {}", header ),
						  false );
					} else {
						state.trap( header, state.place( ) );
					}
				} else if( auto const *lit =
				             dynamic_cast<ASTNodeExpressionValueString const *>(
				               params[1].get( ) );
				           lit ) {
					if( state.evaluating ) {
						state.forbidden(
						  std::format( "it reached a precondition violation: {}: {}",
						               header,
						               lit->units ),
						  false );
					} else {
						state.trap( std::format( "{}: {}", header, lit->units ),
						            state.place( ) );
					}
				} else {
					auto const msg_mark = state.temporaries.size( );
					auto *msg = state.address_of( *params[1] );
					if( not state.block_terminated( ) ) {
						auto const units = state.units_of( msg );
						if( state.evaluating ) {
							auto &b = state.builder;
							auto handler = state.module->getOrInsertFunction(
							  "basically_ctfe_violation_prefixed",
							  llvm::FunctionType::get(
							    b.getVoidTy( ),
							    { b.getPtrTy( ), b.getPtrTy( ), b.getInt64Ty( ) },
							    false ) );
							b.CreateCall(
							  handler,
							  { state.text_constant( header ), units.data, units.size } );
							state.trap( std::string( ) );
						} else {
							state.trap_prefixed(
							  header, units.data, units.size, state.place( ) );
						}
					}
					state.temporaries.resize( msg_mark );
				}
				if( not state.block_terminated( ) ) {
					state.builder.CreateUnreachable( );
				}
				state.builder.SetInsertPoint( cont );
				return nullptr;
			}
			if( state.contract_known_slot and target->owner and
			    target->name == "size" and params.empty( ) and
			    target->owner == state.class_info( state.prog->string_type ).decl ) {
				auto const [known, size] = state.known_string_size( state.current_me );
				auto *prev = state.builder.CreateLoad( state.builder.getInt1Ty( ),
				                                       state.contract_known_slot );
				state.builder.CreateStore( state.builder.CreateAnd( prev, known ),
				                           state.contract_known_slot );
				return size;
			}
			if( state.in_contract and target->intrinsic == "has_boxed" and
			    params.size( ) == 1U ) {
				return state.has_maybe( state.class_info( params[0]->checked_type ),
				                        state.object_address( *params[0], false ) );
			}
			auto args = std::vector<ASTNodeExpression const *>( );
			for( auto const &p : params ) {
				args.push_back( p.get( ) );
			}
			if( state.in_contract and target->is_contract_getter ) {
				return state.inline_contract_getter(
				  *target, args, target->owner ? state.current_me : nullptr );
			}
			// A member function called by name runs on self
			return state.call( *target,
			                   args,
			                   target->owner ? state.current_me : nullptr,
			                   nullptr,
			                   state.current_function,
			                   is_noinline_call,
			                   is_always_inline_call,
			                   is_musttail_call );
		}
		// The name is a type: Type() is its default value, and Type( value )
		// converts value implicitly
		if( params.empty( ) ) {
			return state.default_value( checked_type );
		}
		if( check::is_vector( checked_type ) ) {
			auto &b = state.builder;
			auto *vector =
			  llvm::cast<llvm::FixedVectorType>( state.llvm_type( checked_type ) );
			auto const lanes = vector->getNumElements( );
			if( params.size( ) == 2 ) {
				auto const src_t = params[0]->checked_type;
				bool const is_lane_src =
				  check::is_array( src_t ) or check::is_fixed_array( src_t ) or
				  ( src_t and state.prog->classes.contains( src_t ) and
				    state.prog->classes.at( src_t ).is_view and
				    state.prog->classes.at( src_t ).is_contiguous_view );
				if( is_lane_src ) {
					// The lanes from values[index] on, all of which must exist
					auto *array = state.address_of( *params[0] );
					auto *index = state.generate_as( *params[1], state.int64_type( ) );
					return state.load_lanes( src_t, array, index, vector );
				}
			}
			if( params.size( ) == lanes and lanes > 1 ) {
				auto const lane_t = state.prog->types.find(
				  check::vector_element_name( checked_type ), 0 );
				llvm::Value *result = llvm::PoisonValue::get( vector );
				for( unsigned n = 0; n < lanes; ++n ) {
					result = b.CreateInsertElement(
					  result, state.generate_as( *params[n], lane_t ), b.getInt64( n ) );
				}
				return result;
			}
		}
		return state.generate_as( *params[0], checked_type );
	}
} // namespace daw::basically::ast
