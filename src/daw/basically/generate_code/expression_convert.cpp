// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/ast/ast_node_statement_function_user.h"
#include "daw/basically/compile/generate_code_state.h"

#include <cmath>
#include <format>
#include <string>


namespace daw::basically::ast {
	namespace {
		/// The message for a value that does not fit an integer type
		[[nodiscard]] std::string does_not_fit( check::type_info to ) {
			bool const is_signed = to.kind == check::TypeKind::SignedInteger;
			if( not is_signed and to.kind != check::TypeKind::UnsignedInteger ) {
				return { };
			}
			return std::format( "value does not fit {}Int{}", is_signed ? "" : "U", to.bits );
		}

		/// Terminates the program unless an integer fits in the target type.  The
		/// comparison is made one bit wider than both types, where every value of
		/// either fits
		void check_integer_range( compile::generate_code_state &state, llvm::Value *v,
		                          check::type_info from, check::type_info to ) {
			auto &b = state.builder;
			bool const from_signed = from.kind == check::TypeKind::SignedInteger;
			bool const to_signed = to.kind == check::TypeKind::SignedInteger;
			auto const wide_bits = ( from.bits > to.bits ? from.bits : to.bits ) + 1U;
			llvm::Type *wide_type = llvm::Type::getIntNTy( state.ctx, wide_bits );
			if( auto *vector = llvm::dyn_cast<llvm::FixedVectorType>( v->getType( ) ); vector ) {
				// Each lane is checked
				wide_type = llvm::FixedVectorType::get( wide_type, vector->getNumElements( ) );
			}
			auto *wide = b.CreateIntCast( v, wide_type, from_signed );
			auto min = to_signed ? llvm::APInt::getSignedMinValue( to.bits )
			                     : llvm::APInt::getMinValue( to.bits );
			auto max = to_signed ? llvm::APInt::getSignedMaxValue( to.bits )
			                     : llvm::APInt::getMaxValue( to.bits );
			min = to_signed ? min.sext( wide_bits ) : min.zext( wide_bits );
			max = to_signed ? max.sext( wide_bits ) : max.zext( wide_bits );
			auto *too_small =
			  b.CreateICmpSLT( wide, llvm::ConstantInt::get( wide_type, min ) );
			auto *too_big = b.CreateICmpSGT( wide, llvm::ConstantInt::get( wide_type, max ) );
			state.trap_if( b.CreateOr( too_small, too_big ), "as.range", does_not_fit( to ) );
		}

		/// Terminates the program unless a floating point value, truncated, fits in
		/// the integer type.  NaN never fits
		void check_float_range( compile::generate_code_state &state, llvm::Value *v,
		                        check::type_info to ) {
			auto &b = state.builder;
			auto *type = v->getType( );
			bool const to_signed = to.kind == check::TypeKind::SignedInteger;
			// Powers of two are exact in floating point, or infinite when too big
			auto const limit = std::ldexp( 1.0, static_cast<int>( to_signed ? to.bits - 1U
			                                                                 : to.bits ) );
			auto *low = to_signed ? b.CreateFCmpOGE( v, llvm::ConstantFP::get( type, -limit ) )
			                      : b.CreateFCmpOGT( v, llvm::ConstantFP::get( type, -1.0 ) );
			auto *high = b.CreateFCmpOLT( v, llvm::ConstantFP::get( type, limit ) );
			state.trap_if( b.CreateNot( b.CreateAnd( low, high ) ), "as.range", does_not_fit( to ) );
		}
	} // namespace

	/// expression AS Type, for the conversions that are built in.  A value that
	/// does not fit is a precondition violation
	[[nodiscard]] llvm::Value *ast::ASTNodeExpressionConvert::generate_code(
	  compile::generate_code_state &state ) const {
		if( check::is_object( checked_type ) ) {
			// An OPERATOR AS, {...} AS Type[], or an object converted to its own
			// type
			return state.object_temporary( *this );
		}
		if( target ) {
			// The value's OPERATOR AS Type
			return state.call( *target, { }, state.address_of( *expression ) );
		}
		auto &b = state.builder;
		auto const from_type = expression->checked_type;
		auto *v = expression->generate_code( state );
		if( check::implicitly_convertible( from_type, checked_type ) ) {
			return state.widen( v, from_type, checked_type );
		}
		auto from = check::get_type_info( from_type );
		auto to = check::get_type_info( checked_type );
		auto *to_llvm = state.llvm_type( checked_type );
		if( from.kind == check::TypeKind::Vector ) {
			// Lane by lane, as their element types convert
			from = check::type_info{ from.element, from.bits };
			to = check::type_info{ to.element, to.bits };
		}
		if( from.kind == check::TypeKind::Byte or to.kind == check::TypeKind::Byte ) {
			// Byte and the other 8 bit types have the same bits
			return v;
		}
		// A text unit converts as the unsigned integer of its width.  A CodePoint
		// is also a Unicode scalar value: at most 0x10FFFF, and not a surrogate
		bool const to_code_point = to.kind == check::TypeKind::CodePoint;
		for( auto *info : { &from, &to } ) {
			if( info->kind == check::TypeKind::Char8 or info->kind == check::TypeKind::CodePoint ) {
				info->kind = check::TypeKind::UnsignedInteger;
			} else if( info->kind == check::TypeKind::Enum ) {
				info->kind = info->element;
			}
		}
		if( check::is_enum( checked_type ) ) {
			// Only the numbers it lists
			check_integer_range( state, v, from, to );
			auto *number = b.CreateIntCast( v, to_llvm, from.kind == check::TypeKind::SignedInteger );
			state.require_enum_value( checked_type, number );
			return number;
		}
		if( to_code_point ) {
			check_integer_range( state, v, from, to );
			auto *cp = b.CreateIntCast( v, to_llvm, from.kind == check::TypeKind::SignedInteger );
			auto *too_big = b.CreateICmpUGT( cp, llvm::ConstantInt::get( to_llvm, 0x10FFFFU ) );
			auto *surrogate = b.CreateICmpULT(
			  b.CreateSub( cp, llvm::ConstantInt::get( to_llvm, 0xD800U ) ),
			  llvm::ConstantInt::get( to_llvm, 0x800U ) );
			state.trap_if( b.CreateOr( too_big, surrogate ), "as.codepoint" );
			return cp;
		}
		bool const from_float = from.kind == check::TypeKind::Float;
		bool const to_float = to.kind == check::TypeKind::Float;
		bool const from_signed = from.kind == check::TypeKind::SignedInteger;
		bool const to_signed = to.kind == check::TypeKind::SignedInteger;
		if( from_float and to_float ) {
			return b.CreateFPTrunc( v, to_llvm );
		}
		if( from_float ) {
			check_float_range( state, v, to );
			return to_signed ? b.CreateFPToSI( v, to_llvm ) : b.CreateFPToUI( v, to_llvm );
		}
		if( to_float ) {
			return from_signed ? b.CreateSIToFP( v, to_llvm ) : b.CreateUIToFP( v, to_llvm );
		}
		check_integer_range( state, v, from, to );
		return b.CreateIntCast( v, to_llvm, from_signed );
	}
} // namespace daw::basically::ast
