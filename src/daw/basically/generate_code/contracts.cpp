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
	[[nodiscard]] std::string
	shown_name( ast::ASTNodeStatementFunctionUser const &f );

	namespace {
		[[nodiscard]] std::string escape_printf( std::string_view text ) {
			std::string result;
			result.reserve( text.size( ) );
			for( char c : text ) {
				result.push_back( c );
				if( c == '%' ) {
					result.push_back( '%' );
				}
			}
			return result;
		}

		[[nodiscard]] std::string contract_header( char const *kind,
		                                           std::string const &cond_text,
		                                           std::string const &owner_name,
		                                           bool place_has_owner ) {
			auto const clause = cond_text.empty( )
			                      ? std::string( kind )
			                      : std::format( "{}( {} )", kind, cond_text );
			if( place_has_owner ) {
				return std::format( "{} failed", clause );
			}
			return std::format( "{} failed in {}", clause, owner_name );
		}
	} // namespace

	llvm::Value *generate_code_state::inline_contract_getter(
	  ast::ASTNodeStatementFunctionUser const &getter,
	  std::vector<ast::ASTNodeExpression const *> const &args, llvm::Value *me,
	  llvm::Value *sret ) {
		auto const values = argument_values( getter, args );
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto *saved_me = std::exchange( current_me, me );
		if( getter.owner ) {
			saved.emplace_back( &getter, std::exchange( storage[&getter], me ) );
		}
		for( std::size_t i = 0; i < getter.params.size( ); ++i ) {
			auto const &param = *getter.params[i];
			auto *val = values[i];
			if( not param.is_mutable and
			    not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot =
				  create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( val, slot );
				val = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], val ) );
		}
		auto const &ret = dynamic_cast<ast::ASTNodeStatementReturn const &>(
		  *getter.body->body[0] );
		auto const result_t = getter.checked_result_type;
		llvm::Value *result = nullptr;
		if( check::is_object( result_t ) ) {
			auto *slot =
			  sret ? sret : create_local( llvm_type( result_t ), "getter" );
			generate_into( *ret.expression, slot );
			if( not sret ) {
				temporaries.push_back( { slot, result_t, nullptr } );
			}
			result = slot;
		} else {
			result = generate_as( *ret.expression, result_t );
		}
		current_me = saved_me;
		for( auto const &[decl, val] : saved ) {
			if( val ) {
				storage[decl] = val;
			} else {
				storage.erase( decl );
			}
		}
		return result;
	}

	void generate_code_state::emit_contracts(
	  ast::ASTNodeStatementFunctionUser const &f, bool post, llvm::Value *result,
	  std::vector<llvm::Value *> const *arguments, llvm::Value *me ) {
		bool const caller = arguments != nullptr;
		// While compiling, one that is still being checked cannot be called, which
		// is reported instead, and its contracts are not ready either
		if( caller and evaluating and not has_function( &f ) ) {
			return;
		}
		if( std::ranges::none_of( f.contracts, [&]( auto const &c ) {
			    return c.post == post;
		    } ) ) {
			return;
		}
		// Recursive calls temporarily rebind the very declarations in use by the
		// caller.
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto bind = [&]( auto const &param, llvm::Value *value ) {
			if( not param.is_mutable and
			    not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot =
				  create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( value, slot );
				value = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], value ) );
		};
		auto *saved_me = current_me;
		if( caller ) {
			current_me = me;
			if( me ) {
				saved.emplace_back( &f, std::exchange( storage[&f], me ) );
				if( f.owner ) {
					if( auto const t = prog->types.find( f.owner->name, 0 ); t ) {
						if( auto const it = prog->classes.find( t );
						    it != prog->classes.end( ) and it->second.is_lambda ) {
							auto *st = class_type( t );
							auto *ptr = llvm::PointerType::getUnqual( ctx );
							for( std::size_t n = 0; n < it->second.captures.size( ); ++n ) {
								auto const &decl = *it->second.captures[n].decl;
								auto *place = builder.CreateLoad(
								  ptr,
								  builder.CreateStructGEP(
								    st, me, static_cast<unsigned>( 2 * n ) ),
								  decl.name );
								saved.emplace_back( &decl,
								                    std::exchange( storage[&decl], place ) );
							}
						}
					}
				}
			}
			for( std::size_t i = 0; i < f.params.size( ); ++i ) {
				bind( *f.params[i], arguments->at( i ) );
			}
		}
		if( post and f.contract_result ) {
			bind( *f.contract_result, result );
		}
		for( auto const &c : f.contracts ) {
			if( c.post != post or ( caller and not c.caller_visible ) or
			    ( caller == post and not c.assumable ) or
			    ( not caller and post and ast::is_system( f.file ) and
			      not check_std_post ) ) {
				continue;
			}
			auto *saved_known_slot = contract_known_slot;
			bool const saved_in_contract = in_contract;
			llvm::Value *known_slot = nullptr;
			if( caller == post and c.uses_string_size ) {
				known_slot = create_local( builder.getInt1Ty( ), "contract.known" );
				builder.CreateStore( builder.getTrue( ), known_slot );
			}
			contract_known_slot = known_slot;
			in_contract = true;
			auto const mark = temporaries.size( );
			auto *condition = c.condition->generate_code( *this );
			flush_temporaries( mark );
			contract_known_slot = saved_known_slot;
			in_contract = saved_in_contract;
			if( caller != post ) {
				if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
				    known and not known->isZero( ) ) {
					continue;
				}
				auto const name = post ? "post" : "pre";
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *stop = llvm::BasicBlock::Create( ctx, name, fn );
				auto *cont =
				  llvm::BasicBlock::Create( ctx, std::string( name ) + ".ok", fn );
				builder.CreateCondBr( condition, cont, stop );
				builder.SetInsertPoint( stop );
				auto const display = shown_name( f );
				auto const owner = display.empty( ) ? f.name : display;
				bool const place_has_owner = caller and ast::is_system( f.file );
				if( evaluating ) {
					auto const header =
					  contract_header( name, c.condition_text, owner, false );
					if( c.message and c.message_args.empty( ) ) {
						forbidden(
						  std::format( "it reached a precondition violation: {}: {}",
						               header,
						               c.format ),
						  false );
					} else {
						forbidden(
						  std::format( "it reached a precondition violation: {}", header ),
						  false );
					}
				} else {
					auto *at = place( place_has_owner ? &f : nullptr );
					auto const header =
					  contract_header( name, c.condition_text, owner, place_has_owner );
					if( not c.message_args.empty( ) ) {
						auto numbers = std::vector<llvm::Value *>( );
						numbers.reserve( c.message_args.size( ) );
						auto const arg_mark = temporaries.size( );
						in_contract = true;
						for( auto const &arg : c.message_args ) {
							numbers.push_back( generate_as( *arg, int64_type( ) ) );
						}
						in_contract = saved_in_contract;
						flush_temporaries( arg_mark );
						auto const fmt =
						  place_has_owner
						    ? c.format
						    : std::format( "{}: {}", escape_printf( header ), c.format );
						trap_with( fmt, std::move( numbers ), at );
					} else if( c.message ) {
						auto const text = place_has_owner
						                    ? c.format
						                    : std::format( "{}: {}", header, c.format );
						trap( text, at );
					} else {
						trap( header, at );
					}
				}
				builder.CreateUnreachable( );
				builder.SetInsertPoint( cont );
			} else {
				if( known_slot ) {
					auto *known =
					  builder.CreateLoad( builder.getInt1Ty( ), known_slot, "known" );
					condition = builder.CreateOr( builder.CreateNot( known ), condition );
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *ok = llvm::BasicBlock::Create( ctx, "contract.ok", fn );
				auto *impossible =
				  llvm::BasicBlock::Create( ctx, "contract.unreachable", fn );
				builder.CreateCondBr( condition, ok, impossible );
				builder.SetInsertPoint( impossible );
				builder.CreateUnreachable( );
				builder.SetInsertPoint( ok );
			}
		}
		current_me = saved_me;
		for( auto const &[decl, value] : saved ) {
			if( value ) {
				storage[decl] = value;
			} else {
				storage.erase( decl );
			}
		}
	}

	std::vector<
	  std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>>
	generate_code_state::capture_contract_old(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<llvm::Value *> const *arguments, llvm::Value *me ) {
		bool const caller = arguments != nullptr;
		if( not caller and ast::is_system( f.file ) and not check_std_post ) {
			return { };
		}
		bool const has_any =
		  std::ranges::any_of( f.contracts, [&]( auto const &c ) {
			  if( not c.post ) {
				  return false;
			  }
			  if( caller ) {
				  return c.caller_visible and c.assumable and not c.old_exprs.empty( );
			  }
			  return not c.old_exprs.empty( ) or not c.message_old_exprs.empty( );
		  } );
		if( not has_any ) {
			return { };
		}
		std::vector<std::pair<ast::ASTNode const *, llvm::Value *>> saved;
		auto bind = [&]( auto const &param, llvm::Value *value ) {
			if( not param.is_mutable and
			    not check::passed_by_pointer( param.checked_type ) ) {
				auto *slot =
				  create_local( llvm_type( param.checked_type ), param.name );
				builder.CreateStore( value, slot );
				value = slot;
			}
			saved.emplace_back( &param, std::exchange( storage[&param], value ) );
		};
		auto *saved_me = current_me;
		if( caller ) {
			current_me = me;
			if( me ) {
				saved.emplace_back( &f, std::exchange( storage[&f], me ) );
				if( f.owner ) {
					if( auto const t = prog->types.find( f.owner->name, 0 ); t ) {
						if( auto const it = prog->classes.find( t );
						    it != prog->classes.end( ) and it->second.is_lambda ) {
							auto *st = class_type( t );
							auto *ptr = llvm::PointerType::getUnqual( ctx );
							for( std::size_t n = 0; n < it->second.captures.size( ); ++n ) {
								auto const &decl = *it->second.captures[n].decl;
								auto *place = builder.CreateLoad(
								  ptr,
								  builder.CreateStructGEP(
								    st, me, static_cast<unsigned>( 2 * n ) ),
								  decl.name );
								saved.emplace_back( &decl,
								                    std::exchange( storage[&decl], place ) );
							}
						}
					}
				}
			}
			for( std::size_t i = 0; i < f.params.size( ); ++i ) {
				bind( *f.params[i], arguments->at( i ) );
			}
		}
		std::vector<
		  std::pair<ast::ASTNodeExpressionFunctionCall const *, llvm::Value *>>
		  saved_old;
		bool const saved_in_contract = in_contract;
		auto capture_one = [&](
		                     ast::ASTNodeExpressionFunctionCall const *old_call ) {
			auto const t = old_call->checked_type;
			auto *slot = create_local( llvm_type( t ), "old" );
			in_contract = true;
			auto const mark = temporaries.size( );
			if( check::is_object( t ) ) {
				generate_into( *old_call->params[0], slot );
				add_cleanup( slot, t, nullptr );
			} else {
				auto *val = generate_as( *old_call->params[0], t );
				builder.CreateStore( val, slot );
			}
			flush_temporaries( mark );
			in_contract = saved_in_contract;
			auto const it = old_values.find( old_call );
			saved_old.emplace_back( old_call,
			                        it == old_values.end( ) ? nullptr : it->second );
			old_values[old_call] = slot;
		};
		for( auto const &c : f.contracts ) {
			if( not c.post ) {
				continue;
			}
			if( caller ) {
				if( not c.caller_visible or not c.assumable ) {
					continue;
				}
				for( auto const *old_call : c.old_exprs ) {
					capture_one( old_call );
				}
			} else {
				for( auto const *old_call : c.old_exprs ) {
					capture_one( old_call );
				}
				for( auto const *old_call : c.message_old_exprs ) {
					capture_one( old_call );
				}
			}
		}
		current_me = saved_me;
		for( auto const &[decl, value] : saved ) {
			if( value ) {
				storage[decl] = value;
			} else {
				storage.erase( decl );
			}
		}
		return saved_old;
	}

	void generate_code_state::restore_contract_old(
	  std::vector<std::pair<ast::ASTNodeExpressionFunctionCall const *,
	                        llvm::Value *>> const &saved ) {
		for( auto const &[node, value] : saved ) {
			if( value ) {
				old_values[node] = value;
			} else {
				old_values.erase( node );
			}
		}
	}

	bool generate_code_state::has_invariant_boundary(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		return f.owner and f.owner->invariant_fn and
		       not f.owner->invariant_fn->contracts.empty( ) and
		       not f.is_constructor and not f.is_destructor and
		       f.access != ast::Access::Private and f.intrinsic.empty( ) and
		       f.foreign_name.empty( );
	}

	void generate_code_state::generate_invariant_boundary(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto *outer = get_function( f );
		auto *body = get_method_body( f );
		builder.SetInsertPoint( llvm::BasicBlock::Create( ctx, "entry", outer ) );
		builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
		auto const here = impl::location_scope( f.end_line, f.file );
		auto arguments = std::vector<llvm::Value *>( );
		for( auto &arg : outer->args( ) ) {
			arg.setName( body->getArg( arg.getArgNo( ) )->getName( ) );
			arguments.push_back( &arg );
		}
		current_function = &f;
		auto const owner_t = prog->types.find( f.owner->name, 0 );
		if( not passes_me( f ) ) {
			current_me = create_local( llvm_type( owner_t ), "self" );
		} else {
			current_me = outer->getArg( passes_result( f ) ? 1U : 0U );
			if( passes_me_by_value( f ) ) {
				auto *slot = create_local( llvm_type( owner_t ), "self" );
				store_register_object( owner_t, current_me, slot );
				current_me = slot;
			}
		}
		// Only calls from outside the class come here.  Checking where the
		// compiler otherwise assumes finds what broke the object unseen
		emit_invariants( *f.owner, current_me, not check_std_post );
		auto *result = builder.CreateCall( body, arguments );
		if( not check_std_post ) {
			// So that it has what is assumed here, also with -fno-inline
			result->addFnAttr( llvm::Attribute::AlwaysInline );
		}
		if( f.mutates_me ) {
			// Whether it returned or an error left it
			emit_invariants( *f.owner, current_me, false );
		}
		current_function = nullptr;
		current_me = nullptr;
		if( result->getType( )->isVoidTy( ) ) {
			builder.CreateRetVoid( );
		} else {
			builder.CreateRet( result );
		}
	}

	void generate_code_state::generate_invariant_query(
	  ast::ASTNodeStatementFunction const &f, std::string_view name ) {
		auto const type = f.params[0]->checked_type;
		auto const *cls = type ? type->class_decl : nullptr;
		auto const *inv = cls ? cls->invariant_fn.get( ) : nullptr;
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		auto const number = [&]( std::int64_t value ) {
			return llvm::ConstantInt::getSigned( i64, value );
		};
		auto const count = inv ? inv->contracts.size( ) : std::size_t{ 0 };
		auto const param = [&]( std::size_t n ) {
			return builder.CreateLoad( i64, storage.at( f.params[n].get( ) ) );
		};
		// Puts a String literal in a MUTABLE String parameter, which holds ""
		auto const give_text = [&]( std::size_t n, std::string const &units ) {
			bool const is_ascii = std::ranges::all_of( units, []( char c ) {
				return static_cast<unsigned char>( c ) < 128U;
			} );
			auto *text = string_literal_from_units( units, is_ascii );
			auto const size = module->getDataLayout( ).getTypeAllocSize(
			  llvm_type( f.params[n]->checked_type ) );
			builder.CreateMemCpy( storage.at( f.params[n].get( ) ),
			                      llvm::MaybeAlign( 8 ),
			                      text,
			                      llvm::MaybeAlign( 8 ),
			                      size.getFixedValue( ) );
		};
		auto *saved_me = current_me;
		llvm::Value *prev_slot = nullptr;
		if( count > 0 ) {
			current_me = storage.at( f.params[0].get( ) );
			prev_slot = std::exchange( storage[inv], current_me );
		}
		// Runs a condition or a message's value where the invariant is
		auto const in_invariant = [&]( auto const &generate ) {
			bool const saved_in_contract = std::exchange( in_contract, true );
			auto const mark = temporaries.size( );
			auto *result = generate( );
			flush_temporaries( mark );
			in_contract = saved_in_contract;
			return result;
		};
		auto *fn = builder.GetInsertBlock( )->getParent( );
		auto const block = [&]( char const *label ) {
			return llvm::BasicBlock::Create( ctx, label, fn );
		};
		// One block for each clause, chosen by its position
		auto const for_position = [&]( auto const &make, auto const &otherwise ) {
			auto *none = block( "invariant.none" );
			auto *choose = builder.CreateSwitch( param( 1 ), none );
			for( std::size_t n = 0; n < count; ++n ) {
				auto *here = block( "invariant.clause" );
				choose->addCase( number( static_cast<std::int64_t>( n ) ), here );
				builder.SetInsertPoint( here );
				make( inv->contracts[n] );
			}
			builder.SetInsertPoint( none );
			otherwise( );
		};
		if( name == "failed_invariant" ) {
			for( std::size_t n = 0; n < count; ++n ) {
				auto *condition = in_invariant( [&] {
					return inv->contracts[n].condition->generate_code( *this );
				} );
				auto *broken = block( "invariant.broken" );
				auto *next = block( "invariant.holds" );
				builder.CreateCondBr( condition, next, broken );
				builder.SetInsertPoint( broken );
				builder.CreateRet( number( static_cast<std::int64_t>( n ) ) );
				builder.SetInsertPoint( next );
			}
			builder.CreateRet( number( -1 ) );
		} else if( name == "invariant_check" ) {
			for_position(
			  [&]( auto const &c ) {
				  give_text( 2, c.condition_text );
				  builder.CreateRetVoid( );
			  },
			  [&] {
				  builder.CreateRetVoid( );
			  } );
		} else if( name == "invariant_message" ) {
			for_position(
			  [&]( auto const &c ) {
				  if( not c.message ) {
					  builder.CreateRet( number( -1 ) );
					  return;
				  }
				  // With values, the message was made into a printf format
				  auto parts = std::vector<std::string>( 1 );
				  if( c.message_args.empty( ) ) {
					  parts.back( ) = c.format;
				  } else {
					  auto const format = std::string_view( c.format );
					  for( std::size_t i = 0; i < format.size( ); ++i ) {
						  if( format.substr( i ).starts_with( "%lld" ) ) {
							  parts.emplace_back( );
							  i += 3;
						  } else {
							  parts.back( ).push_back( format[i] );
							  if( format.substr( i ).starts_with( "%%" ) ) {
								  ++i;
							  }
						  }
					  }
				  }
				  auto *none = block( "invariant.no_part" );
				  auto *choose = builder.CreateSwitch( param( 2 ), none );
				  for( std::size_t i = 0; i < parts.size( ); ++i ) {
					  auto *here = block( "invariant.part" );
					  choose->addCase( number( static_cast<std::int64_t>( i ) ), here );
					  builder.SetInsertPoint( here );
					  give_text( 3, parts[i] );
					  builder.CreateRet(
					    number( static_cast<std::int64_t>( c.message_args.size( ) ) ) );
				  }
				  builder.SetInsertPoint( none );
				  builder.CreateRet(
				    number( static_cast<std::int64_t>( c.message_args.size( ) ) ) );
			  },
			  [&] {
				  builder.CreateRet( number( -1 ) );
			  } );
		} else {
			for_position(
			  [&]( auto const &c ) {
				  auto *none = block( "invariant.no_value" );
				  auto *choose = builder.CreateSwitch( param( 2 ), none );
				  for( std::size_t i = 0; i < c.message_args.size( ); ++i ) {
					  auto *here = block( "invariant.value" );
					  choose->addCase( number( static_cast<std::int64_t>( i ) ), here );
					  builder.SetInsertPoint( here );
					  builder.CreateRet( in_invariant( [&] {
						  return generate_as( *c.message_args[i], int64_type( ) );
					  } ) );
				  }
				  builder.SetInsertPoint( none );
				  builder.CreateRet( number( 0 ) );
			  },
			  [&] {
				  builder.CreateRet( number( 0 ) );
			  } );
		}
		if( count > 0 ) {
			storage[inv] = prev_slot;
			current_me = saved_me;
		}
	}

	void generate_code_state::emit_constructor_invariants( ) {
		auto const *f = current_function;
		if( f and f->is_constructor and f->owner and f->owner->invariant_fn ) {
			emit_invariants( *f->owner, current_me, false );
		}
	}

	void
	generate_code_state::emit_invariants( ast::ASTNodeStatementClass const &cls,
	                                      llvm::Value *me, bool assume,
	                                      bool is_caller ) {
		if( not cls.invariant_fn or cls.invariant_fn->contracts.empty( ) ) {
			return;
		}
		if( not assume and ast::is_system( cls.file ) and not check_std_post ) {
			return;
		}
		auto const &inv = *cls.invariant_fn;
		auto *saved_me = std::exchange( current_me, me );
		auto *prev_slot = std::exchange( storage[&inv], me );
		auto emit_one = [&](
		                  ast::ASTNodeStatementFunctionUser::Contract const &c ) {
			auto *saved_known_slot = contract_known_slot;
			bool const saved_in_contract = in_contract;
			llvm::Value *known_slot = nullptr;
			if( assume and c.uses_string_size ) {
				known_slot = create_local( builder.getInt1Ty( ), "invariant.known" );
				builder.CreateStore( builder.getTrue( ), known_slot );
			}
			contract_known_slot = known_slot;
			in_contract = true;
			auto const mark = temporaries.size( );
			auto *condition = c.condition->generate_code( *this );
			flush_temporaries( mark );
			contract_known_slot = saved_known_slot;
			in_contract = saved_in_contract;
			if( not assume ) {
				if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
				    known and not known->isZero( ) ) {
					return;
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *stop = llvm::BasicBlock::Create( ctx, "invariant", fn );
				auto *cont = llvm::BasicBlock::Create( ctx, "invariant.ok", fn );
				builder.CreateCondBr( condition, cont, stop );
				builder.SetInsertPoint( stop );
				bool const place_has_owner = is_caller and ast::is_system( cls.file );
				if( evaluating ) {
					auto const header =
					  contract_header( "invariant", c.condition_text, cls.name, false );
					if( c.message and c.message_args.empty( ) ) {
						forbidden(
						  std::format( "it reached a precondition violation: {}: {}",
						               header,
						               c.format ),
						  false );
					} else {
						forbidden(
						  std::format( "it reached a precondition violation: {}", header ),
						  false );
					}
				} else {
					auto *at = place( place_has_owner ? &inv : nullptr );
					auto const header = contract_header(
					  "invariant", c.condition_text, cls.name, place_has_owner );
					if( not c.message_args.empty( ) ) {
						auto numbers = std::vector<llvm::Value *>( );
						numbers.reserve( c.message_args.size( ) );
						auto const arg_mark = temporaries.size( );
						in_contract = true;
						for( auto const &arg : c.message_args ) {
							numbers.push_back( generate_as( *arg, int64_type( ) ) );
						}
						in_contract = saved_in_contract;
						flush_temporaries( arg_mark );
						auto const fmt =
						  place_has_owner
						    ? c.format
						    : std::format( "{}: {}", escape_printf( header ), c.format );
						trap_with( fmt, std::move( numbers ), at );
					} else if( c.message ) {
						auto const text = place_has_owner
						                    ? c.format
						                    : std::format( "{}: {}", header, c.format );
						trap( text, at );
					} else {
						trap( header, at );
					}
				}
				builder.CreateUnreachable( );
				builder.SetInsertPoint( cont );
			} else {
				if( known_slot ) {
					auto *known =
					  builder.CreateLoad( builder.getInt1Ty( ), known_slot, "known" );
					condition = builder.CreateOr( builder.CreateNot( known ), condition );
				}
				auto *fn = builder.GetInsertBlock( )->getParent( );
				auto *ok = llvm::BasicBlock::Create( ctx, "invariant.ok", fn );
				auto *impossible =
				  llvm::BasicBlock::Create( ctx, "invariant.unreachable", fn );
				builder.CreateCondBr( condition, ok, impossible );
				builder.SetInsertPoint( impossible );
				builder.CreateUnreachable( );
				builder.SetInsertPoint( ok );
			}
		};
		if( assume ) {
			for( auto const &c : inv.contracts ) {
				if( c.assumable ) {
					emit_one( c );
				}
			}
		} else {
			// Check assumable clauses first so any Tier-2 method called by a later
			// invariant clause can safely rely on them.
			for( auto const &c : inv.contracts ) {
				if( c.assumable ) {
					emit_one( c );
				}
			}
			for( auto const &c : inv.contracts ) {
				if( not c.assumable ) {
					emit_one( c );
				}
			}
		}
		current_me = saved_me;
		if( prev_slot ) {
			storage[&inv] = prev_slot;
		} else {
			storage.erase( &inv );
		}
	}
} // namespace daw::basically::compile
