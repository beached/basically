// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_operator_builtins.h"
#include "daw/basically/ast/ast_node_expression_operator_call.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/compile/generate_code_state.h"

#include <daw/daw_concepts.h>
#include <initializer_list>
#include <string_view>
#include <daw/daw_cxmath.h>

namespace daw::basically::ast {
	using compile::ArithmeticOp;
	using compile::OnOverflow;

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinAdd::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateAdd( lval, rval );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinMul::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateMul( lval, rval );
	}

	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinExp::generate_code(
	  compile::generate_code_state &state ) const {
		auto *lval = left->generate_code( state );
		auto *rval = right->generate_code( state );
		return state.builder.CreateMul( lval, rval );
	}

	namespace {
		[[nodiscard]] bool is_one_of( std::string_view name,
		                              std::initializer_list<std::string_view> names ) {
			for( auto n : names ) {
				if( n == name ) {
					return true;
				}
			}
			return false;
		}

		/// AND and OR evaluate their right operand only when it decides the result
		[[nodiscard]] llvm::Value *
		short_circuit( compile::generate_code_state &state, bool is_and,
		               ASTNodeExpression const &left, ASTNodeExpression const &right ) {
			auto &b = state.builder;
			auto *f = b.GetInsertBlock( )->getParent( );
			auto *lhs = left.generate_code( state );
			auto *lhs_block = b.GetInsertBlock( );
			auto *rhs_block = llvm::BasicBlock::Create(
			  state.ctx, is_and ? "and.rhs" : "or.rhs", f );
			auto *merge =
			  llvm::BasicBlock::Create( state.ctx, is_and ? "and.end" : "or.end", f );
			if( is_and ) {
				b.CreateCondBr( lhs, rhs_block, merge );
			} else {
				b.CreateCondBr( lhs, merge, rhs_block );
			}
			b.SetInsertPoint( rhs_block );
			// Temporaries of the right operand only exist when it runs
			auto const mark = state.temporaries.size( );
			auto *rhs = right.generate_code( state );
			state.flush_temporaries( mark );
			auto *rhs_end = b.GetInsertBlock( );
			b.CreateBr( merge );
			b.SetInsertPoint( merge );
			auto *phi = b.CreatePHI( llvm::Type::getInt1Ty( state.ctx ), 2 );
			phi->addIncoming( llvm::ConstantInt::get( llvm::Type::getInt1Ty( state.ctx ),
			                                          is_and ? 0U : 1U ),
			                  lhs_block );
			phi->addIncoming( rhs, rhs_end );
			return phi;
		}

		[[nodiscard]] llvm::Value *compare( compile::generate_code_state &state,
		                                    std::string_view name,
		                                    ASTNodeExpression const &left,
		                                    ASTNodeExpression const &right ) {
			auto &b = state.builder;
			auto common = check::common_type( left.checked_type, right.checked_type );
			auto *l = state.generate_as( left, common );
			auto *r = state.generate_as( right, common );
			if( check::lane_is_float( common ) ) {
				// <> is true for NaN, so that it is always NOT =
				auto pred = name == "="    ? llvm::CmpInst::FCMP_OEQ
				            : name == "<>" ? llvm::CmpInst::FCMP_UNE
				            : name == "<"  ? llvm::CmpInst::FCMP_OLT
				            : name == "<=" ? llvm::CmpInst::FCMP_OLE
				            : name == ">"  ? llvm::CmpInst::FCMP_OGT
				                           : llvm::CmpInst::FCMP_OGE;
				return b.CreateFCmp( pred, l, r );
			}
			bool const is_signed = check::lane_is_signed( common );
			auto pred = name == "="    ? llvm::CmpInst::ICMP_EQ
			            : name == "<>" ? llvm::CmpInst::ICMP_NE
			            : name == "<" ? ( is_signed ? llvm::CmpInst::ICMP_SLT
			                                        : llvm::CmpInst::ICMP_ULT )
			            : name == "<=" ? ( is_signed ? llvm::CmpInst::ICMP_SLE
			                                         : llvm::CmpInst::ICMP_ULE )
			            : name == ">" ? ( is_signed ? llvm::CmpInst::ICMP_SGT
			                                        : llvm::CmpInst::ICMP_UGT )
			                          : ( is_signed ? llvm::CmpInst::ICMP_SGE
			                                        : llvm::CmpInst::ICMP_UGE );
			return b.CreateICmp( pred, l, r );
		}

		/// Shifting by the width of the type or more, or by a negative amount, is a
		/// precondition violation
		[[nodiscard]] llvm::Value *shift( compile::generate_code_state &state,
		                                  std::string_view name,
		                                  ASTNodeExpression const &left,
		                                  ASTNodeExpression const &right ) {
			auto &b = state.builder;
			auto *l = left.generate_code( state );
			auto *r = right.generate_code( state );
			auto const width = check::get_type_info( left.checked_type ).bits;
			auto *amount_type = r->getType( );
			state.trap_if( b.CreateICmpUGE( r, llvm::ConstantInt::get( amount_type, width ) ),
			               "shift.range" );
			llvm::Value *amount = nullptr;
			if( auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( l->getType( ) );
			    vector and not r->getType( )->isVectorTy( ) ) {
				// Each lane shifted by the same amount
				amount = b.CreateVectorSplat( vector->getNumElements( ),
				                              b.CreateZExtOrTrunc( r, vector->getElementType( ) ) );
			} else {
				amount = b.CreateZExtOrTrunc( r, l->getType( ) );
			}
			if( name == "<<" ) {
				return b.CreateShl( l, amount );
			}
			if( check::lane_is_signed( left.checked_type ) ) {
				return b.CreateAShr( l, amount );
			}
			return b.CreateLShr( l, amount );
		}
	} // namespace

	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionOperatorCall::generate_code(
	  compile::generate_code_state &state ) const {
		if( static_value ) {
			// Known from types.  An operand that is not known still runs for its
			// side effects; one that was never reached was not checked
			for( auto const *operand : { left.get( ), right.get( ) } ) {
				if( operand and operand->checked_type and
				    not ( dynamic_cast<ASTNodeExpressionIsType const *>( operand ) ) ) {
					(void)operand->generate_code( state );
				}
			}
			return llvm::ConstantInt::get( llvm::Type::getInt1Ty( state.ctx ),
			                               *static_value ? 1U : 0U );
		}
		if( target and checked_type and check::is_object( checked_type ) ) {
			return state.object_temporary( *this );
		}
		if( target ) {
			// An OPERATOR defined in Basically, in the prelude or the program
			auto args = std::vector<ASTNodeExpression const *>( );
			if( left ) {
				args.push_back( left.get( ) );
			}
			args.push_back( right.get( ) );
			return state.call( *target, args );
		}
		auto &b = state.builder;
		std::string_view const name = identifier;
		if( not left ) {
			auto *value = right->generate_code( state );
			if( name == "+" ) {
				return value;
			}
			if( name == "-" ) {
				if( check::lane_is_float( checked_type ) ) {
					return b.CreateFNeg( value );
				}
				// The lowest value has no positive one.  A literal is a negative
				// literal, which was checked, and unsigned negation always wraps
				if( not state.trap_overflow or not check::lane_is_signed( checked_type ) or
				    dynamic_cast<ASTNodeExpressionValueInteger const *>( right.get( ) ) ) {
					return b.CreateNeg( value );
				}
				return state.integer_arithmetic( ArithmeticOp::Subtract, OnOverflow::Trap, checked_type,
				                                 llvm::Constant::getNullValue( value->getType( ) ), value );
			}
			// NOT is logical and ! is bitwise; both invert every bit
			daw_fail_if( name != "NOT" and name != "!", "Unexpected prefix operator" );
			return b.CreateNot( value );
		}
		if( ( name == "AND" or name == "OR" ) and not check::is_vector( checked_type ) ) {
			return short_circuit( state, name == "AND", *left, *right );
		}
		if( name == "AND" or name == "OR" ) {
			// Masks combine lane by lane
			auto *l = left->generate_code( state );
			auto *r = right->generate_code( state );
			return name == "AND" ? b.CreateAnd( l, r ) : b.CreateOr( l, r );
		}
		if( is_one_of( name, { "=", "<>", "<", "<=", ">", ">=" } ) ) {
			return compare( state, name, *left, *right );
		}
		if( name == "<<" or name == ">>" ) {
			return shift( state, name, *left, *right );
		}
		// The rest combine operands of the result type
		auto *l = state.generate_as( *left, checked_type );
		auto *r = state.generate_as( *right, checked_type );
		if( name == "AND_NSS" or name == "&" ) {
			return b.CreateAnd( l, r );
		}
		if( name == "OR_NSS" or name == "|" ) {
			return b.CreateOr( l, r );
		}
		if( name == "XOR" or name == "^" ) {
			return b.CreateXor( l, r );
		}
		bool const is_float = check::lane_is_float( checked_type );
		auto const integers = [&]( ArithmeticOp op ) {
			return state.integer_arithmetic( op, state.trap_overflow ? OnOverflow::Trap : OnOverflow::Wrap,
			                                 checked_type, l, r );
		};
		if( name == "+" ) {
			return is_float ? b.CreateFAdd( l, r ) : integers( ArithmeticOp::Add );
		}
		if( name == "-" ) {
			return is_float ? b.CreateFSub( l, r ) : integers( ArithmeticOp::Subtract );
		}
		if( name == "*" ) {
			return is_float ? b.CreateFMul( l, r ) : integers( ArithmeticOp::Multiply );
		}
		if( name == "/" ) {
			return is_float ? b.CreateFDiv( l, r ) : integers( ArithmeticOp::Divide );
		}
		if( name == "%" ) {
			return is_float ? b.CreateFRem( l, r ) : integers( ArithmeticOp::Remainder );
		}
		impl::do_error( "Unexpected operator " + identifier );
	}
} // namespace daw::basically::ast
