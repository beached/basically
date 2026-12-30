// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast/ast_node_expression_operator_builtin_assignment.h"
#include "daw/basically/ast/ast_node_expression_postfix.h"
#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *
	ast::ASTNodeExpressionOperatorBuiltinAssignment::generate_code(
	  compile::generate_code_state &state ) const {
		auto const t = left->checked_type;
		auto const *place = left.get( );
		while( auto const *b =
		         dynamic_cast<ASTNodeExpressionBracketed const *>( place ) ) {
			place = b->expression.get( );
		}
		if( auto const *ix = dynamic_cast<ASTNodeExpressionIndex const *>( place );
		    ix and ix->assigned ) {
			// An element of a class: its OPERATOR []=
			auto args = std::vector<ASTNodeExpression const *>( );
			for( auto const &i : ix->indices ) {
				args.push_back( i.get( ) );
			}
			args.push_back( right.get( ) );
			return state.call( *ix->setter,
			                   args,
			                   state.address_of( *ix->target ),
			                   nullptr,
			                   state.root_of( *ix->target ) );
		}
		if( auto const *m =
		      dynamic_cast<ASTNodeExpressionMemberAccess const *>( place );
		    m ) {
			auto const it = state.prog->classes.find( m->object->checked_type );
			if( it != state.prog->classes.end( ) and it->second.maybe and
			    it->second.maybe->identifier->identifier_name == m->member ) {
				// The value of a __Maybe or a __Boxed: it now has one, and any before
				// is destroyed
				auto const &ci = it->second;
				auto &b = state.builder;
				bool const is_object = check::is_object( t );
				auto *value = is_object
				                ? state.create_local( state.llvm_type( t ), "assigned" )
				                : state.generate_as( *right, t );
				if( is_object ) {
					state.generate_into( *right, value );
				}
				auto *object = state.address_of( *m->object );
				if( ci.is_boxed ) {
					// A value it has is replaced where it is
					auto *f = b.GetInsertBlock( )->getParent( );
					auto *replace = llvm::BasicBlock::Create( state.ctx, "replace", f );
					auto *make = llvm::BasicBlock::Create( state.ctx, "make", f );
					auto *store = llvm::BasicBlock::Create( state.ctx, "store", f );
					auto *old = state.member_address( object, ci.maybe );
					b.CreateCondBr( b.CreateIsNotNull( old ), replace, make );
					b.SetInsertPoint( replace );
					if( is_object ) {
						if( check::is_array( t ) ) {
							state.require_matching_array_alignment( t, old, value );
						}
						state.destroy_object( t, old );
					}
					auto *replaced = b.GetInsertBlock( );
					b.CreateBr( store );
					b.SetInsertPoint( make );
					auto *made = state.make_boxed( ci, object );
					auto *made_in = b.GetInsertBlock( );
					b.CreateBr( store );
					b.SetInsertPoint( store );
					auto *boxed = b.CreatePHI( b.getPtrTy( ), 2, "boxed" );
					boxed->addIncoming( old, replaced );
					boxed->addIncoming( made, made_in );
					if( not is_object ) {
						b.CreateStore( value, boxed );
						return value;
					}
					state.move_object( t, boxed, value );
					return boxed;
				}
				auto *target = state.member_address( object, ci.maybe );
				auto *present = state.member_address( object, ci.present );
				if( not is_object ) {
					b.CreateStore( value, target );
					b.CreateStore( b.getTrue( ), present );
					return value;
				}
				auto *f = b.GetInsertBlock( )->getParent( );
				auto *destroy = llvm::BasicBlock::Create( state.ctx, "destroy", f );
				auto *done = llvm::BasicBlock::Create( state.ctx, "destroyed", f );
				b.CreateCondBr(
				  b.CreateLoad( b.getInt1Ty( ), present ), destroy, done );
				b.SetInsertPoint( destroy );
				if( check::is_array( t ) ) {
					state.require_matching_array_alignment( t, target, value );
				}
				state.destroy_object( t, target );
				b.CreateBr( done );
				b.SetInsertPoint( done );
				state.move_object( t, target, value );
				b.CreateStore( b.getTrue( ), present );
				return target;
			}
		}
		if( check::is_object( t ) ) {
			// The new value is built first, so p = p works, then the old one is
			// destroyed and the new one moved in
			auto *value = state.create_local( state.llvm_type( t ), "assigned" );
			state.generate_into( *right, value );
			auto *target = state.address_of( *left );
			if( check::is_array( t ) ) {
				state.require_matching_array_alignment( t, target, value );
			}
			auto const *id = dynamic_cast<ASTNodeIdentifier const *>( place );
			auto const flag =
			  id ? state.drop_flags.find( id->declaration ) : state.drop_flags.end( );
			if( flag != state.drop_flags.end( ) ) {
				// It may have been moved from, and holds no object then
				auto *f = state.builder.GetInsertBlock( )->getParent( );
				auto *destroy = llvm::BasicBlock::Create( state.ctx, "destroy", f );
				auto *done = llvm::BasicBlock::Create( state.ctx, "destroyed", f );
				state.builder.CreateCondBr(
				  state.builder.CreateLoad( state.builder.getInt1Ty( ), flag->second ),
				  destroy,
				  done );
				state.builder.SetInsertPoint( destroy );
				state.destroy_object( t, target );
				state.builder.CreateBr( done );
				state.builder.SetInsertPoint( done );
				state.builder.CreateStore( state.builder.getTrue( ), flag->second );
			} else {
				state.destroy_object( t, target );
			}
			state.move_object( t, target, value );
			return target;
		}
		auto *value = state.generate_as( *right, t );
		(void)state.mark_number(
		  state.builder.CreateStore( value, state.address_of( *left ) ) );
		return value;
	}
} // namespace daw::basically::ast
