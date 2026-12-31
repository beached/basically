// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/check.h"
#include "daw/basically/compile/generate_code_state.h"

// A lambda's object has, for each variable it captures, two pointers: where
// the variable is, and the storage of the lambda's own copy of it, or null.
// The lambda an expression makes refers to the function's variables, so they
// and it change the same variable.  A copy copies each variable into storage of
// its own, which it frees when it is destroyed.  Moving one takes over the
// variables it owns, and copies those it refers to.  So a lambda that leaves
// the function, which is always copied or moved, has its own variables, and
// none refers to a function that has ended.
//
// A variable that nothing uses after a lambda that is moved on or returned is
// itself moved into the lambda, when that is made.  That is how a lambda has an
// object that cannot be copied

namespace daw::basically::compile {
	bool generate_code_state::holds_captures( check::TypePtr t ) const {
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return holds_captures( prog->types.element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		return it != prog->classes.end( ) and it->second.is_lambda and
		       not it->second.captures.empty( );
	}

	llvm::Value *generate_code_state::capture_storage( check::TypePtr t ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto *type = llvm_type( t );
		auto const &layout = module->getDataLayout( );
		auto const size = layout.getTypeAllocSize( type ).getFixedValue( );
		auto const align = layout.getABITypeAlign( type ).value( );
		// No caller sees a null pointer: the program stops here instead
		auto const checked = [&]( llvm::Value *block ) {
			trap_if( builder.CreateIsNull( block ),
			         "alloc.failed",
			         std::format( "out of memory allocating {} ({} bytes)",
			                      t->display_name( ),
			                      size ) );
			return block;
		};
		if( align > 16 ) {
			// aligned_alloc wants a size that is a multiple of the alignment
			auto aligned_fn = module->getOrInsertFunction(
			  "aligned_alloc", llvm::FunctionType::get( ptr, { i64, i64 }, false ) );
			if( auto *fn = llvm::dyn_cast<llvm::Function>( aligned_fn.getCallee( ) );
			    fn ) {
				fn->addRetAttr( llvm::Attribute::NoAlias );
				fn->addParamAttr( 0, llvm::Attribute::AllocAlign );
				fn->addFnAttr( llvm::Attribute::getWithAllocKind(
				  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
				fn->addFnAttr(
				  llvm::Attribute::getWithAllocSizeArgs( ctx, 1, std::nullopt ) );
				fn->addFnAttr( "alloc-family", "malloc" );
			}
			return checked( builder.CreateCall(
			  aligned_fn,
			  { builder.getInt64( align ),
			    builder.getInt64( ( size + align - 1 ) / align * align ) } ) );
		}
		auto malloc_fn = module->getOrInsertFunction(
		  "malloc", llvm::FunctionType::get( ptr, { i64 }, false ) );
		if( auto *fn = llvm::dyn_cast<llvm::Function>( malloc_fn.getCallee( ) );
		    fn ) {
			fn->addRetAttr( llvm::Attribute::NoAlias );
			fn->addFnAttr( llvm::Attribute::getWithAllocKind(
			  ctx, llvm::AllocFnKind::Alloc | llvm::AllocFnKind::Uninitialized ) );
			fn->addFnAttr(
			  llvm::Attribute::getWithAllocSizeArgs( ctx, 0, std::nullopt ) );
			fn->addFnAttr( "alloc-family", "malloc" );
		}
		return checked( builder.CreateCall(
		  malloc_fn, { builder.getInt64( std::max<std::uint64_t>( size, 1 ) ) } ) );
	}

	void generate_code_state::require_leavable( check::TypePtr t ) const {
		auto const &ci = class_info( t );
		for( auto const &c : ci.captures ) {
			if( prog->moves.contains( c.source.get( ) ) or
			    ( not c.stays and copyable( c.decl->checked_type ) ) ) {
				continue;
			}
			auto const where = current_function
			                     ? std::format( "In {}: ", current_function->name )
			                     : std::string( );
			if( c.stays ) {
				impl::do_error(
				  std::format( "{}The {} cannot be copied or returned, as {}",
				               where,
				               t->display_name( ),
				               ci.not_copyable_reason ) );
			}
			impl::do_error(
			  std::format( "{}The {} cannot leave the function it is made in.  It "
			               "refers to {}, which cannot be copied, and is not "
			               "moved into it, as it is not a local variable that only "
			               "this lambda uses from there on",
			               where,
			               t->display_name( ),
			               c.decl->name ) );
		}
	}

	void generate_code_state::build_lambda( ast::ASTNodeExpressionLambda const &l,
	                                        llvm::Value *dest ) {
		auto const t = l.checked_type;
		auto const &ci = class_info( t );
		auto *st = class_type( t );
		auto *null =
		  llvm::ConstantPointerNull::get( llvm::PointerType::getUnqual( ctx ) );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const i = static_cast<unsigned>( 2 * n );
			if( auto *moved = take_moved( *ci.captures[n].source ); moved ) {
				// Nothing else uses it from here on, so it becomes the lambda's
				auto const ct = ci.captures[n].decl->checked_type;
				auto *owned = capture_storage( ct );
				move_object( ct, owned, moved );
				builder.CreateStore( owned, builder.CreateStructGEP( st, dest, i ) );
				builder.CreateStore( owned,
				                     builder.CreateStructGEP( st, dest, i + 1 ) );
				continue;
			}
			auto *place = address_of( *ci.captures[n].source );
			builder.CreateStore( place, builder.CreateStructGEP( st, dest, i ) );
			builder.CreateStore( null, builder.CreateStructGEP( st, dest, i + 1 ) );
		}
	}

	void generate_code_state::load_captures(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		if( not f.owner or not current_me ) {
			return;
		}
		auto const t = prog->types.find( f.owner->name, 0 );
		auto const it = t ? prog->classes.find( t ) : prog->classes.end( );
		if( it == prog->classes.end( ) or not it->second.is_lambda ) {
			return;
		}
		auto *st = class_type( t );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto const &captures = it->second.captures;
		for( std::size_t n = 0; n < captures.size( ); ++n ) {
			auto const &decl = *captures[n].decl;
			auto *place =
			  builder.CreateLoad( ptr,
			                      builder.CreateStructGEP(
			                        st, current_me, static_cast<unsigned>( 2 * n ) ),
			                      decl.name );
			storage[&decl] = place;
			debug_variable( decl, decl.name, decl.checked_type, place, 0 );
		}
	}

	void generate_code_state::define_lambda_functions( check::TypePtr t ) {
		auto const &ci = class_info( t );
		auto *st = class_type( t );
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto free_fn = module->getOrInsertFunction(
		  "free", llvm::FunctionType::get( builder.getVoidTy( ), { ptr }, false ) );
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
		};

		auto copy_value = [&]( check::TypePtr ct,
		                       llvm::Value *to,
		                       llvm::Value *from ) {
			if( check::is_object( ct ) ) {
				copy_object( ct, to, from );
			} else {
				builder.CreateStore( builder.CreateLoad( llvm_type( ct ), from ), to );
			}
		};

		// Moving one takes over the variables it owns, and copies the others
		auto *leave = leave_functions.at( t );
		begin( leave );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const &c = ci.captures[n];
			auto const ct = c.decl->checked_type;
			auto const i = static_cast<unsigned>( 2 * n );
			auto *to = leave->getArg( 0 );
			auto *from = leave->getArg( 1 );
			auto *owned =
			  builder.CreateLoad( ptr, builder.CreateStructGEP( st, from, i + 1 ) );
			auto *entry = builder.GetInsertBlock( );
			auto *refers = llvm::BasicBlock::Create( ctx, "refers", leave );
			auto *next = llvm::BasicBlock::Create( ctx, "next", leave );
			builder.CreateCondBr( builder.CreateIsNotNull( owned ), next, refers );
			builder.SetInsertPoint( refers );
			llvm::Value *made = nullptr;
			if( not c.stays and copyable( ct ) ) {
				made = capture_storage( ct );
				copy_value(
				  ct,
				  made,
				  builder.CreateLoad( ptr, builder.CreateStructGEP( st, from, i ) ) );
				refers = builder.GetInsertBlock( );
				builder.CreateBr( next );
			} else {
				// require_leavable makes sure that it owns this one
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				builder.CreateUnreachable( );
			}
			builder.SetInsertPoint( next );
			auto *place = builder.CreatePHI( ptr, 2 );
			place->addIncoming( owned, entry );
			if( made ) {
				place->addIncoming( made, refers );
			}
			builder.CreateStore( place, builder.CreateStructGEP( st, to, i ) );
			builder.CreateStore( place, builder.CreateStructGEP( st, to, i + 1 ) );
		}
		builder.CreateRetVoid( );

		// A copy has its own copy of each variable
		auto *copy = copy_functions.at( t );
		begin( copy );
		if( not ci.copyable ) {
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			builder.CreateUnreachable( );
		} else {
			auto *dest = copy->getArg( 0 );
			auto *src = copy->getArg( 1 );
			for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
				auto const ct = ci.captures[n].decl->checked_type;
				auto *storage_ptr = capture_storage( ct );
				auto const i = static_cast<unsigned>( 2 * n );
				auto *from =
				  builder.CreateLoad( ptr, builder.CreateStructGEP( st, src, i ) );
				copy_value( ct, storage_ptr, from );
				builder.CreateStore( storage_ptr,
				                     builder.CreateStructGEP( st, dest, i ) );
				builder.CreateStore( storage_ptr,
				                     builder.CreateStructGEP( st, dest, i + 1 ) );
			}
			builder.CreateRetVoid( );
		}

		// Destroying one frees the copies it owns
		auto *destroy = destroy_functions.at( t );
		begin( destroy );
		auto *object = destroy->getArg( 0 );
		for( std::size_t n = 0; n < ci.captures.size( ); ++n ) {
			auto const ct = ci.captures[n].decl->checked_type;
			auto *owned = builder.CreateLoad(
			  ptr,
			  builder.CreateStructGEP(
			    st, object, static_cast<unsigned>( 2 * n + 1 ) ) );
			auto *fn = builder.GetInsertBlock( )->getParent( );
			auto *free_it = llvm::BasicBlock::Create( ctx, "free", fn );
			auto *next = llvm::BasicBlock::Create( ctx, "next", fn );
			builder.CreateCondBr( builder.CreateIsNotNull( owned ), free_it, next );
			builder.SetInsertPoint( free_it );
			if( check::is_object( ct ) ) {
				destroy_object( ct, owned );
			}
			builder.CreateCall( free_fn, { owned } );
			builder.CreateBr( next );
			builder.SetInsertPoint( next );
		}
		builder.CreateRetVoid( );
	}

	namespace {
		[[nodiscard]] ast::ASTNodeExpression const *
		strip_brackets_expr( ast::ASTNodeExpression const *e ) {
			while( auto const *b =
			         dynamic_cast<ast::ASTNodeExpressionBracketed const *>( e ) ) {
				e = b->expression.get( );
			}
			return e;
		}
	} // namespace

	void generate_code_state::build_dispatch_table(
	  ast::ASTNodeExpressionFunctionCall const &c, llvm::Value *dest ) {
		auto const &ci = class_info( c.checked_type );
		auto *ptr_ty = llvm::PointerType::getUnqual( ctx );
		auto *null_ptr = llvm::ConstantPointerNull::get( ptr_ty );
		for( std::size_t i = 0; i < ci.members.size( ); ++i ) {
			auto *slot = member_address( dest, ci.members[i] );
			auto const *arg = strip_brackets_expr( c.params[i].get( ) );
			if( dynamic_cast<ast::ASTNodeExpressionLambda const *>( arg ) ) {
				generate_into( *arg, slot );
				continue;
			}
			// A local macro variable passed by name: borrow its capture pointers
			// directly (no heap copy, since the dispatch table is non-escaping in the
			// same function)
			auto const ht = ci.members[i]->checked_type;
			auto const &hci = class_info( ht );
			if( not hci.captures.empty( ) ) {
				auto *src = address_of( *c.params[i] );
				auto *st = class_type( ht );
				for( std::size_t k = 0; k < hci.captures.size( ); ++k ) {
					auto const idx = static_cast<unsigned>( 2 * k );
					auto *place = builder.CreateLoad(
					  ptr_ty, builder.CreateStructGEP( st, src, idx ) );
					builder.CreateStore( place,
					                     builder.CreateStructGEP( st, slot, idx ) );
					builder.CreateStore( null_ptr,
					                     builder.CreateStructGEP( st, slot, idx + 1 ) );
				}
			}
		}
	}

	llvm::Value *generate_code_state::emit_dispatch_call(
	  ast::ASTNodeExpressionMethodCall const &m, llvm::Value *sret ) {
		auto const n = m.dispatch_targets.size( );
		auto const &dt_ci = class_info( m.object->checked_type );
		bool const has_default = m.dispatch_default_target != nullptr;
		std::size_t const first_member = has_default ? 1U : 0U;
		auto const outer_temp_mark = temporaries.size( );
		auto *table_obj = object_address( *m.object, false );

		// Evaluate the index and compute out-of-range test
		auto const idx_t = m.params[0]->checked_type;
		auto *idx_raw = m.params[0]->generate_code( *this );
		auto const bits = idx_raw->getType( )->getIntegerBitWidth( );
		bool const is_signed = check::lane_is_signed( idx_t );
		llvm::Value *idx64 = nullptr;
		llvm::Value *outside = nullptr;
		if( bits > 64 ) {
			auto *limit = llvm::ConstantInt::get( idx_raw->getType( ), n );
			outside = builder.CreateICmpUGE( idx_raw, limit );
			idx64 = builder.CreateTrunc( idx_raw, builder.getInt64Ty( ) );
		} else {
			idx64 = bits == 64 ? idx_raw
			        : is_signed
			          ? builder.CreateSExt( idx_raw, builder.getInt64Ty( ) )
			          : builder.CreateZExt( idx_raw, builder.getInt64Ty( ) );
			auto *limit = builder.getInt64( n );
			outside = builder.CreateICmpUGE( idx64, limit );
		}
		if( not has_default ) {
			trap_if( outside,
			         "dispatch.index",
			         "dispatch index %lld out of range for table of size %lld",
			         { idx64, builder.getInt64( n ) },
			         place( ) );
		}

		// Evaluate forwarded arguments once before branching
		std::size_t const fwd_count = m.params.size( ) - 1U;
		auto arg_is_ptr = std::vector<bool>( fwd_count, false );
		auto arg_vals = std::vector<llvm::Value *>( fwd_count, nullptr );
		for( std::size_t k = 0; k < fwd_count; ++k ) {
			bool any_mutable = has_default and
			                   k < m.dispatch_default_target->params.size( ) and
			                   m.dispatch_default_target->params[k]->is_mutable;
			if( not any_mutable ) {
				for( auto const *target : m.dispatch_targets ) {
					if( k < target->params.size( ) and target->params[k]->is_mutable ) {
						any_mutable = true;
						break;
					}
				}
			}
			auto const arg_t = m.params[k + 1U]->checked_type;
			if( any_mutable or check::passed_by_pointer( arg_t ) ) {
				arg_is_ptr[k] = true;
				arg_vals[k] = address_of( *m.params[k + 1U] );
			} else {
				arg_vals[k] = m.params[k + 1U]->generate_code( *this );
			}
		}

		auto *fn = builder.GetInsertBlock( )->getParent( );
		auto *ptr_ty = llvm::PointerType::getUnqual( ctx );
		auto arms = std::vector<llvm::BasicBlock *>( n, nullptr );
		for( std::size_t i = 0; i < n; ++i ) {
			arms[i] = llvm::BasicBlock::Create(
			  ctx, std::format( "dispatch.arm.{}", i ), fn );
		}
		llvm::BasicBlock *default_arm =
		  has_default ? llvm::BasicBlock::Create( ctx, "dispatch.default", fn )
		              : nullptr;
		auto *done = llvm::BasicBlock::Create( ctx, "dispatch.done", fn );
		auto *unreach = llvm::BasicBlock::Create( ctx, "dispatch.unreachable", fn );
		{
			auto *saved_bb = builder.GetInsertBlock( );
			builder.SetInsertPoint( unreach );
			builder.CreateUnreachable( );
			builder.SetInsertPoint( saved_bb );
		}

		bool const has_result = m.checked_type != nullptr;
		bool const obj_result = has_result and check::is_object( m.checked_type );
		llvm::Value *result_slot = nullptr;
		if( obj_result ) {
			result_slot = sret ? sret
			                   : create_local( llvm_type( m.checked_type ),
			                                   "dispatch.res",
			                                   type_align( m.checked_type ) );
		} else if( has_result ) {
			result_slot = create_local( llvm_type( m.checked_type ),
			                            "dispatch.res",
			                            type_align( m.checked_type ) );
		}

		if( has_default ) {
			auto *in_range = llvm::BasicBlock::Create( ctx, "dispatch.inrange", fn );
			builder.CreateCondBr( outside, default_arm, in_range );
			builder.SetInsertPoint( in_range );
		}

		// Lowered to blockaddress + indirectbr after expand_macros so nested
		// dispatch tables and dispatch tables inside macros inline cleanly
		auto *sw =
		  builder.CreateSwitch( idx64, unreach, static_cast<unsigned>( n ) );
		for( std::size_t i = 0; i < n; ++i ) {
			sw->addCase( builder.getInt64( i ), arms[i] );
		}
		sw->setMetadata( "basically.dispatch", llvm::MDNode::get( ctx, { } ) );

		auto emit_handler_arm =
		  [&]( llvm::BasicBlock *arm_bb,
		       ast::ASTNodeStatementFunctionUser const &handler,
		       ast::ASTNodeStatementVar const *member ) {
			  builder.SetInsertPoint( arm_bb );
			  auto const arm_temp_mark = temporaries.size( );
			  auto arm_args = std::vector<llvm::Value *>( );
			  arm_args.reserve( fwd_count );
			  for( std::size_t k = 0; k < fwd_count; ++k ) {
				  auto const &param = *handler.params[k];
				  auto const arg_t = m.params[k + 1U]->checked_type;
				  if( param.is_mutable or
				      check::passed_by_pointer( param.checked_type ) ) {
					  arm_args.push_back( arg_vals[k] );
				  } else {
					  llvm::Value *v = arg_vals[k];
					  if( arg_is_ptr[k] ) {
						  v = builder.CreateLoad( llvm_type( arg_t ), v );
					  }
					  if( arg_t != param.checked_type ) {
						  v = widen( v, arg_t, param.checked_type );
					  }
					  arm_args.push_back( v );
				  }
			  }
			  auto *handler_ptr = member_address( table_obj, member );
			  auto *val = call_with( handler,
			                         arm_args,
			                         handler_ptr,
			                         obj_result ? result_slot : nullptr,
			                         false );
			  if( has_result and not obj_result and not block_terminated( ) ) {
				  builder.CreateStore( val, result_slot );
			  }
			  flush_temporaries( arm_temp_mark );
			  if( not block_terminated( ) ) {
				  builder.CreateBr( done );
			  }
		  };

		for( std::size_t i = 0; i < n; ++i ) {
			emit_handler_arm(
			  arms[i], *m.dispatch_targets[i], dt_ci.members[first_member + i] );
		}
		if( has_default ) {
			emit_handler_arm(
			  default_arm, *m.dispatch_default_target, dt_ci.members[0] );
		}

		builder.SetInsertPoint( done );
		flush_temporaries( outer_temp_mark );
		if( llvm::pred_empty( done ) ) {
			builder.CreateUnreachable( );
			return has_result ? llvm::PoisonValue::get(
			                      obj_result ? ptr_ty : llvm_type( m.checked_type ) )
			                  : nullptr;
		}
		if( not has_result ) {
			return nullptr;
		}
		if( obj_result ) {
			return result_slot;
		}
		return builder.CreateLoad(
		  llvm_type( m.checked_type ), result_slot, "dispatch.val" );
	}

	void generate_code_state::emit_dispatch_loop(
	  ast::ASTNodeExpressionMethodCall const &m,
	  ast::ASTNodeExpression const *break_cond, bool cond_is_dispatch_result ) {
		auto const n = m.dispatch_targets.size( );
		auto const &dt_ci = class_info( m.object->checked_type );
		bool const has_default = m.dispatch_default_target != nullptr;
		std::size_t const first_member = has_default ? 1U : 0U;
		auto *fn = builder.GetInsertBlock( )->getParent( );
		auto *ptr_ty = llvm::PointerType::getUnqual( ctx );

		auto arms = std::vector<llvm::BasicBlock *>( n, nullptr );
		for( std::size_t i = 0; i < n; ++i ) {
			arms[i] = llvm::BasicBlock::Create(
			  ctx, std::format( "dispatch.arm.{}", i ), fn );
		}
		llvm::BasicBlock *default_arm =
		  has_default ? llvm::BasicBlock::Create( ctx, "dispatch.default", fn )
		              : nullptr;
		auto *loop_end = llvm::BasicBlock::Create( ctx, "loop.end", fn );
		auto *unreach = llvm::BasicBlock::Create( ctx, "dispatch.unreachable", fn );
		{
			auto *saved_bb = builder.GetInsertBlock( );
			builder.SetInsertPoint( unreach );
			builder.CreateUnreachable( );
			builder.SetInsertPoint( saved_bb );
		}

		// Slots for table object pointer and forwarded arguments across indirectbr
		// edges
		auto *table_obj_slot = create_local( ptr_ty, "dispatch.obj" );
		std::size_t const fwd_count = m.params.size( ) - 1U;
		auto arg_is_ptr = std::vector<bool>( fwd_count, false );
		auto arg_slots = std::vector<llvm::AllocaInst *>( fwd_count, nullptr );
		for( std::size_t k = 0; k < fwd_count; ++k ) {
			bool any_mutable = has_default and
			                   k < m.dispatch_default_target->params.size( ) and
			                   m.dispatch_default_target->params[k]->is_mutable;
			if( not any_mutable ) {
				for( auto const *target : m.dispatch_targets ) {
					if( k < target->params.size( ) and target->params[k]->is_mutable ) {
						any_mutable = true;
						break;
					}
				}
			}
			auto const arg_t = m.params[k + 1U]->checked_type;
			if( any_mutable or check::passed_by_pointer( arg_t ) ) {
				arg_is_ptr[k] = true;
				arg_slots[k] =
				  create_local( ptr_ty, std::format( "dispatch.arg.{}", k ) );
			} else {
				arg_slots[k] = create_local( llvm_type( arg_t ),
				                             std::format( "dispatch.arg.{}", k ),
				                             type_align( arg_t ) );
			}
		}

		// Emits a full dispatch step (optional loop-exit check + index + bounds
		// check + indirectbr)
		auto emit_next_dispatch = [&]( std::string_view tag ) {
			if( break_cond ) {
				auto const cond_mark = temporaries.size( );
				auto *stop = break_cond->generate_code( *this );
				flush_temporaries( cond_mark );
				if( block_terminated( ) ) {
					return;
				}
				auto *go = llvm::BasicBlock::Create(
				  ctx, std::format( "dispatch.go.{}", tag ), fn );
				builder.CreateCondBr( stop, loop_end, go );
				builder.SetInsertPoint( go );
			}
			auto const step_mark = temporaries.size( );
			auto *table_obj = object_address( *m.object, false );
			builder.CreateStore( table_obj, table_obj_slot );

			auto const idx_t = m.params[0]->checked_type;
			auto *idx_raw = m.params[0]->generate_code( *this );
			auto const bits = idx_raw->getType( )->getIntegerBitWidth( );
			bool const is_signed = check::lane_is_signed( idx_t );
			llvm::Value *idx64 = nullptr;
			llvm::Value *outside = nullptr;
			if( bits > 64 ) {
				auto *limit = llvm::ConstantInt::get( idx_raw->getType( ), n );
				outside = builder.CreateICmpUGE( idx_raw, limit );
				idx64 = builder.CreateTrunc( idx_raw, builder.getInt64Ty( ) );
			} else {
				idx64 = bits == 64 ? idx_raw
				        : is_signed
				          ? builder.CreateSExt( idx_raw, builder.getInt64Ty( ) )
				          : builder.CreateZExt( idx_raw, builder.getInt64Ty( ) );
				auto *limit = builder.getInt64( n );
				outside = builder.CreateICmpUGE( idx64, limit );
			}
			if( not has_default ) {
				trap_if( outside,
				         "dispatch.index",
				         "dispatch index %lld out of range for table of size %lld",
				         { idx64, builder.getInt64( n ) },
				         place( ) );
			}

			for( std::size_t k = 0; k < fwd_count; ++k ) {
				if( arg_is_ptr[k] ) {
					builder.CreateStore( address_of( *m.params[k + 1U] ), arg_slots[k] );
				} else {
					builder.CreateStore( m.params[k + 1U]->generate_code( *this ),
					                     arg_slots[k] );
				}
			}
			flush_temporaries( step_mark );
			if( block_terminated( ) ) {
				return;
			}
			if( has_default ) {
				auto *in_range = llvm::BasicBlock::Create(
				  ctx, std::format( "dispatch.inrange.{}", tag ), fn );
				builder.CreateCondBr( outside, default_arm, in_range );
				builder.SetInsertPoint( in_range );
			}
			// Lowered to blockaddress + indirectbr after expand_macros
			auto *sw =
			  builder.CreateSwitch( idx64, unreach, static_cast<unsigned>( n ) );
			for( std::size_t i = 0; i < n; ++i ) {
				sw->addCase( builder.getInt64( i ), arms[i] );
			}
			sw->setMetadata( "basically.dispatch", llvm::MDNode::get( ctx, { } ) );
		};

		// Entry dispatch
		emit_next_dispatch( "entry" );

		// Per-handler arms, each ending with its own independent indirectbr
		bool const discarded_obj_result = not cond_is_dispatch_result and
		                                  m.checked_type and
		                                  check::is_object( m.checked_type );
		auto emit_loop_arm = [&]( llvm::BasicBlock *arm_bb,
		                          std::string_view tag,
		                          ast::ASTNodeStatementFunctionUser const &handler,
		                          ast::ASTNodeStatementVar const *member ) {
			builder.SetInsertPoint( arm_bb );
			auto const arm_temp_mark = temporaries.size( );
			auto *table_obj = builder.CreateLoad( ptr_ty, table_obj_slot );
			auto arm_args = std::vector<llvm::Value *>( );
			arm_args.reserve( fwd_count );
			for( std::size_t k = 0; k < fwd_count; ++k ) {
				auto const &param = *handler.params[k];
				auto const arg_t = m.params[k + 1U]->checked_type;
				if( param.is_mutable or
				    check::passed_by_pointer( param.checked_type ) ) {
					arm_args.push_back( builder.CreateLoad( ptr_ty, arg_slots[k] ) );
				} else {
					llvm::Value *v = nullptr;
					if( arg_is_ptr[k] ) {
						auto *p = builder.CreateLoad( ptr_ty, arg_slots[k] );
						v = builder.CreateLoad( llvm_type( arg_t ), p );
					} else {
						v = builder.CreateLoad( llvm_type( arg_t ), arg_slots[k] );
					}
					if( arg_t != param.checked_type ) {
						v = widen( v, arg_t, param.checked_type );
					}
					arm_args.push_back( v );
				}
			}
			llvm::Value *discard_slot = nullptr;
			if( discarded_obj_result ) {
				discard_slot = create_local( llvm_type( m.checked_type ),
				                             "dispatch.discard",
				                             type_align( m.checked_type ) );
			}
			auto *handler_ptr = member_address( table_obj, member );
			auto *val =
			  call_with( handler, arm_args, handler_ptr, discard_slot, false );
			if( discarded_obj_result and not block_terminated( ) ) {
				destroy_object( m.checked_type, discard_slot );
			}
			flush_temporaries( arm_temp_mark );
			if( not block_terminated( ) ) {
				if( cond_is_dispatch_result ) {
					auto *cont = llvm::BasicBlock::Create(
					  ctx, std::format( "dispatch.cont.{}", tag ), fn );
					builder.CreateCondBr( val, cont, loop_end );
					builder.SetInsertPoint( cont );
				}
				emit_next_dispatch( tag );
			}
		};

		for( std::size_t i = 0; i < n; ++i ) {
			emit_loop_arm( arms[i],
			               std::to_string( i ),
			               *m.dispatch_targets[i],
			               dt_ci.members[first_member + i] );
		}
		if( has_default ) {
			emit_loop_arm(
			  default_arm, "default", *m.dispatch_default_target, dt_ci.members[0] );
		}

		builder.SetInsertPoint( loop_end );
		if( llvm::pred_empty( loop_end ) ) {
			builder.CreateUnreachable( );
		}
	}
} // namespace daw::basically::compile

namespace daw::basically::ast {
	[[nodiscard]] llvm::Value *ASTNodeExpressionLambda::generate_code(
	  compile::generate_code_state &state ) const {
		return state.object_temporary( *this );
	}
} // namespace daw::basically::ast
