// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/certain_violation.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/IR/Constants.h>
#include <llvm/IR/Instructions.h>

#include <algorithm>
#include <vector>

// Stack traces.  An error with a std.StackTrace has the places that it has been
// through added to it: that of its THROW, and then that of each call it leaves.
// Each is a constant, and they are only added once something has failed, so a
// call that does not fail has nothing to do
namespace daw::basically::compile {
	namespace {
		[[nodiscard]] bool is_stack_trace( check::TypePtr t ) {
			return check::is_class( t ) and t->display_name( ) == "std.StackTrace";
		}

		/// The member variables of an error that are traces
		[[nodiscard]] std::vector<ast::ASTNodeStatementVar const *>
		traces_in( generate_code_state const &state, check::TypePtr t ) {
			auto result = std::vector<ast::ASTNodeStatementVar const *>( );
			// A VARIANT's payloads are not all there, so none is looked at
			if( check::is_class( t ) and
			    state.class_info( t ).decl->layout != ast::ClassLayout::Variant ) {
				for( auto const *m : state.class_info( t ).members ) {
					if( is_stack_trace( m->checked_type ) ) {
						result.push_back( m );
					}
				}
			}
			return result;
		}

		[[nodiscard]] bool has_trace( generate_code_state const &state,
		                              check::TypePtr t ) {
			return is_stack_trace( t ) or not traces_in( state, t ).empty( );
		}
	} // namespace

	bool generate_code_state::can_throw_trace(
	  ast::ASTNodeStatementFunctionUser const &f ) const {
		auto const it = prog->throws.find( &f );
		return it != prog->throws.end( ) and
		       std::any_of(
		         it->second.begin( ), it->second.end( ), [&]( check::TypePtr t ) {
			         return has_trace( *this, t );
		         } );
	}

	void
	generate_code_state::call_marker( char const *marker,
	                                  std::vector<llvm::Value *> const &args ) {
		auto types = std::vector<llvm::Type *>( );
		for( auto const *arg : args ) {
			types.push_back( arg->getType( ) );
		}
		auto callee = module->getOrInsertFunction(
		  marker, llvm::FunctionType::get( builder.getVoidTy( ), types, false ) );
		auto *f = llvm::cast<llvm::Function>( callee.getCallee( ) );
		// Kept, but in the way of nothing
		f->setMemoryEffects( llvm::MemoryEffects::inaccessibleMemOnly( ) );
		f->addFnAttr( llvm::Attribute::WillReturn );
		f->addFnAttr( llvm::Attribute::NoUnwind );
		f->addFnAttr( llvm::Attribute::NoCallback );
		auto *call = builder.CreateCall( callee, args );
		call->addFnAttr( llvm::Attribute::get( ctx, "call-inline-cost", "0" ) );
	}

	void generate_code_state::mark_throw( check::TypePtr t ) {
		if( evaluating or not prog->main ) {
			return;
		}
		auto const thrown = prog->throws.find( prog->main );
		if( thrown == prog->throws.end( ) or
		    ( t and
		      std::find( thrown->second.begin( ), thrown->second.end( ), t ) ==
		        thrown->second.end( ) ) ) {
			return;
		}
		auto const &at = impl::error_location;
		auto const file = static_cast<std::size_t>( at.file );
		if( at.line == 0 or file >= source_paths.size( ) or
		    ast::is_system( at.file ) ) {
			return;
		}
		call_marker(
		  throw_marker,
		  { text_constant( std::format( "{}:{}", source_paths[file], at.line ) ),
		    text_constant( t ? t->display_name( ) : std::string( ) ) } );
	}

	void generate_code_state::trace_error( llvm::Value *slot ) {
		auto const &types = prog->thrown_types;
		if( evaluating or
		    std::none_of( types.begin( ), types.end( ), [&]( check::TypePtr t ) {
			    return has_trace( *this, t );
		    } ) ) {
			return;
		}
		auto *here = known_place( nullptr );
		if( here->isNullValue( ) ) {
			// The library's functions are not in traces
			return;
		}
		if( not error_trace ) {
			auto saved_block = builder.GetInsertBlock( );
			auto saved_point = builder.GetInsertPoint( );
			auto saved_location = builder.getCurrentDebugLocation( );
			builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			auto *ptr = builder.getPtrTy( );
			error_trace = llvm::Function::Create(
			  llvm::FunctionType::get( builder.getVoidTy( ), { ptr, ptr }, false ),
			  llvm::Function::InternalLinkage,
			  "error.trace",
			  module.get( ) );
			error_trace->addFnAttr( llvm::Attribute::NoInline );
			error_trace->addFnAttr( llvm::Attribute::Cold );
			builder.SetInsertPoint(
			  llvm::BasicBlock::Create( ctx, "entry", error_trace ) );
			auto *error = error_trace->getArg( 0 );
			auto *place = error_trace->getArg( 1 );
			auto *done = llvm::BasicBlock::Create( ctx, "done", error_trace );
			auto *sw = builder.CreateSwitch(
			  builder.CreateLoad( builder.getInt64Ty( ), error_tag( error ) ), done );
			auto add = [&]( check::TypePtr trace_type, llvm::Value *trace ) {
				auto const &methods = class_info( trace_type ).methods;
				auto const it =
				  std::find_if( methods.begin( ), methods.end( ), []( auto const *m ) {
					  return m->name == "__Add";
				  } );
				daw_fail_if( it == methods.end( ), "std.StackTrace has no __Add" );
				(void)call_with( **it, { place }, trace, nullptr );
			};
			for( auto const t : types ) {
				if( not has_trace( *this, t ) ) {
					continue;
				}
				auto *block = llvm::BasicBlock::Create( ctx, "trace", error_trace );
				sw->addCase( builder.getInt64( tag_of( t ) ), block );
				builder.SetInsertPoint( block );
				auto *value = error_value( error, t );
				if( is_stack_trace( t ) ) {
					add( t, value );
				} else {
					for( auto const *m : traces_in( *this, t ) ) {
						add( m->checked_type, member_address( value, m ) );
					}
				}
				builder.CreateBr( done );
			}
			builder.SetInsertPoint( done );
			builder.CreateRetVoid( );
			builder.SetInsertPoint( saved_block, saved_point );
			builder.SetCurrentDebugLocation( saved_location );
		}
		auto *call = builder.CreateCall( error_trace, { slot, here } );
		// LLVM counts all of a function's code to choose whether to inline it. This
		// only runs when something has failed, so it should not stop that
		call->addFnAttr( llvm::Attribute::get( ctx, "call-inline-cost", "0" ) );
	}
} // namespace daw::basically::compile
