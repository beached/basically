// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/certain_violation.h"
#include "daw/basically/compile/generate_code_state.h"

#include <llvm/ADT/DenseSet.h>
#include <llvm/IR/DataLayout.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/InstIterator.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/MDBuilder.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

namespace daw::basically::ast {
	void generate_export_wrapper( compile::generate_code_state &state,
	                              ASTNodeStatementFunctionUser const &f );
} // namespace daw::basically::ast

namespace daw::basically::compile {
	namespace {
		/// Writes text to standard error
		void write_error( generate_code_state &state, llvm::Value *data,
		                  llvm::Value *size ) {
			auto &b = state.builder;
			auto write = state.module->getOrInsertFunction(
			  "write",
			  llvm::FunctionType::get(
			    b.getInt64Ty( ),
			    { b.getInt32Ty( ), b.getPtrTy( ), b.getInt64Ty( ) },
			    false ) );
			b.CreateCall( write, { b.getInt32( 2 ), data, size } );
		}

		void write_error( generate_code_state &state, std::string const &text ) {
			write_error( state,
			             state.builder.CreateGlobalString( text, "message" ),
			             state.builder.getInt64( text.size( ) ) );
		}

		/// An error that escapes Main: prints its type, its message( ) when it has
		/// one, and its stack_trace( ) on the next lines, then destroys it
		void report_uncaught( generate_code_state &state,
		                      ast::ASTNodeStatementFunctionUser const &main,
		                      llvm::Value *slot, llvm::Function *fn ) {
			auto &b = state.builder;
			auto &ctx = state.ctx;
			auto *done = llvm::BasicBlock::Create( ctx, "reported", fn );
			auto *sw = b.CreateSwitch(
			  b.CreateLoad( b.getInt64Ty( ), state.error_tag( slot ) ), done );
			for( auto const t : state.prog->throws.at( &main ) ) {
				auto *block = llvm::BasicBlock::Create( ctx, "report", fn );
				sw->addCase( b.getInt64( state.tag_of( t ) ), block );
				b.SetInsertPoint( block );
				write_error( state, "Error: " + t->display_name( ) );
				auto write_text = [&]( std::string_view name,
				                       std::string const &before,
				                       bool when_empty ) {
					if( not check::is_class( t ) ) {
						return;
					}
					ast::ASTNodeStatementFunctionUser const *method = nullptr;
					for( auto const *m : state.class_info( t ).methods ) {
						if( m->name == name and m->params.empty( ) and
						    m->checked_result_type == state.prog->string_type and
						    not state.can_throw( *m ) ) {
							method = m;
						}
					}
					if( not method ) {
						return;
					}
					auto *text = state.call_with(
					  *method, { }, state.error_value( slot, t ), nullptr );
					auto const units = state.units_of( text );
					auto *size = b.getInt64( before.size( ) );
					write_error( state,
					             state.text_constant( before ),
					             when_empty
					               ? static_cast<llvm::Value *>( size )
					               : b.CreateSelect( b.CreateIsNull( units.size ),
					                                 b.getInt64( 0 ),
					                                 size ) );
					write_error( state, units.data, units.size );
					state.flush_temporaries( 0 );
				};
				write_text( "message", ": ", true );
				write_text( "stack_trace", "\n", false );
				write_error( state, "\n" );
				b.CreateBr( done );
			}
			b.SetInsertPoint( done );
			state.destroy_error( slot );
		}

		/// The C entry point: builds the String[] for Main from argc and argv,
		/// calls Main and returns its result as the exit code
		void generate_c_main( generate_code_state &state,
		                      ast::ASTNodeStatementFunctionUser const &main ) {
			auto &ctx = state.ctx;
			auto &b = state.builder;
			auto *i32 = llvm::Type::getInt32Ty( ctx );
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			auto const takes_args = not main.params.empty( );
			auto const args_t = takes_args ? main.params[0]->checked_type
			                      : state.prog->types.find( "std.String", 1 );
			bool const is_cstrings = takes_args and
			                         args_t->identifier == "std.CString" and
			                         args_t->rank == 1;
			auto const units_t = state.prog->types.find( "Char8", 1 );
			auto *main_function = state.get_function( main );

			state.error_slot = nullptr;
			state.try_targets.clear( );
			state.current_function = nullptr;
			// From Main's body, as debug information makes the parameter look used
			bool const uses_args = takes_args and main.params[0]->is_used;
			// Making the arguments is a function of its own with no debug
			// information, which a debugger steps over as a whole.  Otherwise
			// stepping from main goes into malloc, when the C library has debug
			// information, rather than into Main
			llvm::Function *make_args = nullptr;
			if( uses_args ) {
				make_args = llvm::Function::Create(
				  llvm::FunctionType::get(
				    llvm::Type::getVoidTy( ctx ), { ptr, i32, ptr }, false ),
				  llvm::Function::InternalLinkage,
				  "Main.$arguments",
				  state.module.get( ) );
				make_args->addFnAttr( llvm::Attribute::NoInline );
				auto *args = make_args->getArg( 0 );
				auto *argc = make_args->getArg( 1 );
				auto *argv = make_args->getArg( 2 );
				b.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", make_args ) );
				b.SetCurrentDebugLocation( llvm::DebugLoc( ) );
				auto strlen_fn = state.module->getOrInsertFunction(
				  "strlen", llvm::FunctionType::get( i64, { ptr }, false ) );
				auto *count = b.CreateSExt( argc, i64, "count" );
				auto *data = state.allocate_elements( args_t, count );
				if( is_cstrings ) {
					auto const &cs_ci =
					  state.class_info( state.prog->types.find( "std.CString", 0 ) );
					state.for_range(
					  llvm::ConstantInt::get( i64, 0 ),
					  count,
					  false,
					  [&]( llvm::Value *i ) {
						  // C's strings end in a 0 and last as long as the program, so each
						  // CString's Byte[] borrows argv[i] (including its trailing 0)
						  // with capacity 0 and no per-argument allocation
						  auto *c_str =
						    b.CreateLoad( ptr, b.CreateGEP( ptr, argv, { i } ), "c_str" );
						  auto *length = b.CreateCall( strlen_fn, { c_str }, "length" );
						  auto *size_with_nul =
						    b.CreateAdd( length, llvm::ConstantInt::get( i64, 1 ) );
						  auto *element = state.element_at( args_t, data, i );
						  auto *bytes_member =
						    state.member_address( element, cs_ci.members[0] );
						  state.store_array( bytes_member,
						                     c_str,
						                     size_with_nul,
						                     llvm::ConstantInt::get( i64, 0 ) );
					  } );
				} else {
					auto *units =
					  state.create_local( state.llvm_type( units_t ), "units" );
					state.for_range(
					  llvm::ConstantInt::get( i64, 0 ),
					  count,
					  false,
					  [&]( llvm::Value *i ) {
						  // C's strings end in a 0 and last as long as the program, so the
						  // units borrow them, as those of string literals do
						  auto *c_str =
						    b.CreateLoad( ptr, b.CreateGEP( ptr, argv, { i } ), "c_str" );
						  auto *length = b.CreateCall( strlen_fn, { c_str }, "length" );
						  state.store_array(
						    units, c_str, length, llvm::ConstantInt::get( i64, 0 ) );
						  auto *element = state.element_at( args_t, data, i );
						  (void)state.call_with( *state.prog->string_from_argument,
						                         { units },
						                         nullptr,
						                         element );
					  } );
				}
				state.store_array( args, data, count, count );
				b.CreateRetVoid( );
			}

			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get( i32, { i32, ptr }, false ),
			  llvm::Function::ExternalLinkage,
			  "main",
			  state.module.get( ) );
			auto *argc = fn->getArg( 0 );
			auto *argv = fn->getArg( 1 );
			argc->setName( "argc" );
			argv->setName( "argv" );
			b.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", fn ) );
			// main is at the line of Main, so that a debugger stops there
			state.debug_begin_entry( fn, main.line );
			if( auto const *start = state.prog->isolated_start; start ) {
				b.CreateCall( state.get_function( *start ), { argc, argv } );
			}
			auto *args = takes_args
			               ? state.create_local( state.llvm_type( args_t ), "args" )
			               : nullptr;
			// The exit code, which is 0 when Main has no result
			auto exit_code = [&]( llvm::Value *result ) -> llvm::Value * {
				if( not main.checked_result_type ) {
					return b.getInt32( 0 );
				}
				return state.widen( result,
				                    main.checked_result_type,
				                    state.prog->types.find( "Int32", 0 ) );
			};
			// Calls Main, and reports an error that escapes it
			auto call_main = [&] {
				auto main_args = std::vector<llvm::Value *>( );
				if( takes_args ) {
					main_args.push_back( args );
				}
				state.emit_contracts( main, false, nullptr, &main_args );
				bool const throws = state.can_throw( main );
				if( throws ) {
					main_args.push_back( state.current_error_slot( ) );
				}
				auto *result = b.CreateCall( main_function, main_args );
				if( not throws ) {
					state.emit_contracts( main, true, result, &main_args );
					return static_cast<llvm::Value *>( result );
				}
				auto *failed = llvm::BasicBlock::Create( ctx, "uncaught", fn );
				auto *ok = llvm::BasicBlock::Create( ctx, "ok", fn );
				auto const outcome = state.split_outcome( result );
				b.CreateCondBr( outcome.failed, failed, ok );
				b.SetInsertPoint( failed );
				state.call_marker( uncaught_marker, { } );
				report_uncaught( state, main, state.current_error_slot( ), fn );
				b.CreateRet( b.getInt32( 1 ) );
				b.SetInsertPoint( ok );
				state.emit_contracts( main, true, outcome.result, &main_args );
				return outcome.result;
			};
			if( not uses_args ) {
				// Main does not look at them, so there is no need to make them
				if( takes_args ) {
					state.construct_default( args_t, args );
				}
				b.CreateRet( exit_code( call_main( ) ) );
				state.debug_end_function( );
				return;
			}
			b.CreateCall( make_args, { args, argc, argv } );
			auto *result = call_main( );
			if( not main.params[0]->is_owned ) {
				// Otherwise Main destroys them
				state.destroy_object( args_t, args );
			}
			b.CreateRet( exit_code( result ) );
			state.debug_end_function( );
		}

		/// Makes the code of every function that roots can reach, with
		/// generate_body
		template<typename GenerateBody>
		void generate_reachable( generate_code_state &state,
		                         std::vector<std::string> const &roots,
		                         GenerateBody const &generate_body ) {
			auto made = llvm::DenseSet<ast::ASTNodeStatementFunctionUser const *>( );
			auto seen = llvm::DenseSet<llvm::Value const *>( );
			auto pending = std::vector<llvm::Value *>( );
			for( auto const &root : roots ) {
				pending.push_back( state.module->getFunction( root ) );
			}
			while( not pending.empty( ) ) {
				auto *value = pending.back( );
				pending.pop_back( );
				if( not seen.insert( value ).second ) {
					continue;
				}
				if( auto const it = state.waiting_functions.find( value );
				    it != state.waiting_functions.end( ) and
				    made.insert( it->second ).second ) {
					if( state.prog->analysed and
					    not state.prog->analysed->contains( it->second ) ) {
						state.prog->unanalysed = it->second;
						return;
					}
					generate_body( it->second );
				} else if( auto const oit = state.pending_object_fn_types.find( value );
				           oit != state.pending_object_fn_types.end( ) ) {
					state.define_object_functions_for( oit->second );
				}
				if( auto *f = llvm::dyn_cast<llvm::Function>( value ); f ) {
					for( auto &block : *f ) {
						for( auto &instruction : block ) {
							for( auto &operand : instruction.operands( ) ) {
								if( llvm::isa<llvm::Constant>( operand.get( ) ) ) {
									pending.push_back( operand.get( ) );
								}
							}
						}
					}
				} else if( auto *c = llvm::dyn_cast<llvm::Constant>( value ); c ) {
					// A table can hold functions
					for( auto &operand : c->operands( ) ) {
						pending.push_back( operand.get( ) );
					}
				}
			}
		}

		/// Removes the functions that main never reaches, such as the parts of the
		/// prelude the program does not use.  What they use, such as utf8proc, is
		/// then not needed to run it
		void remove_unused_functions( llvm::Module &module,
		                              std::vector<std::string> const &roots = {
		                                "main" } ) {
			auto used = llvm::DenseSet<llvm::Function *>( );
			auto pending = std::vector<llvm::Function *>( );
			for( auto const &root : roots ) {
				pending.push_back( module.getFunction( root ) );
			}
			while( not pending.empty( ) ) {
				auto *f = pending.back( );
				pending.pop_back( );
				if( not used.insert( f ).second ) {
					continue;
				}
				for( auto &block : *f ) {
					for( auto &instruction : block ) {
						for( auto &operand : instruction.operands( ) ) {
							if( auto *callee =
							      llvm::dyn_cast<llvm::Function>( operand.get( ) );
							    callee ) {
								pending.push_back( callee );
							}
						}
					}
				}
			}
			auto unused = std::vector<llvm::Function *>( );
			for( auto &f : module ) {
				if( not used.contains( &f ) ) {
					// They can call each other, so all bodies go first
					f.dropAllReferences( );
					unused.push_back( &f );
				}
			}
			for( auto *f : unused ) {
				f->eraseFromParent( );
			}
			// A String constant uses the constant with its units, so repeat until
			// nothing more is unused
			while( true ) {
				auto globals = std::vector<llvm::GlobalVariable *>( );
				for( auto &g : module.globals( ) ) {
					g.removeDeadConstantUsers( );
					if( g.use_empty( ) ) {
						globals.push_back( &g );
					}
				}
				if( globals.empty( ) ) {
					break;
				}
				for( auto *g : globals ) {
					g->eraseFromParent( );
				}
			}
		}
	} // namespace

	std::string generate_code_state::evaluation_place( ) const {
		auto const *f = current_function;
		if( f and ast::is_system( f->file ) ) {
			// The prelude's hidden functions mean nothing to the program
			auto const hidden = f->name.starts_with( "__" ) or
			                    f->name.find( ".__" ) != std::string::npos;
			return hidden ? std::string( ) : std::format( " in {}", f->name );
		}
		auto const line = impl::error_location.line;
		if( f and line != 0 ) {
			return std::format( " in {} at line {}", f->name, line );
		}
		return line != 0 ? std::format( " at line {}", line ) : std::string( );
	}

	llvm::GlobalVariable *generate_code_state::evaluation_caller( ) {
		auto *ptr = builder.getPtrTy( );
		if( auto *g = module->getGlobalVariable( "basically.ctfe.caller", true );
		    g ) {
			return g;
		}
		return new llvm::GlobalVariable( *module,
		                                 ptr,
		                                 false,
		                                 llvm::GlobalValue::InternalLinkage,
		                                 llvm::ConstantPointerNull::get( ptr ),
		                                 "basically.ctfe.caller" );
	}

	void generate_code_state::stop_evaluation( std::string const &why,
	                                           bool reached, bool cannot ) {
		auto *ptr = builder.getPtrTy( );
		auto handler = module->getOrInsertFunction(
		  "basically_ctfe_stop",
		  llvm::FunctionType::get(
		    builder.getVoidTy( ), { ptr, ptr, builder.getInt1Ty( ) }, false ) );
		// Where it is reached from, when it is not in one of the program's
		// functions: the last of those entered
		auto *caller = reached ? static_cast<llvm::Value *>(
		                           builder.CreateLoad( ptr, evaluation_caller( ) ) )
		                       : llvm::ConstantPointerNull::get( ptr );
		builder.CreateCall( handler,
		                    { builder.CreateGlobalString( why, "why" ),
		                      caller,
		                      builder.getInt1( cannot ) } );
		// The handler does not return.  What follows is unreachable, but is left
		// to finish its block
	}

	void generate_code_state::forbidden( std::string const &why, bool cannot ) {
		bool const in_program = current_function and
		                        not ast::is_system( current_function->file ) and
		                        current_function->intrinsic.empty( );
		stop_evaluation( why +
		                   ( in_program ? evaluation_place( ) : std::string( ) ),
		                 not in_program,
		                 cannot );
	}

	void
	generate_code_state::generate_evaluation( ast::ASTNodeExpression const &e,
	                                          std::size_t index ) {
		auto *ptr = builder.getPtrTy( );
		auto *i64 = builder.getInt64Ty( );
		auto *void_t = builder.getVoidTy( );
		auto *entry =
		  llvm::Function::Create( llvm::FunctionType::get( void_t, { }, false ),
		                          llvm::Function::ExternalLinkage,
		                          std::format( "basically_ctfe_entry_{}", index ),
		                          module.get( ) );
		builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", entry ) );
		current_function = nullptr;
		current_me = nullptr;
		error_slot = nullptr;
		try_targets.clear( );
		scopes.clear( );
		push_scope( );
		// An error that is not caught ends the evaluation
		auto *uncaught = llvm::BasicBlock::Create( ctx, "uncaught", entry );
		auto const payload = error_payload( );
		auto *slot = create_local( error_type( payload ), "error" );
		llvm::cast<llvm::AllocaInst>( slot )->setAlignment( llvm::Align( 16 ) );
		try_targets.push_back( { scopes.size( ), uncaught, slot, payload } );
		auto const t = e.checked_type;
		auto *place = create_local( llvm_type( t ), "value" );
		if( check::is_object( t ) ) {
			generate_into( e, place );
		} else {
			builder.CreateStore( e.generate_code( *this ), place );
		}
		flush_temporaries( 0 );
		auto handler =
		  [&]( std::string const &name, std::vector<llvm::Type *> params ) {
			  return module->getOrInsertFunction(
			    name, llvm::FunctionType::get( void_t, params, false ) );
		  };
		auto give_int =
		  handler( "basically_ctfe_int", { i64, builder.getInt1Ty( ) } );
		auto give_float =
		  handler( "basically_ctfe_float", { builder.getDoubleTy( ) } );
		auto give_text = handler( "basically_ctfe_text", { ptr, i64 } );
		auto begin = handler( "basically_ctfe_begin", { i64 } );
		// The function that passes out a value of a class, by class.  One class can
		// hold more of itself, in an array, so this is not all done in place
		auto readers = std::map<check::TypePtr, llvm::Function *>( );
		// Passes the value at place out, by its type
		auto give =
		  [&]( auto &self, check::TypePtr type, llvm::Value *at ) -> void {
			auto const info = check::get_type_info( type );
			auto elements =
			  [&]( check::TypePtr element, llvm::Value *data, llvm::Value *count ) {
				  builder.CreateCall( begin, { count } );
				  auto *f = builder.GetInsertBlock( )->getParent( );
				  auto *position = create_local( i64, "n" );
				  builder.CreateStore( builder.getInt64( 0 ), position );
				  auto *test = llvm::BasicBlock::Create( ctx, "element.test", f );
				  auto *body = llvm::BasicBlock::Create( ctx, "element", f );
				  auto *done = llvm::BasicBlock::Create( ctx, "elements.done", f );
				  builder.CreateBr( test );
				  builder.SetInsertPoint( test );
				  auto *n = builder.CreateLoad( i64, position );
				  builder.CreateCondBr( builder.CreateICmpSLT( n, count ), body, done );
				  builder.SetInsertPoint( body );
				  self(
				    self, element, builder.CreateGEP( llvm_type( element ), data, n ) );
				  builder.CreateStore( builder.CreateAdd( n, builder.getInt64( 1 ) ),
				                       position );
				  builder.CreateBr( test );
				  builder.SetInsertPoint( done );
			  };
			if( ( info.kind == check::TypeKind::SignedInteger or
			      info.kind == check::TypeKind::UnsignedInteger ) and
			    info.bits > 64U ) {
				// In two halves, low then high
				auto *value = builder.CreateLoad( llvm_type( type ), at );
				auto *low = builder.CreateTrunc( value, i64 );
				auto *high =
				  builder.CreateTrunc( builder.CreateLShr( value, 64U ), i64 );
				builder.CreateCall(
				  handler( "basically_ctfe_wide_int",
				           { i64, i64, builder.getInt1Ty( ) } ),
				  { low,
				    high,
				    builder.getInt1( info.kind == check::TypeKind::SignedInteger ) } );
				return;
			}
			switch( info.kind ) {
			case check::TypeKind::Enum: {
				bool const is_signed = check::lane_is_signed( type );
				auto *number = builder.CreateLoad( llvm_type( type ), at );
				builder.CreateCall( give_int,
				                    { builder.CreateIntCast( number, i64, is_signed ),
				                      builder.getInt1( is_signed ) } );
				return;
			}
			case check::TypeKind::SignedInteger:
				builder.CreateCall(
				  give_int,
				  { builder.CreateSExt( builder.CreateLoad( llvm_type( type ), at ),
				                        i64 ),
				    builder.getInt1( true ) } );
				return;
			case check::TypeKind::UnsignedInteger:
			case check::TypeKind::Boolean:
			case check::TypeKind::Byte:
			case check::TypeKind::Char8:
			case check::TypeKind::CodePoint:
				builder.CreateCall(
				  give_int,
				  { builder.CreateZExt( builder.CreateLoad( llvm_type( type ), at ),
				                        i64 ),
				    builder.getInt1( false ) } );
				return;
			case check::TypeKind::Float:
				builder.CreateCall(
				  give_float,
				  { builder.CreateFPExt( builder.CreateLoad( llvm_type( type ), at ),
				                         builder.getDoubleTy( ) ) } );
				return;
			case check::TypeKind::Array:
				elements(
				  element_of( type ), array_data( type, at ), array_size( type, at ) );
				return;
			case check::TypeKind::FixedArray: {
				auto count = std::int64_t{ 1 };
				for( auto const extent : type->extents ) {
					count *= static_cast<std::int64_t>( extent );
				}
				elements( element_of( type ),
				          at,
				          builder.getInt64( static_cast<std::uint64_t>( count ) ) );
				return;
			}
			case check::TypeKind::Class:
				if( type == prog->string_type ) {
					auto const units = units_of( at );
					builder.CreateCall( give_text, { units.data, units.size } );
					return;
				}
				{
					auto &reader = readers[type];
					if( reader ) {
						builder.CreateCall( reader, { at } );
						return;
					}
					reader = llvm::Function::Create(
					  llvm::FunctionType::get( void_t, { ptr }, false ),
					  llvm::Function::InternalLinkage,
					  "basically_ctfe_give",
					  module.get( ) );
					builder.CreateCall( reader, { at } );
					auto const back_to_caller =
					  llvm::IRBuilderBase::InsertPointGuard( builder );
					builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
					builder.SetInsertPoint(
					  llvm::BasicBlock::Create( ctx, "entry", reader ) );
					auto *object = reader->getArg( 0 );
					// Each member, in order
					builder.CreateCall( handler( "basically_ctfe_object", { } ), { } );
					auto const &ci = prog->classes.at( type );
					if( ci.decl->layout == ast::ClassLayout::Variant ) {
						// Which alternative, then its payload
						builder.CreateCall(
						  give_int,
						  { builder.CreateZExt( variant_tag( ci, object ), i64 ),
						    builder.getInt1( false ) } );
						for_held_payload(
						  ci,
						  object,
						  []( auto const & ) {
							  return true;
						  },
						  [&]( auto const &alt ) {
							  self( self, alt.checked_type, member_address( object, &alt ) );
						  } );
						builder.CreateRetVoid( );
						return;
					}
					for( auto const *m : ci.members ) {
						if( m != ci.maybe ) {
							self( self, m->checked_type, member_address( object, m ) );
							continue;
						}
						auto *f = builder.GetInsertBlock( )->getParent( );
						auto *has_value = llvm::BasicBlock::Create( ctx, "has_value", f );
						auto *done = llvm::BasicBlock::Create( ctx, "value.done", f );
						auto *present = has_maybe( ci, object );
						if( ci.is_boxed ) {
							// It has no member that says so
							builder.CreateCall( give_int,
							                    { builder.CreateZExt( present, i64 ),
							                      builder.getInt1( false ) } );
						}
						builder.CreateCondBr( present, has_value, done );
						builder.SetInsertPoint( has_value );
						self( self, m->checked_type, member_address( object, m ) );
						builder.CreateBr( done );
						builder.SetInsertPoint( done );
					}
					builder.CreateRetVoid( );
					return;
				}
			case check::TypeKind::Handle:
			case check::TypeKind::Any:
			case check::TypeKind::Vector:
				forbidden( std::format( "its value is a {}, which cannot be a constant",
				                        type->display_name( ) ) );
				return;
			}
		};
		give( give, t, place );
		builder.CreateRetVoid( );
		builder.SetInsertPoint( uncaught );
		stop_evaluation( "it throws an error that nothing catches", false, false );
		builder.CreateUnreachable( );
		(void)ptr;
	}

	void generate_code_state::instrument_evaluation( ) {
		auto *ptr = builder.getPtrTy( );
		// Each of the program's functions says it is the last entered, and puts
		// back the one before when it returns
		for( auto const &[f, fn] : functions ) {
			if( ast::is_system( f->file ) or fn->isDeclaration( ) or
			    not f->foreign_name.empty( ) or not f->intrinsic.empty( ) ) {
				continue;
			}
			auto *g = evaluation_caller( );
			auto &first = fn->getEntryBlock( );
			auto entry_builder =
			  llvm::IRBuilder<>( &first, first.getFirstInsertionPt( ) );
			auto *before = entry_builder.CreateLoad( ptr, g, "caller" );
			entry_builder.CreateStore(
			  entry_builder.CreateGlobalString( f->name, "name" ), g );
			for( auto &block : *fn ) {
				if( auto *ret =
				      llvm::dyn_cast<llvm::ReturnInst>( block.getTerminator( ) );
				    ret ) {
					llvm::IRBuilder<>( ret ).CreateStore( before, g );
				}
			}
		}
	}

	// Expand checked bodies before handing IR to the optimizer. Each expansion
	// also replaces calls inside other macros, so a cycle eventually
	// becomes a direct recursive call.
	static void expand_macros( llvm::Module &module ) {
		for( auto &fn : llvm::make_early_inc_range( module ) ) {
			if( not fn.hasFnAttribute( "basically.macro" ) ) {
				continue;
			}
			// Check every use first. Expanding a recursive call into another
			// caller would keep creating new calls to the same function.
			for( auto *user : fn.users( ) ) {
				auto *call = llvm::dyn_cast<llvm::CallBase>( user );
				if( not call or call->getCalledFunction( ) != &fn ) {
					impl::do_error( "A macro must be called directly: " +
					                fn.getName( ).str( ) );
				}
				if( call->getFunction( ) == &fn ) {
					impl::do_error( "Recursive macro: " + fn.getName( ).str( ) );
				}
			}
			while( not fn.use_empty( ) ) {
				auto *call = llvm::cast<llvm::CallBase>( fn.user_back( ) );
				auto info = llvm::InlineFunctionInfo( );
				auto result = llvm::InlineFunction( *call, info );
				if( not result.isSuccess( ) ) {
					impl::do_error( "Cannot expand macro " + fn.getName( ).str( ) + ": " +
					                result.getFailureReason( ) );
				}
			}
			fn.eraseFromParent( );
		}
	}

	/// Rewrites each load of a large aggregate that is only stored, as a move or
	/// a swap is, into a copy of its bytes.  LLVM takes a value loaded whole
	/// apart into every part it holds, one at a time, which is very slow to
	/// compile for one with a large array in it
	static void copy_large_values( llvm::Module &module ) {
		static constexpr auto largest_as_value = std::uint64_t{ 128 };
		auto const &layout = module.getDataLayout( );
		auto const size_of = [&]( llvm::Type *type ) {
			return layout.getTypeAllocSize( type ).getFixedValue( );
		};
		auto const is_only_stored = []( llvm::LoadInst const &load ) {
			return std::all_of(
			  load.user_begin( ), load.user_end( ), [&]( llvm::User const *user ) {
				  auto const *store = llvm::dyn_cast<llvm::StoreInst>( user );
				  return store and store->isSimple( ) and
					       store->getValueOperand( ) == &load;
			  } );
		};
		// Whether nothing can change what was loaded before the store
		auto const is_stored_at_once = []( llvm::LoadInst const &load ) {
			if( not load.hasOneUse( ) ) {
				return false;
			}
			for( auto const *next = load.getNextNode( ); next;
			     next = next->getNextNode( ) ) {
				if( next == load.user_back( ) ) {
					return true;
				}
				if( next->mayWriteToMemory( ) ) {
					return false;
				}
			}
			return false;
		};
		for( auto &function : module ) {
			auto loads = std::vector<llvm::LoadInst *>( );
			for( auto &instruction : llvm::instructions( function ) ) {
				auto *load = llvm::dyn_cast<llvm::LoadInst>( &instruction );
				if( load and load->isSimple( ) and
				    load->getType( )->isAggregateType( ) and
				    size_of( load->getType( ) ) > largest_as_value and
				    not load->use_empty( ) and is_only_stored( *load ) ) {
					loads.push_back( load );
				}
			}
			for( auto *load : loads ) {
				auto const size = size_of( load->getType( ) );
				auto b = llvm::IRBuilder<>( load );
				if( is_stored_at_once( *load ) ) {
					auto *store = llvm::cast<llvm::StoreInst>( load->user_back( ) );
					b.SetInsertPoint( store );
					// The two may be the same place, as in p = p
					b.CreateMemMove( store->getPointerOperand( ),
					                 store->getAlign( ),
					                 load->getPointerOperand( ),
					                 load->getAlign( ),
					                 size );
					store->eraseFromParent( );
					load->eraseFromParent( );
					continue;
				}
				// Something is written in between, as by a swap, so the value is held
				// until it is stored
				auto &entry = function.getEntryBlock( );
				auto top = llvm::IRBuilder<>( &entry, entry.getFirstInsertionPt( ) );
				auto *held = top.CreateAlloca( load->getType( ), nullptr, "held" );
				held->setAlignment( std::max( held->getAlign( ), load->getAlign( ) ) );
				b.CreateMemCpy( held,
				                held->getAlign( ),
				                load->getPointerOperand( ),
				                load->getAlign( ),
				                size );
				while( not load->use_empty( ) ) {
					auto *store = llvm::cast<llvm::StoreInst>( load->user_back( ) );
					b.SetInsertPoint( store );
					b.CreateMemCpy( store->getPointerOperand( ),
					                store->getAlign( ),
					                held,
					                held->getAlign( ),
					                size );
					store->eraseFromParent( );
				}
				load->eraseFromParent( );
			}
		}
	}

	// Lower marked dispatch switches to static blockaddress jump tables +
	// indirectbr after all macros have been expanded into their host functions,
	// so nested dispatch tables and dispatch tables inside macros work cleanly.
	static void lower_dispatch_tables( llvm::Module &module ) {
		auto &ctx = module.getContext( );
		auto *ptr_ty = llvm::PointerType::getUnqual( ctx );
		auto tables =
		  std::map<std::pair<llvm::Function *, std::vector<llvm::BasicBlock *>>,
		           llvm::GlobalVariable *>( );
		auto dead_defaults = std::vector<llvm::BasicBlock *>( );
		for( auto &fn : module ) {
			if( fn.isDeclaration( ) ) {
				continue;
			}
			auto switches = std::vector<llvm::SwitchInst *>( );
			for( auto &bb : fn ) {
				if( auto *sw = llvm::dyn_cast<llvm::SwitchInst>( bb.getTerminator( ) );
				    sw and sw->getMetadata( "basically.dispatch" ) ) {
					switches.push_back( sw );
				}
			}
			for( auto *sw : switches ) {
				auto const n = sw->getNumCases( );
				auto arms = std::vector<llvm::BasicBlock *>( n, nullptr );
				for( auto const &c : sw->cases( ) ) {
					auto const idx = c.getCaseValue( )->getZExtValue( );
					arms[idx] = c.getCaseSuccessor( );
				}
				auto *arr_ty = llvm::ArrayType::get( ptr_ty, n );
				auto key = std::make_pair( &fn, arms );
				auto *&table_gv = tables[key];
				if( not table_gv ) {
					auto addrs = std::vector<llvm::Constant *>( n, nullptr );
					for( std::size_t i = 0; i < n; ++i ) {
						addrs[i] = llvm::BlockAddress::get( &fn, arms[i] );
					}
					table_gv =
					  new llvm::GlobalVariable( module,
					                            arr_ty,
					                            true,
					                            llvm::GlobalValue::InternalLinkage,
					                            llvm::ConstantArray::get( arr_ty, addrs ),
					                            "dispatch.table" );
				}
				auto *def = sw->getDefaultDest( );
				llvm::IRBuilder<> b( sw );
				auto *gep = b.CreateInBoundsGEP(
				  arr_ty, table_gv, { b.getInt64( 0 ), sw->getCondition( ) } );
				auto *dest_addr = b.CreateLoad( ptr_ty, gep, "dispatch.target" );
				auto *ibr = b.CreateIndirectBr( dest_addr, n );
				for( auto *arm : arms ) {
					ibr->addDestination( arm );
				}
				sw->eraseFromParent( );
				dead_defaults.push_back( def );
			}
		}
		for( auto *bb : dead_defaults ) {
			if( bb->getParent( ) and llvm::pred_empty( bb ) ) {
				bb->eraseFromParent( );
			}
		}
	}

	std::uint64_t abi_alignment( check::program const &prog, check::TypePtr type,
	                             std::string const &data_layout ) {
		auto state = generate_code_state( );
		state.prog = &prog;
		state.module->setDataLayout( data_layout );
		return state.type_align( type );
	}

	std::uint64_t abi_size( check::program const &prog, check::TypePtr type,
	                        std::string const &data_layout ) {
		auto state = generate_code_state( );
		state.prog = &prog;
		state.module->setDataLayout( data_layout );
		return state.module->getDataLayout( )
		  .getTypeAllocSize( state.llvm_type( type ) )
		  .getFixedValue( );
	}

	compiled_module::compiled_module( std::unique_ptr<llvm::LLVMContext> c,
	                                  std::unique_ptr<llvm::Module> m )
	  : context( std::move( c ) )
	  , module( std::move( m ) ) {}
	compiled_module::~compiled_module( ) = default;
	compiled_module::compiled_module( compiled_module && ) noexcept = default;
	compiled_module &
	compiled_module::operator=( compiled_module && ) noexcept = default;

	llvm::Function *generate_code_state::declare_function(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		if( auto const it = functions.find( &f ); it != functions.end( ) ) {
			return it->second;
		}
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto param_types = std::vector<llvm::Type *>( );
		// An empty object is not passed, see is_empty_object
		bool const result_passed = passes_result( f );
		bool const me_passed = passes_me( f );
		if( result_passed ) {
			// A class or array result is built in storage the caller passes
			param_types.push_back( ptr );
		}
		if( me_passed ) {
			auto const owner_t = prog->types.find( f.owner->name, 0 );
			param_types.push_back(
			  passes_me_by_value( f ) ? register_object_type( owner_t ) : ptr );
		}
		for( auto const &p : f.params ) {
			if( not passes_param( *p ) ) {
				continue;
			}
			if( passes_param_by_value( f, *p ) ) {
				param_types.push_back( register_object_type( p->checked_type ) );
			} else {
				// A MUTABLE parameter is a pointer to the argument
				param_types.push_back(
				  p->is_mutable ? ptr : llvm_param_type( p->checked_type ) );
			}
		}
		if( can_throw( f ) ) {
			// Where it puts an error
			param_types.push_back( ptr );
		}
		if( passes_place( f ) ) {
			// Where the program called the library
			param_types.push_back( ptr );
		}
		auto *result = result_type( f );
		auto *fn = llvm::Function::Create(
		  llvm::FunctionType::get( result, param_types, false ),
		  llvm::Function::InternalLinkage,
		  generate_code_state::mangled_name( f ),
		  module.get( ) );
		functions[&f] = fn;
		waiting_functions.emplace( fn, &f );
		if( f.is_macro ) {
			fn->addFnAttr( "basically.macro" );
		}
		if( not evaluating ) {
			if( f.is_cold ) {
				fn->addFnAttr( llvm::Attribute::NoInline );
				fn->addFnAttr( llvm::Attribute::Cold );
			}
			if( not f.is_macro and
			    ( f.is_noinline or
			      ( no_inline and not ast::is_system( f.file ) ) ) ) {
				fn->addFnAttr( llvm::Attribute::NoInline );
			}
			// No other pointer reaches what these point to during the call, which
			// lets LLVM keep their values in registers across stores through
			// other pointers:
			//   * the result storage, which is always new storage or a temporary
			//   * a read-only object, which is copied when the same object is also
			//     a MUTABLE argument or the changed object of a member function
			//   * an object the function owns, which is its own copy
			//   * the error slot
			// MUTABLE parameters and the object of a member function are not
			// marked noalias: two can refer to the same object, as in swap( a[i],
			// a[j] )
			auto const &layout = module->getDataLayout( );
			auto mark_object_ptr =
			  [&]( unsigned index, llvm::Type *pointee, bool writable ) {
				  fn->addParamAttr( index, llvm::Attribute::NonNull );
				  fn->addParamAttr( index, llvm::Attribute::NoUndef );
				  fn->addParamAttr( index,
				                    llvm::Attribute::getWithAlignment(
				                      ctx, layout.getABITypeAlign( pointee ) ) );
				  if( auto const bytes =
				        layout.getTypeAllocSize( pointee ).getFixedValue( );
				      bytes > 0 ) {
					  fn->addParamAttr( index,
					                    llvm::Attribute::getWithDereferenceableBytes( ctx, bytes ) );
				  }
				  if( writable ) {
					  fn->addParamAttr( index, llvm::Attribute::Writable );
				  }
			  };
			bool const safe_body = not f.is_unsafe and f.foreign_name.empty( ) and
			                       f.asm_template.empty( ) and f.intrinsic.empty( );
			unsigned arg = 0;
			if( result_passed ) {
				fn->addParamAttr( arg, llvm::Attribute::NoAlias );
				mark_object_ptr( arg, llvm_type( f.checked_result_type ), true );
				++arg;
			}
			if( me_passed ) {
				if( not passes_me_by_value( f ) ) {
					auto const owner_t = prog->types.find( f.owner->name, 0 );
					mark_object_ptr( arg, class_type( owner_t ), false );
					if( safe_body and not f.mutates_me and not f.is_constructor and
					    not f.is_destructor and is_deeply_readonly_type( owner_t ) ) {
						fn->addParamAttr( arg, llvm::Attribute::ReadOnly );
					}
				}
				++arg;
			}
			for( auto const &p : f.params ) {
				if( not passes_param( *p ) ) {
					continue;
				}
				if( not passes_param_by_value( f, *p ) ) {
					if( p->is_mutable ) {
						mark_object_ptr( arg, llvm_type( p->checked_type ), true );
					} else if( check::passed_by_pointer( p->checked_type ) ) {
						fn->addParamAttr( arg, llvm::Attribute::NoAlias );
						mark_object_ptr( arg, llvm_type( p->checked_type ), false );
						if( safe_body and not p->is_owned and not p->needs_copy and
						    is_deeply_readonly_type( p->checked_type ) ) {
							fn->addParamAttr( arg, llvm::Attribute::ReadOnly );
						}
					} else if( auto *pt = fn->getFunctionType( )->getParamType( arg );
					           pt->isIntegerTy( ) or pt->isFloatingPointTy( ) ) {
						fn->addParamAttr( arg, llvm::Attribute::NoUndef );
					}
				}
				++arg;
			}
			if( can_throw( f ) ) {
				fn->addParamAttr( arg, llvm::Attribute::NoAlias );
				mark_object_ptr( arg, error_type( error_payload( f ) ), true );
			}
			if( result->isIntegerTy( ) or result->isFloatingPointTy( ) ) {
				fn->addRetAttr( llvm::Attribute::NoUndef );
			}
		}
		if( has_invariant_boundary( f ) ) {
			auto *body = llvm::Function::Create( fn->getFunctionType( ),
			                                     llvm::Function::InternalLinkage,
			                                     fn->getName( ) + ".body",
			                                     module.get( ) );
			body->setAttributes( fn->getAttributes( ) );
			method_bodies[&f] = body;
			waiting_functions.emplace( body, &f );
		}
		return fn;
	}

	llvm::Function *generate_code_state::get_function(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		if( auto const it = functions.find( &f ); it != functions.end( ) ) {
			return it->second;
		}
		if( lazy_codegen ) {
			return declare_function( f );
		}
		return functions.at( &f );
	}

	llvm::Function *generate_code_state::get_method_body(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		if( auto const it = method_bodies.find( &f ); it != method_bodies.end( ) ) {
			return it->second;
		}
		if( lazy_codegen ) {
			(void)declare_function( f );
			return method_bodies.at( &f );
		}
		return method_bodies.at( &f );
	}

	compiled_module compile_module( check::program const &prog,
	                                compile_options const &options ) {
		auto state = generate_code_state( );
		state.prog = &prog;
		state.stack_limit = options.stack_limit;
		// A constant is the same however the program is compiled
		state.trap_overflow =
		  options.trap_overflow or not options.evaluate.empty( );
		state.has_avx = options.has_avx;
		state.has_avx2 = options.has_avx2;
		state.has_avx512bw = options.has_avx512bw;
		state.has_ssse3 = options.has_ssse3;
		state.has_simd128 = options.has_simd128;
		state.check_std_post =
		  options.check_std_post or not options.evaluate.empty( );
		state.trap_messages = options.trap_messages;
		state.source_paths = options.source_paths;
		state.no_inline = options.no_inline;
		state.evaluating = not options.evaluate.empty( );
		state.lazy_codegen = state.evaluating or prog.main != nullptr or
		                     not prog.exported_functions.empty( );
		if( not state.evaluating ) {
			for( auto const *f : prog.functions ) {
				for( auto const &p : f->params ) {
					state.called_directly.insert(
					  static_cast<ast::ASTNodeStatementFunctionUser const *>(
					    p->callback_adapter ) );
				}
				state.called_directly.insert(
				  ast::dyn_cast<ast::ASTNodeStatementFunctionUser>( f->foreign_free ) );
			}
			for( auto const &entry : prog.isolated ) {
				state.called_directly.insert( entry.adapter );
				for( auto const &error : entry.errors ) {
					state.called_directly.insert( error.send );
				}
			}
			state.called_directly.insert( prog.isolated_start );
			for( auto const &[t, ci] : prog.classes ) {
				state.called_directly.insert( ci.copy_constructor );
				state.called_directly.insert( ci.destructor );
			}
		}
		if( state.lazy_codegen ) {
			state.known_prog_functions.reserve( prog.functions.size( ) );
			for( auto const *f : prog.functions ) {
				state.known_prog_functions.insert( f );
			}
		}
		if( not options.triple.empty( ) ) {
			state.module->setTargetTriple( llvm::Triple( options.triple ) );
		}
		if( not options.data_layout.empty( ) ) {
			state.module->setDataLayout( options.data_layout );
		}
		if( options.debug or options.debug_locations ) {
			state.debug_begin( options.source_paths, not options.debug );
		}
		if( not state.lazy_codegen ) {
			// Declare every function first, so that calls can come before
			// definitions and functions can be recursive
			for( auto const *f : prog.functions ) {
				(void)state.declare_function( *f );
			}
			state.generate_object_functions( );
		}
		auto const generate_body =
		  [&]( ast::ASTNodeStatementFunctionUser const *f ) {
			  if( prog.incomplete.empty( ) ) {
				  (void)f->generate_code( state );
				  return;
			  }
			  // A function that uses a class that is still being checked cannot be
			  // part of what is worked out now
			  auto leave_out = [&] {
				  auto const trap_body = [&]( llvm::Function *fn ) {
					  fn->deleteBody( );
					  fn->setLinkage( llvm::Function::InternalLinkage );
					  state.builder.SetInsertPoint(
					    llvm::BasicBlock::Create( fn->getContext( ), "entry", fn ) );
					  state.builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
					  state.builder.CreateUnreachable( );
				  };
				  trap_body( state.get_function( *f ) );
				  if( auto it = state.method_bodies.find( f );
					    it != state.method_bodies.end( ) ) {
					  trap_body( it->second );
				  }
			  };
			  try {
				  (void)f->generate_code( state );
			  } catch( std::out_of_range const & ) {
				  leave_out( );
			  } catch( impl::compile_error const & ) { leave_out( ); }
		  };
		auto roots = std::vector<std::string>( );
		if( state.evaluating ) {
			// An evaluation runs only what it can reach, and there are many of them,
			// so a function's code is made when something reachable refers to it
			for( std::size_t n = 0; n < options.evaluate.size( ); ++n ) {
				state.generate_evaluation( *options.evaluate[n], n );
				roots.push_back( std::format( "basically_ctfe_entry_{}", n ) );
			}
			generate_reachable( state, roots, generate_body );
			if( prog.unanalysed ) {
				return { };
			}
		} else if( state.lazy_codegen ) {
			if( prog.main ) {
				generate_c_main( state, *prog.main );
				roots.push_back( "main" );
			}
			for( auto const *f : prog.exported_functions ) {
				ast::generate_export_wrapper( state, *f );
				roots.push_back( f->export_name );
			}
			generate_reachable( state, roots, generate_body );
		} else {
			for( auto const *f : prog.functions ) {
				generate_body( f );
			}
		}
		// The function of an ASM statement that is not called, such as one in a
		// branch for another target, is not kept, as its assembly could be
		// another target's
		for( auto &fn : llvm::make_early_inc_range( *state.module ) ) {
			if( fn.getName( ).starts_with( "__asm." ) and fn.use_empty( ) ) {
				fn.eraseFromParent( );
			}
		}
		// Nor are the functions of the declarations of intrinsics whose calls are
		// made where they are used
		if( not state.evaluating ) {
			for( auto const *f : prog.functions ) {
				if( f->intrinsic.starts_with( "llvm." ) or
				    f->intrinsic.starts_with( "atomic_" ) or
				    f->intrinsic == "target_has" or
				    f->intrinsic == "compile_read_file" or f->intrinsic == "assert" or
				    f->intrinsic == "likely" or f->intrinsic == "unlikely" or
				    f->intrinsic == "ensure" ) {
					if( auto it = state.functions.find( f );
					    it != state.functions.end( ) and it->second->use_empty( ) ) {
						it->second->eraseFromParent( );
						state.functions.erase( it );
					}
				}
			}
		}
		if( state.evaluating ) {
			state.instrument_evaluation( );
			remove_unused_functions( *state.module, roots );
		} else if( prog.main or not prog.exported_functions.empty( ) ) {
			remove_unused_functions( *state.module, roots );
			for( auto const &[fn, why] : state.unsupported ) {
				if( std::any_of( state.module->begin( ),
				                 state.module->end( ),
				                 [&]( llvm::Function const &f ) {
					                 return &f == fn;
				                 } ) ) {
					impl::do_error( why );
				}
			}
		} else {
			// A library keeps every function, so the program's own must all be
			// supported.  The prelude's that are not give a precondition violation
			for( auto const &[fn, why] : state.unsupported ) {
				for( auto const &[f, llvm_fn] : state.functions ) {
					if( llvm_fn == fn and not ast::is_system( f->file ) ) {
						impl::do_error( why );
					}
				}
			}
		}
		// The libraries that are needed, for the linker
		if( not state.evaluating ) {
			auto libraries = std::set<std::string>( );
			for( auto const &[name, library] : state.foreign_libraries ) {
				if( state.module->getFunction( name ) ) {
					libraries.insert( library );
				}
			}
			// The prelude's __utf8proc intrinsics call utf8proc
			for( auto const &f : *state.module ) {
				if( f.isDeclaration( ) and f.getName( ).starts_with( "utf8proc_" ) ) {
					libraries.insert( "utf8proc" );
					break;
				}
			}
			for( auto const &library : libraries ) {
				state.module->getOrInsertNamedMetadata( "llvm.dependent-libraries" )
				  ->addOperand( llvm::MDNode::get(
				    state.ctx, llvm::MDString::get( state.ctx, library ) ) );
			}
		}
		state.debug_finish( );
		expand_macros( *state.module );
		lower_dispatch_tables( *state.module );
		copy_large_values( *state.module );
		auto errors = std::string( );
		auto es = llvm::raw_string_ostream( errors );
		if( llvm::verifyModule( *state.module, &es ) ) {
			auto ir_text = std::string( );
			auto os = llvm::raw_string_ostream( ir_text );
			state.module->print( os, nullptr );
			impl::do_error( "Generated invalid IR:\n" + errors + "\n" + ir_text );
		}
		return compiled_module( std::move( state.owned_ctx ),
		                        std::move( state.module ) );
	}

	std::string compile( check::program const &prog,
	                     compile_options const &options ) {
		auto mod = compile_module( prog, options );
		if( not mod.module ) {
			return { };
		}
		auto result = std::string( );
		auto os = llvm::raw_string_ostream( result );
		mod.module->print( os, nullptr );
		return result;
	}
} // namespace daw::basically::compile
