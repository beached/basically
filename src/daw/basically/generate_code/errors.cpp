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

#include <llvm/IR/DataLayout.h>
#include <llvm/IR/Intrinsics.h>
#include <llvm/IR/MDBuilder.h>
#include <llvm/Support/raw_ostream.h>
#include <llvm/Transforms/Utils/Cloning.h>

#include <algorithm>
#include <cctype>
#include <set>
#include <stdexcept>
#include <string>

namespace daw::basically::compile {
	namespace {
		[[nodiscard]] bool is_plain_element( check::TypePtr t ) {
			return check::is_numeric( t ) or check::is_boolean( t );
		}

		/// Fixed array members that need not be given their default value, as
		/// every constructor writes all of their elements before anything else
		/// can read them.  Only what is plainly safe is recognised: the writes
		/// come first in the constructor, and nothing before or inside them reads
		/// the object, calls anything or throws
		class constructor_writes {
			check::class_info const &ci;

			[[nodiscard]] static bool is_plain( check::TypePtr t ) {
				return t and ( check::is_numeric( t ) or check::is_boolean( t ) );
			}

			[[nodiscard]] static ast::ASTNode const *peel( ast::ASTNode const *n ) {
				while( auto const *b =
				         ast::dyn_cast<ast::ASTNodeExpressionBracketed>( n ) ) {
					n = b->expression.get( );
				}
				// The conversion to the type of a FOR's counter
				if( auto const *c =
				      ast::dyn_cast<ast::ASTNodeExpressionFunctionCall>( n );
				    c and c->identifier == "$Counter" and c->params.size( ) == 1 ) {
					return peel( c->params[0].get( ) );
				}
				return n;
			}

			[[nodiscard]] static std::optional<daw::uint128_t>
			literal( ast::ASTNode const *n ) {
				auto const *i =
				  ast::dyn_cast<ast::ASTNodeExpressionValueInteger>( peel( n ) );
				return i ? std::optional( i->raw_value( ) ) : std::nullopt;
			}

			[[nodiscard]] ast::ASTNodeStatementVar const *
			member( ast::ASTNode const *n ) const {
				ast::ASTNode const *declaration = nullptr;
				if( auto const *id = ast::dyn_cast<ast::ASTNodeIdentifier>( n ) ) {
					declaration = id->declaration;
				} else if( auto const *ma =
				             ast::dyn_cast<ast::ASTNodeExpressionMemberAccess>( n ) ) {
					auto const *self =
					  ast::dyn_cast<ast::ASTNodeIdentifier>( ma->object.get( ) );
					declaration = self and self->identifier_name == "self"
					                ? ma->declaration
					                : nullptr;
				}
				auto const it = std::ranges::find( ci.members, declaration );
				return it == ci.members.end( ) ? nullptr : *it;
			}

			/// Made from literals, numeric parameters and counter, with arithmetic
			[[nodiscard]] static bool is_simple( ast::ASTNode const *n,
			                                     ast::ASTNode const *counter ) {
				n = peel( n );
				if( ast::dyn_cast<ast::ASTNodeExpressionValueInteger>( n ) or
				    ast::dyn_cast<ast::ASTNodeExpressionValueFloat>( n ) or
				    ast::dyn_cast<ast::ASTNodeExpressionValueBoolean>( n ) ) {
					return true;
				}
				auto const *e = ast::dyn_cast<ast::ASTNodeExpression>( n );
				if( not e or not is_plain( e->checked_type ) ) {
					return false;
				}
				if( auto const *id = ast::dyn_cast<ast::ASTNodeIdentifier>( n ) ) {
					return ( counter and id->declaration == counter ) or
					       ast::dyn_cast<ast::ASTNodeStatementFunctionParam>(
					         id->declaration ) or
					       ast::dyn_cast<ast::ASTNodeStatementConst>( id->declaration );
				}
				if( auto const *op =
				      ast::dyn_cast<ast::ASTNodeExpressionOperatorBuiltin>( n ) ) {
					return ( op->identifier == "+" or op->identifier == "-" or
					         op->identifier == "*" ) and
					       op->left and is_simple( op->left.get( ), counter ) and
					       op->right and is_simple( op->right.get( ), counter );
				}
				// An operator that is built in, or the standard library's
				if( auto const *op =
				      ast::dyn_cast<ast::ASTNodeExpressionOperatorCall>( n ) ) {
					return ( op->identifier == "+" or op->identifier == "-" or
					         op->identifier == "*" ) and
					       ( not op->target or ast::is_system( op->target->file ) ) and
					       op->left and is_simple( op->left.get( ), counter ) and
					       op->right and is_simple( op->right.get( ), counter );
				}
				if( auto const *c =
				      ast::dyn_cast<ast::ASTNodeExpressionConvert>( n ) ) {
					return not c->target and not c->function and not c->constructor and
					       is_simple( c->expression.get( ), counter );
				}
				return false;
			}

			/// The member that n fills, when it is FOR i = 0 TO size, with nothing
			/// but member[i] = value in it
			[[nodiscard]] ast::ASTNodeStatementVar const *
			filled_by( ast::ASTNode const *n ) const {
				auto const *scope = ast::dyn_cast<ast::ASTNodeBlock>( n );
				if( not scope or scope->body.empty( ) ) {
					return nullptr;
				}
				auto const *entry = ast::dyn_cast<ast::ASTNodeStatementIfElseEndIf>(
				  scope->body.back( ).get( ) );
				if( not entry or entry->false_block or not entry->true_block or
				    entry->true_block->body.size( ) != 1 ) {
					return nullptr;
				}
				auto const *loop = ast::dyn_cast<ast::ASTNodeStatementLoopLoopEndLoop>(
				  entry->true_block->body[0].get( ) );
				auto const *within = ast::dyn_cast<ast::ASTNodeExpressionFunctionCall>(
				  entry->condition.get( ) );
				if( not loop or not within or
				    within->identifier != "__WithinBoundary" or
				    within->params.size( ) != 3 ) {
					return nullptr;
				}
				ast::ASTNodeStatementVar const *counter = nullptr;
				ast::ASTNode const *last = within->params[1].get( );
				ast::ASTNode const *step = within->params[2].get( );
				for( std::size_t k = 0; k + 1 < scope->body.size( ); ++k ) {
					auto const *v =
					  ast::dyn_cast<ast::ASTNodeStatementVar>( scope->body[k].get( ) );
					if( not v ) {
						continue;
					}
					auto const &name = v->identifier->identifier_name;
					if( v->is_loop_counter ) {
						counter = v;
					} else if( name == "$last" ) {
						last = v->rhs.get( );
					} else if( name == "$step" ) {
						step = v->rhs.get( );
					} else {
						return nullptr;
					}
				}
				if( not counter or
				    literal( counter->rhs.get( ) ) != daw::uint128_t{ 0U } or
				    literal( step ) != daw::uint128_t{ 1U } or
				    loop->loop_body->body.empty( ) ) {
					return nullptr;
				}
				ast::ASTNodeStatementVar const *result = nullptr;
				for( auto const &item : loop->loop_body->body ) {
					ast::ASTNode const *statement = item.get( );
					ast::ASTNodeStatementVar const *index = nullptr;
					// The checking pass may put the index in a VAR before the write
					if( auto const *block = ast::dyn_cast<ast::ASTNodeBlock>( statement );
					    block and block->body.size( ) == 2 ) {
						index =
						  ast::dyn_cast<ast::ASTNodeStatementVar>( block->body[0].get( ) );
						auto const *from = index ? ast::dyn_cast<ast::ASTNodeIdentifier>( index->rhs.get( ) )
						                     : nullptr;
						if( not from or from->declaration != counter ) {
							return nullptr;
						}
						statement = block->body[1].get( );
					}
					auto const *a =
					  ast::dyn_cast<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
					    statement );
					auto const *ix =
					  a ? ast::dyn_cast<ast::ASTNodeExpressionIndex>( a->left.get( ) )
					    : nullptr;
					if( not ix or ix->indices.size( ) != 1 or ix->created_element or
					    not is_simple( a->right.get( ), counter ) ) {
						return nullptr;
					}
					auto const *m = member( ix->target.get( ) );
					auto const *at =
					  ast::dyn_cast<ast::ASTNodeIdentifier>( ix->indices[0].get( ) );
					if( not m or ( result and m != result ) or not at or
					    at->declaration !=
					      ( index ? static_cast<ast::ASTNode const *>( index )
					              : counter ) or
					    not check::is_fixed_array( m->checked_type ) or
					    not is_count_of( last, m ) ) {
						return nullptr;
					}
					result = m;
				}
				return result;
			}

			/// Whether n is m's number of elements, as a literal or m.size( )
			[[nodiscard]] bool
			is_count_of( ast::ASTNode const *n,
			             ast::ASTNodeStatementVar const *m ) const {
				if( auto const *call =
				      ast::dyn_cast<ast::ASTNodeExpressionMethodCall>( peel( n ) ) ) {
					return call->method == "size" and call->params.empty( ) and
					       member( call->object.get( ) ) == m;
				}
				return literal( n ) == daw::uint128_t{ static_cast<std::uint64_t>(
				                         check::fixed_count( m->checked_type ) ) };
			}

			[[nodiscard]] bool
			writes_first( ast::ASTNodeStatementFunctionUser const &f,
			              ast::ASTNodeStatementVar const *wanted ) const {
				// A contract may read the object before the constructor runs
				if( not f.contracts.empty( ) or not f.body ) {
					return false;
				}
				for( auto const &statement : f.body->body ) {
					if( auto const *filled = filled_by( statement.get( ) ); filled ) {
						if( filled == wanted ) {
							return true;
						}
						continue;
					}
					auto const *a =
					  ast::dyn_cast<ast::ASTNodeExpressionOperatorBuiltinAssignment>(
					    statement.get( ) );
					if( not a or not member( a->left.get( ) ) or
					    not is_simple( a->right.get( ), nullptr ) ) {
						return false;
					}
				}
				return false;
			}

		public:
			explicit constructor_writes( check::class_info const &info )
			  : ci( info ) {}

			[[nodiscard]] bool
			every_constructor_fills( ast::ASTNodeStatementVar const *m ) const {
				return not ci.constructors.empty( ) and
				       std::ranges::all_of( ci.constructors,
				                            [&]( auto const *f ) {
					                            return writes_first( *f, m );
				                            } ) and
				       ( not ci.copy_constructor or
				         writes_first( *ci.copy_constructor, m ) );
			}
		};

		// Sizes come from the default layout, where pointers are at most 64 bits,
		// so that they are big enough on any target
		[[nodiscard]] std::uint64_t value_size( llvm::Type *t ) {
			return llvm::DataLayout( "" ).getTypeAllocSize( t ).getFixedValue( );
		}
	} // namespace

	bool generate_code_state::is_boxed_error( check::TypePtr t ) {
		return value_size( llvm_type( t ) ) > error_inline_limit or
		       type_align( t ) > 16;
	}

	std::uint64_t
	generate_code_state::error_payload( std::set<check::TypePtr> const &types ) {
		std::uint64_t result = 8;
		for( auto const t : types ) {
			if( not is_boxed_error( t ) ) {
				result = std::max( result, value_size( llvm_type( t ) ) );
			}
		}
		return result;
	}

	std::uint64_t generate_code_state::error_payload( ) {
		return error_payload( std::set<check::TypePtr>(
		  prog->thrown_types.begin( ), prog->thrown_types.end( ) ) );
	}

	std::uint64_t generate_code_state::error_payload(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto const it = prog->slots.find( &f );
		return it == prog->slots.end( ) ? 8 : error_payload( it->second );
	}

	llvm::StructType *generate_code_state::error_type( std::uint64_t payload ) {
		auto &result = error_structs[payload];
		if( not result ) {
			auto *i64 = llvm::Type::getInt64Ty( ctx );
			result = llvm::StructType::create(
			  ctx,
			  { i64,
			    i64,
			    llvm::ArrayType::get( llvm::Type::getInt8Ty( ctx ), payload ) },
			  "Error" );
		}
		return result;
	}

	bool generate_code_state::can_throw(
	  ast::ASTNodeStatementFunctionUser const &f ) const {
		return prog->throws.contains( &f );
	}

	std::uint64_t generate_code_state::current_error_payload( ) {
		if( not try_targets.empty( ) ) {
			return try_targets.back( ).payload;
		}
		// Without a function this is main, which reports what Main throws
		return error_payload( current_function ? *current_function : *prog->main );
	}

	llvm::Value *generate_code_state::current_error_slot( ) {
		if( not try_targets.empty( ) ) {
			return try_targets.back( ).slot;
		}
		if( not error_slot ) {
			auto *f = builder.GetInsertBlock( )->getParent( );
			auto &entry = f->getEntryBlock( );
			auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
			auto *slot = entry_builder.CreateAlloca(
			  error_type( current_error_payload( ) ), nullptr, "error" );
			slot->setAlignment( llvm::Align( 16 ) );
			error_slot = slot;
		}
		return error_slot;
	}

	llvm::BasicBlock *generate_code_state::begin_constant_value( ) {
		if( not evaluating ) {
			return nullptr;
		}
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto &entry = f->getEntryBlock( );
		auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
		auto const payload = error_payload( );
		auto *slot = entry_builder.CreateAlloca(
		  error_type( payload ), nullptr, "constant.error" );
		slot->setAlignment( llvm::Align( 16 ) );
		auto *handler = llvm::BasicBlock::Create( ctx, "constant.threw", f );
		try_targets.push_back( { scopes.size( ), handler, slot, payload } );
		return handler;
	}

	void
	generate_code_state::end_constant_value( ast::ASTNodeStatementConst const &c,
	                                         llvm::BasicBlock *handler ) {
		if( not handler ) {
			return;
		}
		try_targets.pop_back( );
		if( llvm::pred_empty( handler ) ) {
			handler->eraseFromParent( );
			return;
		}
		auto const saved = builder.saveIP( );
		builder.SetInsertPoint( handler );
		trap_if( builder.getTrue( ),
		         "constant.threw",
		         std::format( "const {} threw an error", c.name ) );
		builder.CreateUnreachable( );
		builder.restoreIP( saved );
	}

	llvm::Value *generate_code_state::error_tag( llvm::Value *slot ) {
		return builder.CreateStructGEP( error_type( ), slot, 0, "tag" );
	}

	llvm::Value *generate_code_state::error_storage( llvm::Value *slot ) {
		return builder.CreateStructGEP( error_type( ), slot, 2, "thrown" );
	}

	llvm::Value *generate_code_state::error_value( llvm::Value *slot,
	                                               check::TypePtr t ) {
		auto *storage_address = error_storage( slot );
		if( not is_boxed_error( t ) ) {
			return storage_address;
		}
		return builder.CreateLoad(
		  builder.getPtrTy( ), storage_address, "thrown.block" );
	}

	llvm::Value *generate_code_state::new_error_block( check::TypePtr t ) {
		return capture_storage( t );
	}

	unsigned generate_code_state::tag_of( check::TypePtr t ) const {
		auto const &types = prog->thrown_types;
		auto it = std::find( types.begin( ), types.end( ), t );
		daw_fail_if( it == types.end( ), "Unexpected type that is not thrown" );
		return static_cast<unsigned>( it - types.begin( ) ) + 1U;
	}

	void generate_code_state::destroy_error( llvm::Value *slot ) {
		if( not error_destroy ) {
			auto saved_block = builder.GetInsertBlock( );
			auto saved_point = builder.GetInsertPoint( );
			auto saved_location = builder.getCurrentDebugLocation( );
			builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			auto *ptr = llvm::PointerType::getUnqual( ctx );
			error_destroy = llvm::Function::Create(
			  llvm::FunctionType::get( llvm::Type::getVoidTy( ctx ), { ptr }, false ),
			  llvm::Function::InternalLinkage,
			  "error.destroy",
			  module.get( ) );
			builder.SetInsertPoint(
			  llvm::BasicBlock::Create( ctx, "entry", error_destroy ) );
			auto *arg = error_destroy->getArg( 0 );
			auto *done = llvm::BasicBlock::Create( ctx, "done", error_destroy );
			auto *sw = builder.CreateSwitch(
			  builder.CreateLoad( builder.getInt64Ty( ), error_tag( arg ) ), done );
			for( auto const t : prog->thrown_types ) {
				if( not needs_destroy( t ) and not is_boxed_error( t ) ) {
					continue;
				}
				auto *block = llvm::BasicBlock::Create( ctx, "destroy", error_destroy );
				sw->addCase( builder.getInt64( tag_of( t ) ), block );
				builder.SetInsertPoint( block );
				auto *value = error_value( arg, t );
				if( needs_destroy( t ) ) {
					destroy_object( t, value );
				}
				if( is_boxed_error( t ) ) {
					free_boxed( value );
				}
				builder.CreateBr( done );
			}
			builder.SetInsertPoint( done );
			builder.CreateRetVoid( );
			builder.SetInsertPoint( saved_block, saved_point );
			builder.SetCurrentDebugLocation( saved_location );
		}
		builder.CreateCall( error_destroy, { slot } );
	}

	llvm::Type *generate_code_state::result_type(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto const t = f.checked_result_type;
		auto *result = t and not check::is_object( t ) ? llvm_type( t ) : nullptr;
		if( not can_throw( f ) ) {
			return result ? result : builder.getVoidTy( );
		}
		auto *failed = builder.getInt1Ty( );
		return result ? static_cast<llvm::Type *>(
		                  llvm::StructType::get( ctx, { result, failed } ) )
		              : failed;
	}

	namespace {
		/// The flag to return for success.  Just after a call's error check, it is
		/// that call's flag, which is known to be false and is already where it has
		/// to be returned.  check_error freezes it so that LLVM does not see that,
		/// and write false over it
		[[nodiscard]] llvm::Value *success_flag( llvm::IRBuilder<> &builder ) {
			auto *block = builder.GetInsertBlock( );
			if( auto *from = block->getSinglePredecessor( ); from ) {
				auto *br = llvm::dyn_cast<llvm::BranchInst>( from->getTerminator( ) );
				if( br and br->isConditional( ) and br->getSuccessor( 1 ) == block ) {
					auto *kept =
					  llvm::dyn_cast_or_null<llvm::FreezeInst>( br->getPrevNode( ) );
					if( kept and kept->getOperand( 0 ) == br->getCondition( ) ) {
						return kept;
					}
				}
			}
			return builder.getFalse( );
		}
	} // namespace

	void generate_code_state::give_result( llvm::Value *result ) {
		if( not current_function or not can_throw( *current_function ) ) {
			if( result ) {
				builder.CreateRet( result );
			} else {
				builder.CreateRetVoid( );
			}
			return;
		}
		if( not result ) {
			builder.CreateRet( success_flag( builder ) );
			return;
		}
		auto *given = builder.GetInsertBlock( )->getParent( )->getReturnType( );
		auto *both =
		  builder.CreateInsertValue( llvm::PoisonValue::get( given ), result, 0 );
		builder.CreateRet(
		  builder.CreateInsertValue( both, success_flag( builder ), 1 ) );
	}

	void generate_code_state::give_error( ) {
		auto *given = builder.GetInsertBlock( )->getParent( )->getReturnType( );
		if( not given->isStructTy( ) ) {
			builder.CreateRet( builder.getTrue( ) );
			return;
		}
		builder.CreateRet( builder.CreateInsertValue(
		  llvm::PoisonValue::get( given ), builder.getTrue( ), 1 ) );
	}

	generate_code_state::call_outcome
	generate_code_state::split_outcome( llvm::Value *given ) {
		if( not given->getType( )->isStructTy( ) ) {
			return { nullptr, given };
		}
		return { builder.CreateExtractValue( given, 0 ),
		         builder.CreateExtractValue( given, 1, "failed" ) };
	}

	void generate_code_state::check_error( llvm::Value *has_failed,
	                                       bool traced ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto *failed = llvm::BasicBlock::Create( ctx, "failed", f );
		auto *ok = llvm::BasicBlock::Create( ctx, "ok", f );
		// Must be just before the branch, for success_flag to find it
		builder.CreateFreeze( has_failed, "passed" );
		builder.CreateCondBr(
		  has_failed,
		  failed,
		  ok,
		  llvm::MDBuilder( ctx ).createUnlikelyBranchWeights( ) );
		builder.SetInsertPoint( failed );
		if( traced ) {
			trace_error( current_error_slot( ) );
		}
		propagate( );
		builder.SetInsertPoint( ok );
	}

	void generate_code_state::propagate( ) {
		// The temporaries made so far, which are not written back
		for( auto n = temporaries.size( ); n > 0; --n ) {
			auto const &c = temporaries[n - 1];
			if( c.free_block ) {
				free_boxed( c.object );
			} else {
				destroy_object( c.type, c.object );
			}
		}
		if( not try_targets.empty( ) ) {
			auto const target = try_targets.back( );
			emit_cleanups( target.depth );
			builder.CreateBr( target.handler );
			return;
		}
		daw_fail_if( not current_function or not can_throw( *current_function ),
		             "Unexpected error in " +
		               ( current_function ? mangled_name( *current_function )
		                                  : std::string( "main" ) ) +
		               ", which cannot throw" );
		emit_cleanups( 0 );
		if( current_function->is_constructor ) {
			// The object was never made, so its destructor does not run, but its
			// member variables were
			for( auto const &[t, ci] : prog->classes ) {
				if( ci.decl != current_function->owner ) {
					continue;
				}
				for( auto it = ci.members.rbegin( ); it != ci.members.rend( ); ++it ) {
					if( check::is_object( ( *it )->checked_type ) ) {
						destroy_object( ( *it )->checked_type,
						                member_address( current_me, *it ) );
					}
				}
			}
		}
		give_error( );
	}

	void generate_code_state::generate_finally( ast::ASTNodeStatementTry const &t,
	                                            std::size_t depth ) {
		// It runs outside the TRY, so an error in it, which it catches itself,
		// does not come back here
		auto saved_scopes = scopes;
		auto saved_targets = try_targets;
		auto saved_temporaries = std::exchange( temporaries, { } );
		scopes.resize( depth );
		std::erase_if( try_targets, [&]( try_target const &target ) {
			return target.depth > depth;
		} );
		// The error that is leaving stays where it is: nothing in a FINALLY can
		// throw out of it, and its TRY blocks have their own slots
		(void)t.finally_body->generate_code( *this );
		scopes = std::move( saved_scopes );
		try_targets = std::move( saved_targets );
		temporaries = std::move( saved_temporaries );
	}

	void generate_code_state::add_cleanup( llvm::Value *object, check::TypePtr t,
	                                       ast::ASTNode const *decl ) {
		if( needs_destroy( t ) ) {
			auto c = cleanup{ object, t, decl };
			if( auto it = drop_flags.find( decl );
			    decl and it != drop_flags.end( ) ) {
				c.flag = it->second;
			}
			scopes.back( ).push_back( std::move( c ) );
		}
	}

	void generate_code_state::flush_temporaries( std::size_t mark ) {
		if( not block_terminated( ) ) {
			// Most recent first: an element is written back before the object it
			// is an element of, and before its temporary is destroyed
			while( temporaries.size( ) > mark ) {
				// Taken off first, so that an error in a write back does not destroy
				// it again
				auto const c = temporaries.back( );
				temporaries.pop_back( );
				if( c.setter ) {
					auto values = c.indices;
					values.push_back(
					  check::passed_by_pointer( c.type )
					    ? c.object
					    : builder.CreateLoad( llvm_type( c.type ), c.object ) );
					(void)call_with( *c.setter, values, c.me, nullptr );
				} else {
					destroy_object( c.type, c.object );
				}
			}
		}
		temporaries.resize( mark );
	}

	llvm::Value *generate_code_state::class_element(
	  ast::ASTNodeStatementFunctionUser const &getter,
	  ast::ASTNodeStatementFunctionUser const *setter, llvm::Value *me,
	  std::vector<llvm::Value *> const &indices ) {
		auto const t = getter.checked_result_type;
		auto *slot = create_local( llvm_type( t ), "element" );
		if( check::is_object( t ) ) {
			(void)call_with( getter, indices, me, slot );
			temporaries.push_back( { slot, t, nullptr } );
		} else {
			builder.CreateStore( call_with( getter, indices, me, nullptr ), slot );
		}
		if( setter ) {
			temporaries.push_back( { slot, t, nullptr, setter, me, indices } );
		}
		return slot;
	}

	void
	generate_code_state::ensure_object_functions_declared( check::TypePtr t ) {
		if( not lazy_codegen ) {
			return;
		}
		if( not declared_object_types.insert( t ).second ) {
			return;
		}
		if( not t or t->number ) {
			return;
		}
		auto inner = t;
		while( check::is_array( inner ) or check::is_fixed_array( inner ) ) {
			inner = element_of( inner );
		}
		if( prog->incomplete.contains( inner ) ) {
			return;
		}
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *void_t = llvm::Type::getVoidTy( ctx );
		auto const &layout = module->getDataLayout( );
		auto mark_ptr = [&]( llvm::Function *fn,
		                     unsigned index,
		                     llvm::Type *pointee,
		                     bool writable ) {
			fn->addParamAttr( index, llvm::Attribute::NonNull );
			fn->addParamAttr( index, llvm::Attribute::NoUndef );
			fn->addParamAttr( index,
			                  llvm::Attribute::getWithAlignment(
			                    ctx, layout.getABITypeAlign( pointee ) ) );
			if( auto const bytes =
			      layout.getTypeAllocSize( pointee ).getFixedValue( );
			    bytes > 0 ) {
				fn->addParamAttr(
				  index, llvm::Attribute::getWithDereferenceableBytes( ctx, bytes ) );
			}
			if( writable ) {
				fn->addParamAttr( index, llvm::Attribute::Writable );
			}
		};
		auto declare = [&]( std::string const &name,
		                    unsigned params,
		                    llvm::Type *pointee = nullptr ) {
			auto *fn = llvm::Function::Create(
			  llvm::FunctionType::get(
			    void_t, std::vector<llvm::Type *>( params, ptr ), false ),
			  llvm::Function::InternalLinkage,
			  name,
			  module.get( ) );
			if( pointee and not evaluating ) {
				mark_ptr( fn, 0, pointee, true );
				if( params > 1 ) {
					mark_ptr( fn, 1, pointee, false );
				}
			}
			pending_object_fn_types.emplace( fn, t );
			return fn;
		};
		if( t->rank > 0 ) {
			auto const name = t->display_name( );
			auto *pointee = array_type( t->rank );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			if( not evaluating ) {
				copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
				if( is_deeply_readonly_type( t ) ) {
					copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
				}
			}
			destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			auto *reserve_fn = llvm::Function::Create(
			  llvm::FunctionType::get(
			    void_t,
			    { ptr, llvm::Type::getInt64Ty( ctx ), llvm::Type::getInt64Ty( ctx ) },
			    false ),
			  llvm::Function::InternalLinkage,
			  name + ".$reserve",
			  module.get( ) );
			if( not evaluating ) {
				mark_ptr( reserve_fn, 0, pointee, true );
			}
			reserve_functions[t] = reserve_fn;
			pending_object_fn_types.emplace( reserve_fn, t );
			auto resize_params = std::vector<llvm::Type *>(
			  t->rank + 1U, llvm::Type::getInt64Ty( ctx ) );
			resize_params[0] = ptr;
			auto *resize_fn = llvm::Function::Create(
			  llvm::FunctionType::get( void_t, resize_params, false ),
			  llvm::Function::InternalLinkage,
			  name + ".$resize",
			  module.get( ) );
			if( not evaluating ) {
				mark_ptr( resize_fn, 0, pointee, true );
			}
			resize_functions[t] = resize_fn;
			pending_object_fn_types.emplace( resize_fn, t );
		} else if( check::is_fixed_array( t ) ) {
			auto const name = t->display_name( );
			auto const element = element_of( t );
			auto *pointee = llvm_type( t );
			if( check::is_object( element ) ) {
				init_functions[t] = declare( name + ".$init", 1, pointee );
			}
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			if( not evaluating ) {
				copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
				if( is_deeply_readonly_type( t ) ) {
					copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
				}
			}
			if( needs_destroy( element ) ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		} else if( auto const it = prog->classes.find( t );
		           it != prog->classes.end( ) ) {
			auto const &ci = it->second;
			auto const &name = ci.decl->name;
			auto *pointee = class_type( t );
			init_functions[t] = declare( name + ".$init", 1, pointee );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			if( not evaluating ) {
				copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
				if( is_deeply_readonly_type( t ) and not ci.copy_constructor ) {
					copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
				}
			}
			if( ci.is_lambda and not ci.captures.empty( ) ) {
				leave_functions[t] = declare( name + ".$leave", 2, pointee );
				if( not evaluating ) {
					leave_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
					leave_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
				}
			}
			if( ci.needs_destroy ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		}
	}

	void generate_code_state::define_object_functions_for( check::TypePtr t ) {
		if( not defined_object_types.insert( t ).second ) {
			return;
		}
		if( t->rank > 0 ) {
			define_array_functions( t );
			scopes.clear( );
			return;
		}
		if( check::is_fixed_array( t ) ) {
			define_fixed_functions( t );
			scopes.clear( );
			return;
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) ) {
			return;
		}
		auto const &ci = it->second;
		auto begin = [&]( llvm::Function *f ) {
			builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", f ) );
			current_function = nullptr;
			current_me = nullptr;
			error_slot = nullptr;
			try_targets.clear( );
			scopes.clear( );
			push_scope( );
		};
		if( ci.is_lambda and not ci.captures.empty( ) ) {
			// Only the lambda expression makes one
			begin( init_functions.at( t ) );
			builder.CreateRetVoid( );
			define_lambda_functions( t );
			scopes.clear( );
			return;
		}
		// Member initializers, in declaration order
		auto *init = init_functions.at( t );
		begin( init );
		bool const is_union =
		  not ci.is_lambda and ci.decl->layout == ast::ClassLayout::Union;
		bool const is_variant =
		  not ci.is_lambda and ci.decl->layout == ast::ClassLayout::Variant;
		if( is_union ) {
			(void)mark_number(
			  builder.CreateStore( default_value( t ), init->getArg( 0 ) ) );
		}
		if( is_variant ) {
			// The first alternative, when it has a default value
			builder.CreateMemSet( init->getArg( 0 ),
			                      builder.getInt8( 0 ),
			                      object_size( t ),
			                      llvm::MaybeAlign( ) );
			auto const *first = ci.alternatives.front( );
			if( ci.has_default_constructor and not first->is_unit_alternative ) {
				auto *field = member_address( init->getArg( 0 ), first );
				if( check::is_object( first->checked_type ) ) {
					construct_default( first->checked_type, field );
				} else {
					builder.CreateStore( default_value( first->checked_type ), field );
				}
				flush_temporaries( 0 );
			}
		}
		for( auto const *m : ci.members ) {
			if( is_union or is_variant ) {
				break;
			}
			if( m == ci.maybe ) {
				// Made when it is assigned
				if( ci.is_boxed ) {
					clear_boxed( ci, init->getArg( 0 ) );
				}
				continue;
			}
			auto const mt = m->checked_type;
			// Constant evaluation never sees memory that was not written
			if( not evaluating and not ci.is_lambda and not m->rhs and
			    check::is_fixed_array( mt ) and
			    is_plain_element( prog->types.element_of( mt ) ) and
			    constructor_writes( ci ).every_constructor_fills( m ) ) {
				continue;
			}
			auto *field = member_address( init->getArg( 0 ), m );
			if( check::is_object( mt ) ) {
				if( m->rhs ) {
					generate_into( *m->rhs, field );
				} else {
					construct_default( mt, field );
				}
			} else {
				builder.CreateStore(
				  m->rhs ? generate_as( *m->rhs, mt ) : default_value( mt ), field );
			}
			flush_temporaries( 0 );
		}
		builder.CreateRetVoid( );

		// Goes on only when there is a value, which returns otherwise
		auto when_present = [&]( llvm::Value *object ) {
			auto *f = builder.GetInsertBlock( )->getParent( );
			auto *has_value = llvm::BasicBlock::Create( ctx, "has_value", f );
			auto *empty = llvm::BasicBlock::Create( ctx, "empty", f );
			builder.CreateCondBr( has_maybe( ci, object ), has_value, empty );
			builder.SetInsertPoint( empty );
			builder.CreateRetVoid( );
			builder.SetInsertPoint( has_value );
		};

		// A copy copies each member.  A class that cannot be copied is never
		// copied, and one with a copy constructor runs it
		auto *copy = copy_functions.at( t );
		begin( copy );
		auto *dest = copy->getArg( 0 );
		auto *src = copy->getArg( 1 );
		if( ci.copy_constructor ) {
			auto copy_args = std::vector<llvm::Value *>{ src };
			builder.CreateCall( init_functions.at( t ), { dest } );
			emit_contracts( *ci.copy_constructor, false, nullptr, &copy_args, dest );
			auto const saved_old =
			  capture_contract_old( *ci.copy_constructor, &copy_args, dest );
			builder.CreateCall( get_function( *ci.copy_constructor ), { dest, src } );
			emit_contracts( *ci.copy_constructor, true, nullptr, &copy_args, dest );
			restore_contract_old( saved_old );
			if( ci.decl->invariant_fn ) {
				emit_invariants( *ci.decl, dest, true, true );
			}
			builder.CreateRetVoid( );
		} else if( not ci.copyable ) {
			builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			builder.CreateUnreachable( );
		} else if( is_union ) {
			// The bytes, whatever they are
			(void)mark_number( builder.CreateStore(
			  mark_number( builder.CreateLoad( class_type( t ), src ) ), dest ) );
			builder.CreateRetVoid( );
		} else if( is_variant ) {
			// The bytes, then a copy of its own of the payload that is held
			builder.CreateMemCpy(
			  dest, llvm::MaybeAlign( ), src, llvm::MaybeAlign( ), object_size( t ) );
			for_held_payload(
			  ci,
			  src,
			  []( auto const &alt ) {
				  return check::is_object( alt.checked_type );
			  },
			  [&]( auto const &alt ) {
				  copy_object( alt.checked_type,
					             member_address( dest, &alt ),
					             member_address( src, &alt ) );
			  } );
			builder.CreateRetVoid( );
		}
		for( auto const *m : ci.members ) {
			if( block_terminated( ) ) {
				break;
			}
			auto const mt = m->checked_type;
			if( m == ci.maybe ) {
				if( ci.is_boxed ) {
					clear_boxed( ci, dest );
				}
				when_present( src );
			}
			auto *to =
			  ci.is_boxed ? make_boxed( ci, dest ) : member_address( dest, m );
			auto *from = member_address( src, m );
			if( check::is_object( mt ) ) {
				copy_object( mt, to, from );
			} else {
				builder.CreateStore( builder.CreateLoad( llvm_type( mt ), from ), to );
			}
		}
		if( not block_terminated( ) ) {
			builder.CreateRetVoid( );
		}

		if( not ci.needs_destroy ) {
			scopes.clear( );
			return;
		}
		// The destructor, then the members in reverse order of declaration
		auto *destroy = destroy_functions.at( t );
		begin( destroy );
		auto *object = destroy->getArg( 0 );
		if( ci.destructor ) {
			if( not has_function( ci.destructor ) ) {
				// A CONST worked out before the destructor is checked cannot
				// destroy the object
				daw_fail_if( prog->incomplete.empty( ),
				             "A destructor was not declared" );
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				builder.CreateUnreachable( );
				scopes.clear( );
				return;
			}
			builder.CreateCall( get_function( *ci.destructor ), { object } );
		}
		if( ci.maybe ) {
			when_present( object );
		}
		if( is_variant ) {
			for_held_payload(
			  ci,
			  object,
			  [&]( auto const &alt ) {
				  return needs_destroy( alt.checked_type );
			  },
			  [&]( auto const &alt ) {
				  destroy_object( alt.checked_type, member_address( object, &alt ) );
			  } );
			builder.CreateRetVoid( );
			scopes.clear( );
			return;
		}
		for( auto rit = ci.members.rbegin( ); rit != ci.members.rend( ); ++rit ) {
			if( check::is_object( ( *rit )->checked_type ) ) {
				destroy_object( ( *rit )->checked_type,
				                member_address( object, *rit ) );
			}
		}
		if( ci.is_boxed ) {
			free_boxed( member_address( object, ci.maybe ) );
		}
		builder.CreateRetVoid( );
		scopes.clear( );
	}

	void generate_code_state::generate_object_functions( ) {
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *void_t = llvm::Type::getVoidTy( ctx );
		// A class still being checked, and arrays of one, are left out
		auto skipped = [&]( check::TypePtr t ) {
			while( check::is_array( t ) or check::is_fixed_array( t ) ) {
				t = element_of( t );
			}
			return prog->incomplete.contains( t );
		};
		auto const &layout = module->getDataLayout( );
		auto mark_ptr = [&]( llvm::Function *fn,
		                     unsigned index,
		                     llvm::Type *pointee,
		                     bool writable ) {
			fn->addParamAttr( index, llvm::Attribute::NonNull );
			fn->addParamAttr( index, llvm::Attribute::NoUndef );
			fn->addParamAttr( index,
			                  llvm::Attribute::getWithAlignment(
			                    ctx, layout.getABITypeAlign( pointee ) ) );
			if( auto const bytes =
			      layout.getTypeAllocSize( pointee ).getFixedValue( );
			    bytes > 0 ) {
				fn->addParamAttr(
				  index, llvm::Attribute::getWithDereferenceableBytes( ctx, bytes ) );
			}
			if( writable ) {
				fn->addParamAttr( index, llvm::Attribute::Writable );
			}
		};
		auto declare =
		  [&]( std::string const &name, unsigned params, llvm::Type *pointee ) {
			  auto *fn = llvm::Function::Create(
			    llvm::FunctionType::get(
			      void_t, std::vector<llvm::Type *>( params, ptr ), false ),
			    llvm::Function::InternalLinkage,
			    name,
			    module.get( ) );
			  mark_ptr( fn, 0, pointee, true );
			  if( params > 1 ) {
				  mark_ptr( fn, 1, pointee, false );
			  }
			  return fn;
		  };
		for( auto const &[t, ci] : prog->classes ) {
			if( skipped( t ) ) {
				continue;
			}
			auto const &name = ci.decl->name;
			auto *pointee = class_type( t );
			init_functions[t] = declare( name + ".$init", 1, pointee );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
			copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
			if( is_deeply_readonly_type( t ) and not ci.copy_constructor ) {
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
			}
			if( ci.is_lambda and not ci.captures.empty( ) ) {
				leave_functions[t] = declare( name + ".$leave", 2, pointee );
				leave_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
				leave_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
			}
			if( ci.needs_destroy ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		}
		auto array_types = std::vector<check::TypePtr>( );
		auto fixed_types = std::vector<check::TypePtr>( );
		for( auto const &t : prog->types.types ) {
			if( t->number ) {
				// Not a type, but a number given to a generic class
				continue;
			}
			if( skipped( t.get( ) ) ) {
				continue;
			}
			if( t->rank > 0 ) {
				array_types.push_back( t.get( ) );
			} else if( check::is_fixed_array( t.get( ) ) ) {
				fixed_types.push_back( t.get( ) );
			}
		}
		for( auto const t : fixed_types ) {
			// Plain elements are set with memset and copied with memcpy
			auto const name = t->display_name( );
			auto const element = element_of( t );
			auto *pointee = llvm_type( t );
			if( check::is_object( element ) ) {
				init_functions[t] = declare( name + ".$init", 1, pointee );
			}
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
			copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
			if( is_deeply_readonly_type( t ) ) {
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
			}
			if( needs_destroy( element ) ) {
				destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			}
		}
		for( auto const t : array_types ) {
			auto const name = t->display_name( );
			auto *pointee = array_type( t->rank );
			copy_functions[t] = declare( name + ".$copy", 2, pointee );
			copy_functions[t]->addParamAttr( 0, llvm::Attribute::NoAlias );
			copy_functions[t]->addParamAttr( 1, llvm::Attribute::NoAlias );
			if( is_deeply_readonly_type( t ) ) {
				copy_functions[t]->addParamAttr( 1, llvm::Attribute::ReadOnly );
			}
			destroy_functions[t] = declare( name + ".$destroy", 1, pointee );
			reserve_functions[t] = llvm::Function::Create(
			  llvm::FunctionType::get(
			    void_t,
			    { ptr, llvm::Type::getInt64Ty( ctx ), llvm::Type::getInt64Ty( ctx ) },
			    false ),
			  llvm::Function::InternalLinkage,
			  name + ".$reserve",
			  module.get( ) );
			mark_ptr( reserve_functions[t], 0, pointee, true );
			// A count for each dimension
			auto resize_params = std::vector<llvm::Type *>(
			  t->rank + 1U, llvm::Type::getInt64Ty( ctx ) );
			resize_params[0] = ptr;
			resize_functions[t] = llvm::Function::Create(
			  llvm::FunctionType::get( void_t, resize_params, false ),
			  llvm::Function::InternalLinkage,
			  name + ".$resize",
			  module.get( ) );
			mark_ptr( resize_functions[t], 0, pointee, true );
		}
		for( auto const &[t, ci] : prog->classes ) {
			if( skipped( t ) ) {
				continue;
			}
			define_object_functions_for( t );
		}
		for( auto const t : array_types ) {
			define_object_functions_for( t );
		}
		for( auto const t : fixed_types ) {
			define_object_functions_for( t );
		}
	}
} // namespace daw::basically::compile
