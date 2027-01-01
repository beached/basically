// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_statement_switch.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/ADT/StringExtras.h>
#include <llvm/IR/CFG.h>

#include <string>
#include <vector>

namespace daw::basically::ast {
	namespace {
		/// A jump table holds every value of a range, so large ranges use
		/// comparisons instead
		constexpr std::uint64_t max_jump_table_range = 256;

		[[nodiscard]] llvm::ConstantInt *
		constant_case( compile::generate_code_state &state,
		               ASTNodeExpression const &value, check::TypePtr t ) {
			// Constant expressions fold as they are built, so no code is emitted
			auto *c =
			  llvm::dyn_cast<llvm::ConstantInt>( state.generate_as( value, t ) );
			daw_fail_if( not c, "Expected a constant case value" );
			return c;
		}

		/// A constant CASE range whose first value is larger than its last matches
		/// nothing, so it is an error
		void check_case_range( compile::generate_code_state &state,
		                       llvm::Value *first, llvm::Value *last,
		                       check::TypePtr t ) {
			bool reversed = false;
			auto *ci_first = llvm::dyn_cast<llvm::ConstantInt>( first );
			auto *ci_last = llvm::dyn_cast<llvm::ConstantInt>( last );
			if( ci_first and ci_last ) {
				reversed = check::lane_is_signed( t )
				             ? ci_last->getValue( ).slt( ci_first->getValue( ) )
				             : ci_last->getValue( ).ult( ci_first->getValue( ) );
			}
			auto *cf_first = llvm::dyn_cast<llvm::ConstantFP>( first );
			auto *cf_last = llvm::dyn_cast<llvm::ConstantFP>( last );
			if( cf_first and cf_last ) {
				reversed = cf_last->getValueAPF( ) < cf_first->getValueAPF( );
			}
			daw_fail_if(
			  reversed,
			  std::string( "In " ) +
			    ( state.current_function ? state.current_function->name
			                             : std::string( "?" ) ) +
			    ": a case range's first value is larger than its last, so it "
			    "matches nothing" );
		}

		[[nodiscard]] bool
		ranges_fit_jump_table( compile::generate_code_state &state,
		                       ASTNodeStatementSwitch const &sw,
		                       check::TypePtr t ) {
			for( auto const &c : sw.cases ) {
				for( auto const &v : c->values ) {
					if( not v->last ) {
						continue;
					}
					auto *first_value = constant_case( state, *v->first, t );
					auto *last_value = constant_case( state, *v->last, t );
					check_case_range( state, first_value, last_value, t );
					auto const first = first_value->getValue( );
					auto const last = last_value->getValue( );
					auto const span = ( last - first ).getActiveBits( ) > 63
					                    ? max_jump_table_range + 1
					                    : ( last - first ).getZExtValue( );
					if( span >= max_jump_table_range ) {
						return false;
					}
				}
			}
			return true;
		}

		/// Every CASE value is a constant integer: an LLVM switch.  A value listed
		/// twice is an error, as only one CASE could ever handle it
		void generate_jump_table( compile::generate_code_state &state,
		                          ASTNodeStatementSwitch const &sw,
		                          llvm::Value *value, llvm::BasicBlock *otherwise,
		                          llvm::BasicBlock *end ) {
			auto &b = state.builder;
			auto *f = b.GetInsertBlock( )->getParent( );
			auto const t = sw.expression->checked_type;
			bool const is_signed = check::lane_is_signed( t );
			auto *instruction = b.CreateSwitch( value, otherwise );
			auto seen = std::vector<llvm::APInt>( );
			auto add = [&]( llvm::APInt const &v, llvm::BasicBlock *dest ) {
				for( auto const &s : seen ) {
					daw_fail_if( s == v,
					             "A case value is listed more than once in a "
					             "switch: " +
					               llvm::toString( v, 10, is_signed ) );
				}
				seen.push_back( v );
				instruction->addCase( llvm::ConstantInt::get( state.ctx, v ), dest );
			};
			for( auto const &c : sw.cases ) {
				auto *body = llvm::BasicBlock::Create( state.ctx, "case", f );
				for( auto const &v : c->values ) {
					auto first = constant_case( state, *v->first, t )->getValue( );
					if( not v->last ) {
						add( first, body );
						continue;
					}
					auto const last = constant_case( state, *v->last, t )->getValue( );
					for( auto n = first; is_signed ? n.sle( last ) : n.ule( last );
					     ++n ) {
						add( n, body );
						if( n == last ) {
							break;
						}
					}
				}
				b.SetInsertPoint( body );
				(void)c->body->generate_code( state );
				if( not state.block_terminated( ) ) {
					b.CreateBr( end );
				}
			}
		}

		[[nodiscard]] llvm::Value *matches( compile::generate_code_state &state,
		                                    ASTNodeSwitchCaseValue const &v,
		                                    llvm::Value *value, check::TypePtr t ) {
			auto &b = state.builder;
			bool const is_float = check::is_float( t );
			bool const is_signed = check::lane_is_signed( t );
			auto *first = state.generate_as( *v.first, t );
			if( not v.last ) {
				return is_float ? b.CreateFCmpOEQ( value, first )
				                : b.CreateICmpEQ( value, first );
			}
			auto *last = state.generate_as( *v.last, t );
			check_case_range( state, first, last, t );
			auto *low = is_float    ? b.CreateFCmpOGE( value, first )
			            : is_signed ? b.CreateICmpSGE( value, first )
			                        : b.CreateICmpUGE( value, first );
			auto *high = is_float    ? b.CreateFCmpOLE( value, last )
			             : is_signed ? b.CreateICmpSLE( value, last )
			                         : b.CreateICmpULE( value, last );
			return b.CreateAnd( low, high );
		}

		/// A value for a parameter of an OPERATOR that compares the SWITCH's value
		[[nodiscard]] llvm::Value *operand( compile::generate_code_state &state,
		                                    check::TypePtr param,
		                                    ASTNodeExpression const *e,
		                                    llvm::Value *value, check::TypePtr t ) {
			if( not e ) {
				// The SWITCH's value, a pointer to an object or a number
				return check::is_object( t ) ? value : state.widen( value, t, param );
			}
			if( check::is_object( param ) ) {
				return state.root_of( *e ) ? state.address_of( *e )
				                           : state.object_temporary( *e );
			}
			return state.generate_as( *e, param );
		}

		/// Calls an OPERATOR that compares, where a null expression is the
		/// SWITCH's value
		[[nodiscard]] llvm::Value *compare( compile::generate_code_state &state,
		                                    ASTNodeStatementFunctionUser const &f,
		                                    ASTNodeExpression const *left,
		                                    ASTNodeExpression const *right,
		                                    llvm::Value *value, check::TypePtr t ) {
			auto *l = operand( state, f.params[0]->checked_type, left, value, t );
			auto *r = operand( state, f.params[1]->checked_type, right, value, t );
			return state.call_with( f, { l, r }, nullptr, nullptr, false );
		}

		/// The value is not a number: each CASE value is compared with OPERATOR =,
		/// or for a range OPERATOR <=, in order
		[[nodiscard]] llvm::Value *
		matches_by_operator( compile::generate_code_state &state,
		                     ASTNodeSwitchCaseValue const &v, llvm::Value *value,
		                     check::TypePtr t ) {
			auto &b = state.builder;
			auto const mark = state.temporaries.size( );
			llvm::Value *result = nullptr;
			if( not v.last ) {
				result = compare( state, *v.equals, nullptr, v.first.get( ), value, t );
			} else {
				auto *low =
				  compare( state, *v.at_least, v.first.get( ), nullptr, value, t );
				auto *high =
				  compare( state, *v.at_most, nullptr, v.last.get( ), value, t );
				result = b.CreateAnd( low, high );
			}
			state.flush_temporaries( mark );
			return result;
		}

		/// A SWITCH on an Any: an LLVM switch on the type of its error.  A CASE
		/// with one type sees the error as that type
		void generate_any( compile::generate_code_state &state,
		                   ASTNodeStatementSwitch const &sw,
		                   llvm::BasicBlock *otherwise, llvm::BasicBlock *end ) {
			auto &b = state.builder;
			auto *f = b.GetInsertBlock( )->getParent( );
			auto *held = state.storage.at( sw.any_variable );
			auto *tag = b.CreateLoad( b.getInt64Ty( ), state.error_tag( held ) );
			auto *instruction = b.CreateSwitch( tag, otherwise );
			auto const &types = state.prog->thrown_types;
			for( auto const &c : sw.cases ) {
				auto *body = llvm::BasicBlock::Create( state.ctx, "case", f );
				for( auto const &v : c->values ) {
					if( std::find( types.begin( ), types.end( ), v->type ) !=
					    types.end( ) ) {
						instruction->addCase( b.getInt64( state.tag_of( v->type ) ), body );
					}
				}
				b.SetInsertPoint( body );
				if( c->narrowed ) {
					// The error itself, which the CATCH still holds
					state.storage[c.get( )] =
					  state.error_value( held, c->values.front( )->type );
				}
				(void)c->body->generate_code( state );
				if( not state.block_terminated( ) ) {
					b.CreateBr( end );
				}
			}
		}

		/// A SWITCH on a VARIANT: an LLVM switch on its tag.  A binding is another
		/// name for the payload, where it is
		void generate_variant( compile::generate_code_state &state,
		                       ASTNodeStatementSwitch const &sw, llvm::Value *value,
		                       llvm::BasicBlock *otherwise,
		                       llvm::BasicBlock *end ) {
			auto &b = state.builder;
			auto *f = b.GetInsertBlock( )->getParent( );
			auto const &ci = state.class_info( sw.expression->checked_type );
			auto *instruction =
			  b.CreateSwitch( state.variant_tag( ci, value ), otherwise );
			for( auto const &c : sw.cases ) {
				auto *body = llvm::BasicBlock::Create( state.ctx, "case", f );
				for( auto const &v : c->values ) {
					instruction->addCase(
					  llvm::ConstantInt::get( state.variant_tag_type( ci ),
					                          v->variant_index ),
					  body );
				}
				b.SetInsertPoint( body );
				if( c->binding_source ) {
					state.storage[c.get( )] = state.member_address(
					  value, ci.alternatives.at( c->variant_index ) );
				}
				(void)c->body->generate_code( state );
				if( not state.block_terminated( ) ) {
					b.CreateBr( end );
				}
			}
		}

		/// Otherwise each CASE value is compared in order, and the first match
		/// runs its CASE
		void generate_comparisons( compile::generate_code_state &state,
		                           ASTNodeStatementSwitch const &sw,
		                           llvm::Value *value, llvm::BasicBlock *otherwise,
		                           llvm::BasicBlock *end ) {
			auto &b = state.builder;
			auto *f = b.GetInsertBlock( )->getParent( );
			auto const t = sw.expression->checked_type;
			for( auto const &c : sw.cases ) {
				auto *body = llvm::BasicBlock::Create( state.ctx, "case", f );
				for( auto const &v : c->values ) {
					auto *next = llvm::BasicBlock::Create( state.ctx, "case.next", f );
					b.CreateCondBr( v->equals ? matches_by_operator( state, *v, value, t )
					                          : matches( state, *v, value, t ),
					                body,
					                next );
					b.SetInsertPoint( next );
				}
				auto *after = b.GetInsertBlock( );
				b.SetInsertPoint( body );
				(void)c->body->generate_code( state );
				if( not state.block_terminated( ) ) {
					b.CreateBr( end );
				}
				b.SetInsertPoint( after );
			}
			b.CreateBr( otherwise );
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeStatementSwitch::generate_code(
	  compile::generate_code_state &state ) const {
		auto &b = state.builder;
		auto *f = b.GetInsertBlock( )->getParent( );
		if( on_type ) {
			// SWITCH TYPEOF: the checking pass left only the chosen CASE, and the
			// expression is not evaluated
			if( default_body ) {
				(void)default_body->generate_code( state );
			}
			return nullptr;
		}
		auto const t = expression->checked_type;
		llvm::Value *value = nullptr;
		// A value that is an object is kept until the SWITCH ends, as the CASEs
		// compare it.  A variable is used where it is
		bool const kept_object = not any_variable and check::is_object( t ) and
		                         ( keeps_copy or not state.root_of( *expression ) );
		if( kept_object ) {
			state.push_scope( );
			value = state.create_local( state.llvm_type( t ), "switch.value" );
			state.generate_into( *expression, value );
			state.add_cleanup( value, t, nullptr );
		} else if( not any_variable ) {
			auto const mark = state.temporaries.size( );
			value = check::is_object( t ) ? state.address_of( *expression )
			                              : expression->generate_code( state );
			state.flush_temporaries( mark );
		}
		auto *end = llvm::BasicBlock::Create( state.ctx, "switch.end" );
		auto *otherwise = end;
		auto *default_block =
		  default_body ? llvm::BasicBlock::Create( state.ctx, "switch.default" )
		               : nullptr;
		if( default_block ) {
			otherwise = default_block;
		}
		auto *unlisted =
		  exhaustive ? llvm::BasicBlock::Create( state.ctx, "switch.unlisted" )
		             : nullptr;
		if( unlisted ) {
			otherwise = unlisted;
		}
		if( any_variable ) {
			generate_any( state, *this, otherwise, end );
		} else if( on_variant ) {
			generate_variant( state, *this, value, otherwise, end );
		} else if( constant_cases and ranges_fit_jump_table(
		                                state, *this, expression->checked_type ) ) {
			generate_jump_table( state, *this, value, otherwise, end );
		} else {
			generate_comparisons( state, *this, value, otherwise, end );
		}
		if( default_block ) {
			default_block->insertInto( f );
			b.SetInsertPoint( default_block );
			(void)default_body->generate_code( state );
			if( not state.block_terminated( ) ) {
				b.CreateBr( end );
			}
		}
		if( unlisted ) {
			// An ENUM only ever has one of its values, and each has a CASE
			unlisted->insertInto( f );
			b.SetInsertPoint( unlisted );
			b.CreateUnreachable( );
		}
		end->insertInto( f );
		b.SetInsertPoint( end );
		if( llvm::pred_empty( end ) ) {
			// Every CASE and the DEFAULT left with BREAK, CONTINUE or RETURN
			b.CreateUnreachable( );
		} else if( kept_object ) {
			state.emit_cleanups( state.scopes.size( ) - 1 );
		}
		if( kept_object ) {
			state.pop_scope( );
		}
		return nullptr;
	}
} // namespace daw::basically::ast
