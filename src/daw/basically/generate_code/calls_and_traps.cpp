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
		/// The result of a call.  Without optimizing, LLVM 21 cannot generate code
		/// for AVX-512 that passes a mask one call gave to another, unless
		/// something is done to it in between.  This is nothing once optimized
		[[nodiscard]] llvm::Value *through_bits( llvm::IRBuilder<> &b,
		                                         llvm::Value *result ) {
			auto *type =
			  result ? llvm::dyn_cast<llvm::FixedVectorType>( result->getType( ) )
			         : nullptr;
			if( not type or not type->getElementType( )->isIntegerTy( 1 ) ) {
				return result;
			}
			return b.CreateBitCast(
			  b.CreateBitCast( result, b.getIntNTy( type->getNumElements( ) ) ),
			  type );
		}
	} // namespace

	llvm::Value *
	generate_code_state::call_with( ast::ASTNodeStatementFunctionUser const &f,
	                                std::vector<llvm::Value *> const &arguments,
	                                llvm::Value *me, llvm::Value *sret,
	                                bool owned, bool never_inline,
	                                bool always_inline, bool must_tail ) {
		if( std::string_view( f.intrinsic ).starts_with( "llvm." ) ) {
			// Called where it is used, so that arguments LLVM needs as constants
			// are constants
			return llvm_intrinsic( f, arguments );
		}
		if( f.intrinsic == "likely" or f.intrinsic == "unlikely" ) {
			// Where it is used, as the hint has to be beside the branch when LLVM
			// reads it, which is before it inlines anything
			return builder.CreateIntrinsic(
			  llvm::Intrinsic::expect,
			  { builder.getInt1Ty( ) },
			  { arguments.at( 0 ), builder.getInt1( f.intrinsic == "likely" ) } );
		}
		if( std::string_view( f.intrinsic ).starts_with( "atomic_" ) ) {
			// Where it is used, so that its memory order is a constant
			return atomic_intrinsic( f, arguments );
		}
		if( f.intrinsic == "bit_cast" ) {
			// Here rather than in the function, so that the error is where it is
			// used
			auto const from = f.params[0]->checked_type;
			auto const to = f.checked_result_type;
			if( alloc_size( from ) != alloc_size( to ) ) {
				impl::do_error(
				  std::format( "std.bit_cast needs types of the same size, but {} is "
				               "{} bytes and {} is {}",
				               from->display_name( ),
				               alloc_size( from ),
				               to->display_name( ),
				               alloc_size( to ) ) );
			}
		}
		auto values = std::vector<llvm::Value *>( );
		bool const object_result =
		  f.checked_result_type and check::is_object( f.checked_result_type );
		llvm::Value *result_slot = nullptr;
		if( object_result ) {
			result_slot = sret ? sret
			                   : create_local( llvm_type( f.checked_result_type ),
			                                   "result",
			                                   type_align( f.checked_result_type ) );
			if( passes_result( f ) ) {
				values.push_back( result_slot );
			}
		}
		llvm::Value *me_val = nullptr;
		if( f.owner ) {
			daw_fail_if( not me, "A member function needs an object" );
			if( passes_me( f ) ) {
				if( passes_me_by_value( f ) ) {
					me_val =
					  load_register_object( prog->types.find( f.owner->name, 0 ), me );
					values.push_back( me_val );
				} else {
					values.push_back( me );
				}
			}
		}
		if( f.intrinsic == "read_as" or f.intrinsic == "write_as" ) {
			bool const is_read = f.intrinsic == "read_as";
			auto const plain_t =
			  is_read ? f.checked_result_type : f.params[0]->checked_type;
			auto const array_t = f.params[is_read ? 0U : 1U]->checked_type;
			auto *array = arguments[is_read ? 0U : 1U];
			auto *start = arguments[is_read ? 1U : 2U];
			auto *count = builder.getInt64( alloc_size( plain_t ) );
			auto *size = array_size( array_t, array );
			auto *outside = builder.CreateOr(
			  builder.CreateICmpUGT( start, size ),
			  builder.CreateICmpULT( builder.CreateSub( size, start ), count ) );
			trap_if( outside,
			         "bytes.range",
			         "%lld bytes from index %lld out of range for size %lld",
			         { count, start, size },
			         place( &f ) );
		}
		if( not owned ) {
			emit_contracts( f, false, nullptr, &arguments, me );
		}
		auto loaded_args = std::vector<llvm::Value *>( arguments.size( ), nullptr );
		for( std::size_t n = 0; n < arguments.size( ); ++n ) {
			auto const &param = *f.params[n];
			if( not passes_param( param ) ) {
				// An empty object, which the function has a stand-in for
				continue;
			}
			if( passes_param_by_value( f, param ) ) {
				loaded_args[n] =
				  load_register_object( param.checked_type, arguments[n] );
				values.push_back( loaded_args[n] );
			} else if( param.is_owned and not owned ) {
				// The function destroys what it is given
				auto *copy = create_local( llvm_type( param.checked_type ),
				                           "owned",
				                           type_align( param.checked_type ) );
				copy_object( param.checked_type, copy, arguments[n] );
				values.push_back( copy );
			} else {
				values.push_back( arguments[n] );
			}
		}
		// The function now owns what was built for its owned parameters
		std::erase_if( temporaries, [&]( cleanup const &c ) {
			return c.owned_argument and
			       std::find( values.begin( ), values.end( ), c.object ) !=
			         values.end( );
		} );
		bool const throws = can_throw( f );
		if( throws ) {
			// A slot that was too small would be written past
			daw_fail_if( error_payload( f ) > current_error_payload( ),
			             "The error slot is too small" );
			values.push_back( current_error_slot( ) );
		}
		if( passes_place( f ) ) {
			values.push_back( place( &f ) );
		}
		if( evaluating and not has_function( &f ) ) {
			// A function that is still being checked, as it has the CONST
			forbidden(
			  std::format( "it uses {}, which is still being checked", f.name ) );
			auto *t =
			  f.checked_result_type and not check::is_object( f.checked_result_type )
			    ? llvm_type( f.checked_result_type )
			    : nullptr;
			return t ? llvm::PoisonValue::get( t ) : nullptr;
		}
		// A call on the object of the method making it is inside the class, which
		// the Invariant is not a contract with
		bool const inside = me and me == current_me and current_function and
		                    current_function->owner == f.owner;
		auto *callee = inside and has_invariant_boundary( f ) ? get_method_body( f )
		                                                      : get_function( f );
		if( must_tail ) {
			auto *made = builder.CreateCall( callee, values );
			made->setTailCallKind( llvm::CallInst::TCK_MustTail );
			if( never_inline ) {
				made->addFnAttr( llvm::Attribute::NoInline );
			}
			if( made->getType( )->isVoidTy( ) ) {
				builder.CreateRetVoid( );
			} else {
				builder.CreateRet( made );
			}
			return nullptr;
		}
		auto const saved_old = capture_contract_old( f, &arguments, me );
		auto *made = builder.CreateCall( callee, values );
		if( never_inline ) {
			made->addFnAttr( llvm::Attribute::NoInline );
		} else if( always_inline ) {
			made->addFnAttr( llvm::Attribute::AlwaysInline );
		}
		llvm::Value *result = made;
		if( throws ) {
			auto const outcome = split_outcome( result );
			check_error( outcome.failed, can_throw_trace( f ) );
			result = outcome.result;
		}
		bool const has_caller_post =
		  std::ranges::any_of( f.contracts, []( auto const &c ) {
			  return c.post and c.caller_visible and c.assumable;
		  } );
		if( has_caller_post and
		    ( me_val or std::ranges::any_of( loaded_args, []( llvm::Value *v ) {
			      return v != nullptr;
		      } ) ) ) {
			auto post_args = arguments;
			auto *post_me = me;
			if( me_val ) {
				auto const owner_t = prog->types.find( f.owner->name, 0 );
				post_me = create_local( llvm_type( owner_t ), "self.post" );
				store_register_object( owner_t, me_val, post_me );
			}
			for( std::size_t n = 0; n < loaded_args.size( ); ++n ) {
				if( loaded_args[n] ) {
					auto const t = f.params[n]->checked_type;
					post_args[n] = create_local( llvm_type( t ), "arg.post" );
					store_register_object( t, loaded_args[n], post_args[n] );
				}
			}
			emit_contracts(
			  f, true, object_result ? result_slot : result, &post_args, post_me );
		} else {
			emit_contracts(
			  f, true, object_result ? result_slot : result, &arguments, me );
		}
		restore_contract_old( saved_old );
		if( f.owner and f.owner->invariant_fn and
		    ( f.is_constructor or
		      ( not inside and f.mutates_me and has_invariant_boundary( f ) ) ) ) {
			emit_invariants( *f.owner, me, true, true );
		}
		if( not object_result ) {
			return through_bits( builder, result );
		}
		if( not sret ) {
			temporaries.push_back( { result_slot, f.checked_result_type, nullptr } );
		}
		return result_slot;
	}

	std::vector<llvm::Value *> generate_code_state::argument_values(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<ast::ASTNodeExpression const *> const &args,
	  ast::ASTNode const *me_root, bool owned, llvm::Value *me ) {
		auto values = std::vector<llvm::Value *>( );
		// Owned copies of variables, made once every argument is evaluated, so
		// that the function sees them as they are when it is called, as it does
		// those it reads through a pointer
		auto deferred =
		  std::vector<std::tuple<check::TypePtr, llvm::Value *, llvm::Value *>>( );
		auto argument = [&]( std::size_t n ) -> ast::ASTNodeExpression const & {
			// A left out argument is the parameter's default value
			return n < args.size( ) ? *args[n] : *f.params[n]->default_value;
		};
		for( std::size_t n = 0; n < f.params.size( ); ++n ) {
			auto const &param = *f.params[n];
			auto const &arg = argument( n );
			// What it is given to can see it, or keep a copy
			check_self_value( arg );
			if( param.is_mutable ) {
				// The checking pass made sure the argument is assignable
				values.push_back( address_of( arg ) );
				continue;
			}
			if( check::is_fixed_array( arg.checked_type ) and
			    check::is_array( param.checked_type ) ) {
				// A fixed array seen as an array of its elements: a view of them,
				// which is never destroyed.  A copy when the function owns it, when
				// the same object is also a MUTABLE argument, or when arrays of the
				// type can borrow from read-only data, as a copy of a view would
				// then borrow from the stack
				auto const *root = root_of( arg );
				bool aliased = root and ( ( f.mutates_me and root == me_root ) or
				                          callee_changes( f, root ) );
				for( std::size_t m = 0; m < f.params.size( ) and root; ++m ) {
					aliased =
					  aliased or
					  ( f.params[m]->is_mutable and root_of( argument( m ) ) == root ) or
					  lambda_changes( argument( m ), root );
				}
				bool const gives = owned and param.is_owned;
				bool const copy = gives or aliased or can_borrow( param.checked_type );
				auto *slot = fixed_as_array(
				  arg.checked_type, address_of( arg ), param.checked_type, copy );
				if( copy ) {
					auto c = cleanup{ slot, param.checked_type, nullptr };
					c.owned_argument = gives;
					temporaries.push_back( std::move( c ) );
				}
				values.push_back( slot );
				continue;
			}
			if( passes_param_by_value( f, param ) ) {
				// Passed by value in registers, so no aliasing or owned copy is needed
				(void)take_moved( arg );
				values.push_back( address_of( arg ) );
				continue;
			}
			if( owned and param.is_owned ) {
				// The function is given its own object: a variable that is not used
				// again, or one built for it
				// Until the call, an error in a later argument destroys it
				auto pending = [&]( llvm::Value *object ) {
					auto c = cleanup{ object, param.checked_type, nullptr };
					c.owned_argument = true;
					temporaries.push_back( std::move( c ) );
				};
				if( auto *moved = take_moved( arg ); moved ) {
					pending( moved );
					values.push_back( moved );
					continue;
				}
				auto *copy = create_local( llvm_type( param.checked_type ),
				                           "owned",
				                           type_align( param.checked_type ) );
				if( root_of( arg ) ) {
					require_copyable( param.checked_type, &arg );
					deferred.emplace_back( param.checked_type, copy, address_of( arg ) );
				} else {
					generate_into( arg, copy );
					pending( copy );
				}
				values.push_back( copy );
				continue;
			}
			if( check::is_object( param.checked_type ) ) {
				// Passed as a read-only pointer, unless the same object is also a
				// MUTABLE argument, or is the object of a member function that
				// changes it, which could change it during the call.  A view of an
				// array is part of that array
				auto const *root = root_of( viewed( arg ) );
				bool aliased = root and ( ( f.mutates_me and root == me_root ) or
				                          callee_changes( f, root ) );
				for( std::size_t m = 0; m < f.params.size( ) and root; ++m ) {
					aliased =
					  aliased or
					  ( f.params[m]->is_mutable and root_of( argument( m ) ) == root ) or
					  lambda_changes( argument( m ), root );
				}
				// A view of a copy would end with the call, and what a result views
				// cannot be changed by the call
				if( aliased and not param.is_viewed ) {
					require_copyable( param.checked_type, &arg );
					auto *copy = create_local( llvm_type( param.checked_type ),
					                           "copy",
					                           type_align( param.checked_type ) );
					copy_object( param.checked_type, copy, address_of( arg ) );
					temporaries.push_back( { copy, param.checked_type, nullptr } );
					values.push_back( copy );
				} else {
					values.push_back( address_of( arg ) );
				}
				continue;
			}
			values.push_back( generate_as( arg, param.checked_type ) );
		}
		if( owned and not f.contracts.empty( ) ) {
			auto inputs = values;
			for( auto const &[t, copy, source] : deferred ) {
				std::replace( inputs.begin( ), inputs.end( ), copy, source );
			}
			emit_contracts( f, false, nullptr, &inputs, me );
		}
		for( auto const &[t, copy, source] : deferred ) {
			copy_object( t, copy, source );
		}
		return values;
	}

	llvm::AllocaInst *
	generate_code_state::create_local( llvm::Type *t, daw::string_view name,
	                                   std::uint64_t alignment ) {
		auto const &layout = module->getDataLayout( );
		auto const bytes = layout.getTypeAllocSize( t ).getFixedValue( );
		if( stack_limit != 0 and bytes > stack_limit ) {
			impl::do_error( std::format(
			  "This needs {} bytes on the stack, more than the limit of {}.  Keep a "
			  "large fixed array in an array whose size can change, such as "
			  "Byte[n], or raise the limit with --stack-limit=bytes",
			  bytes,
			  stack_limit ) );
		}
		if( alignment != 0 ) {
			auto const natural = layout.getABITypeAlign( t ).value( );
			if( alignment < natural ) {
				impl::do_error(
				  std::format( "Local alignment {} is less than the type alignment {}",
				               alignment,
				               natural ) );
			}
			if( alignment > llvm::Value::MaximumAlignment ) {
				impl::do_error(
				  std::format( "Local alignment {} exceeds the maximum alignment {}",
				               alignment,
				               llvm::Value::MaximumAlignment ) );
			}
			if( bytes != 0 and stack_limit != 0 and
			    alignment - natural > stack_limit - bytes ) {
				impl::do_error( std::format(
				  "Local alignment {} can exceed the stack limit of {} bytes",
				  alignment,
				  stack_limit ) );
			}
		}
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto &entry = f->getEntryBlock( );
		auto entry_builder = llvm::IRBuilder<>( &entry, entry.begin( ) );
		auto *slot = entry_builder.CreateAlloca(
		  t, nullptr, static_cast<std::string_view>( name ) );
		if( alignment != 0 ) {
			slot->setAlignment( llvm::Align( alignment ) );
		}
		return slot;
	}

	namespace {
		/// What a check that failed says
		[[nodiscard]] std::string describe_check( std::string_view name ) {
			static constexpr std::pair<std::string_view, std::string_view>
			  messages[] = {
			    { "div.zero", "division by zero" },
			    { "int.overflow", "integer overflow" },
			    { "shift.range",
			      "shift by a negative amount, or by at least the width of the "
			      "type" },
			    { "as.range", "value does not fit the type it is converted to" },
			    { "as.codepoint", "number is not a Unicode scalar value" },
			    { "as.enum", "number is not a value of the enum" },
			    { "pop.empty", "pop of an empty array" },
			    { "resize.negative", "resize to a negative size" },
			    { "reserve.negative", "reserve of a negative size" },
			    { "array.count", "array size is negative or too large" },
			    { "alloc.size", "array size is too large" },
			    { "alloc.failed", "out of memory" },
			    { "utf8.invalid", "text is not valid UTF-8" } };
			for( auto const &[check, message] : messages ) {
				if( check == name ) {
					return std::string( message );
				}
			}
			return std::format( "precondition violation ({})", name );
		}

		/// Ends a function that reports a violation, which stops the program
		void end_report( llvm::IRBuilderBase &b ) {
			b.CreateIntrinsic( llvm::Intrinsic::trap, { } );
			b.CreateUnreachable( );
		}
	} // namespace

	/// The name the program knows a function by, or nothing for those that the
	/// library has for itself
	[[nodiscard]] std::string
	shown_name( ast::ASTNodeStatementFunctionUser const &f ) {
		auto name = std::string_view( f.name );
		for( auto const prefix : { std::string_view( "__integer_" ),
		                           std::string_view( "__vector_" ),
		                           std::string_view( "__array_" ),
		                           std::string_view( "__float_" ) } ) {
			if( name.starts_with( prefix ) ) {
				name.remove_prefix( prefix.size( ) );
			}
		}
		if( name.empty( ) or name.starts_with( "__" ) or
		    name.find( ".__" ) != std::string_view::npos or
		    std::string_view( f.intrinsic ).starts_with( "trap" ) ) {
			return { };
		}
		if( f.owner and
		    std::string_view( f.owner->name ).starts_with( "lambda at " ) ) {
			return "the " + f.owner->name;
		}
		auto const first = static_cast<unsigned char>( name.front( ) );
		auto shown = std::string( name );
		if( std::isalpha( first ) == 0 and first < 128U ) {
			shown = "operator " + shown;
		}
		return f.owner ? std::format( "{}.{}", f.owner->name, shown ) : shown;
	}

	bool generate_code_state::passes_place(
	  ast::ASTNodeStatementFunctionUser const &f ) const {
		if( f.intrinsic == "syscall" ) {
			// Gives the system every argument it has
			return false;
		}
		return trap_messages and not evaluating and
		       ( ast::is_system( f.file ) or f.passes_caller_place ) and
		       f.foreign_name.empty( ) and
		       not std::string_view( f.intrinsic ).starts_with( "llvm." ) and
		       not std::string_view( f.intrinsic ).starts_with( "atomic_" ) and
		       f.intrinsic != "likely" and f.intrinsic != "unlikely" and
		       not called_directly.contains( &f );
	}

	llvm::Constant *
	generate_code_state::text_constant( std::string const &text ) {
		auto &known = texts[text];
		if( not known ) {
			known = builder.CreateGlobalString( text, "text" );
		}
		return known;
	}

	llvm::Constant *generate_code_state::known_place(
	  ast::ASTNodeStatementFunctionUser const *callee ) {
		auto *ptr = builder.getPtrTy( );
		auto *unknown = llvm::ConstantPointerNull::get( ptr );
		auto const *f = current_function;
		// Not in the functions the compiler makes, such as those that copy
		if( not f or ast::is_system( f->file ) or not functions.contains( f ) or
		    functions.at( f ) != builder.GetInsertBlock( )->getParent( ) ) {
			return unknown;
		}
		auto const &at = impl::error_location;
		auto const file = static_cast<std::size_t>( at.file );
		if( at.line == 0 or file >= source_paths.size( ) ) {
			return unknown;
		}
		auto name = callee ? shown_name( *callee ) : std::string( );
		if( name.empty( ) ) {
			name = shown_name( *f );
		}
		auto const where = std::format( "{}:{}", source_paths[file], at.line );
		auto &known = places[{ where, name }];
		if( not known ) {
			auto *text = text_constant( where );
			auto *in =
			  text_constant( name.empty( ) ? std::string( ) : " in " + name );
			auto *value = llvm::ConstantStruct::getAnon( ctx, { text, in } );
			auto *global =
			  new llvm::GlobalVariable( *module,
			                            value->getType( ),
			                            true,
			                            llvm::GlobalValue::PrivateLinkage,
			                            value,
			                            "place" );
			global->setUnnamedAddr( llvm::GlobalValue::UnnamedAddr::Global );
			known = global;
		}
		return known;
	}

	llvm::Value *generate_code_state::place(
	  ast::ASTNodeStatementFunctionUser const *callee ) {
		if( caller_place and current_function and
		    functions.contains( current_function ) and
		    functions.at( current_function ) ==
		      builder.GetInsertBlock( )->getParent( ) ) {
			return caller_place;
		}
		return known_place( callee );
	}

	void generate_code_state::trap( std::string const &what, llvm::Value *at ) {
		trap( trap_messages and not evaluating
		        ? text_constant( what )
		        : llvm::ConstantPointerNull::get( builder.getPtrTy( ) ),
		      builder.getInt64( what.size( ) ),
		      at );
	}

	void generate_code_state::trap( llvm::Value *units, llvm::Value *size,
	                                llvm::Value *at ) {
		if( trap_messages and not evaluating ) {
			report_violation( at ? at : place( ),
			                  units,
			                  builder.CreateTrunc( size, builder.getInt32Ty( ) ) );
		}
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
	}

	void generate_code_state::trap_prefixed( std::string const &prefix,
	                                         llvm::Value *units,
	                                         llvm::Value *size,
	                                         llvm::Value *at ) {
		if( trap_messages and not evaluating ) {
			auto *ptr = builder.getPtrTy( );
			auto *i32 = builder.getInt32Ty( );
			auto *report = module->getFunction( "basically.violation.prefixed" );
			if( not report ) {
				report = llvm::Function::Create(
				  llvm::FunctionType::get(
				    builder.getVoidTy( ), { ptr, ptr, ptr, i32 }, false ),
				  llvm::Function::InternalLinkage,
				  "basically.violation.prefixed",
				  module.get( ) );
				report->addFnAttr( llvm::Attribute::NoInline );
				report->addFnAttr( llvm::Attribute::Cold );
				report->addFnAttr( llvm::Attribute::NoReturn );
				report->addFnAttr( llvm::Attribute::NoUnwind );
				report->setMemoryEffects( llvm::MemoryEffects::readOnly( ) |
				                          llvm::MemoryEffects::inaccessibleMemOnly( ) );
				auto b =
				  llvm::IRBuilder<>( llvm::BasicBlock::Create( ctx, "entry", report ) );
				auto *known = llvm::BasicBlock::Create( ctx, "known", report );
				auto *unknown = llvm::BasicBlock::Create( ctx, "unknown", report );
				auto print = module->getOrInsertFunction(
				  "dprintf", llvm::FunctionType::get( i32, { i32, ptr }, true ) );
				auto *where = report->getArg( 0 );
				auto *head = report->getArg( 1 );
				auto *message = report->getArg( 2 );
				auto *length = report->getArg( 3 );
				b.CreateCondBr( b.CreateIsNull( where ), unknown, known );
				b.SetInsertPoint( known );
				auto *pair = llvm::StructType::get( ctx, { ptr, ptr } );
				b.CreateCall(
				  print,
				  { b.getInt32( 2 ),
				    text_constant( "%s: %s: %.*s%s\n" ),
				    b.CreateLoad( ptr, where ),
				    head,
				    length,
				    message,
				    b.CreateLoad( ptr, b.CreateStructGEP( pair, where, 1 ) ) } );
				end_report( b );
				b.SetInsertPoint( unknown );
				b.CreateCall( print,
				              { b.getInt32( 2 ),
				                text_constant( "%s: %.*s\n" ),
				                head,
				                length,
				                message } );
				end_report( b );
			}
			builder.CreateCall( report,
			                    { at ? at : place( ),
			                      text_constant( prefix ),
			                      units,
			                      builder.CreateTrunc( size, i32 ) } );
		}
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
	}

	void generate_code_state::report_violation( llvm::Value *at,
	                                            llvm::Value *units,
	                                            llvm::Value *size ) {
		auto *ptr = builder.getPtrTy( );
		auto *i32 = builder.getInt32Ty( );
		auto *report = module->getFunction( "basically.violation" );
		if( not report ) {
			// Prints "place: what in function", or only what
			report = llvm::Function::Create(
			  llvm::FunctionType::get(
			    builder.getVoidTy( ), { ptr, ptr, i32 }, false ),
			  llvm::Function::InternalLinkage,
			  "basically.violation",
			  module.get( ) );
			report->addFnAttr( llvm::Attribute::NoInline );
			report->addFnAttr( llvm::Attribute::Cold );
			report->addFnAttr( llvm::Attribute::NoReturn );
			report->addFnAttr( llvm::Attribute::NoUnwind );
			// The program ends after it, so nothing can see what else it changes.
			// This lets code around a check be optimized as if it was not there
			report->setMemoryEffects( llvm::MemoryEffects::readOnly( ) |
			                          llvm::MemoryEffects::inaccessibleMemOnly( ) );
			auto b =
			  llvm::IRBuilder<>( llvm::BasicBlock::Create( ctx, "entry", report ) );
			auto *known = llvm::BasicBlock::Create( ctx, "known", report );
			auto *unknown = llvm::BasicBlock::Create( ctx, "unknown", report );
			auto print = module->getOrInsertFunction(
			  "dprintf", llvm::FunctionType::get( i32, { i32, ptr }, true ) );
			auto *where = report->getArg( 0 );
			auto *message = report->getArg( 1 );
			auto *length = report->getArg( 2 );
			b.CreateCondBr( b.CreateIsNull( where ), unknown, known );
			b.SetInsertPoint( known );
			auto *pair = llvm::StructType::get( ctx, { ptr, ptr } );
			b.CreateCall(
			  print,
			  { b.getInt32( 2 ),
			    text_constant( "%s: %.*s%s\n" ),
			    b.CreateLoad( ptr, where ),
			    length,
			    message,
			    b.CreateLoad( ptr, b.CreateStructGEP( pair, where, 1 ) ) } );
			end_report( b );
			b.SetInsertPoint( unknown );
			b.CreateCall(
			  print,
			  { b.getInt32( 2 ), text_constant( "%.*s\n" ), length, message } );
			end_report( b );
		}
		builder.CreateCall( report, { at, units, size } );
	}

	void generate_code_state::trap_with( std::string const &format,
	                                     std::vector<llvm::Value *> numbers,
	                                     llvm::Value *at ) {
		if( not trap_messages or evaluating ) {
			trap( std::string( ), at );
			return;
		}
		auto *ptr = builder.getPtrTy( );
		auto *i64 = builder.getInt64Ty( );
		auto *i32 = builder.getInt32Ty( );
		auto *describe = module->getFunction( "basically.violation.numbers" );
		if( not describe ) {
			// Makes the message on the stack, then prints it as any other.  C
			// ignores the numbers that the format does not use
			describe = llvm::Function::Create(
			  llvm::FunctionType::get(
			    builder.getVoidTy( ), { ptr, ptr, i64, i64, i64 }, false ),
			  llvm::Function::InternalLinkage,
			  "basically.violation.numbers",
			  module.get( ) );
			describe->addFnAttr( llvm::Attribute::NoInline );
			describe->addFnAttr( llvm::Attribute::Cold );
			describe->addFnAttr( llvm::Attribute::NoReturn );
			describe->addFnAttr( llvm::Attribute::NoUnwind );
			// As for basically.violation
			describe->setMemoryEffects( llvm::MemoryEffects::readOnly( ) |
			                            llvm::MemoryEffects::inaccessibleMemOnly( ) );
			auto const saved = llvm::IRBuilder<>::InsertPointGuard( builder );
			auto const saved_location = builder.getCurrentDebugLocation( );
			builder.SetInsertPoint(
			  llvm::BasicBlock::Create( ctx, "entry", describe ) );
			builder.SetCurrentDebugLocation( llvm::DebugLoc( ) );
			// Three numbers of 20 characters and the longest format fit
			constexpr std::uint64_t capacity = 192;
			auto *buffer = builder.CreateAlloca(
			  llvm::ArrayType::get( builder.getInt8Ty( ), capacity ) );
			auto print = module->getOrInsertFunction(
			  "snprintf", llvm::FunctionType::get( i32, { ptr, i64, ptr }, true ) );
			auto *size = builder.CreateCall( print,
			                                 { buffer,
			                                   builder.getInt64( capacity ),
			                                   describe->getArg( 1 ),
			                                   describe->getArg( 2 ),
			                                   describe->getArg( 3 ),
			                                   describe->getArg( 4 ) } );
			report_violation( describe->getArg( 0 ), buffer, size );
			end_report( builder );
			builder.SetCurrentDebugLocation( saved_location );
		}
		numbers.resize( 3, builder.getInt64( 0 ) );
		builder.CreateCall( describe,
		                    { at ? at : place( ),
		                      text_constant( format ),
		                      numbers[0],
		                      numbers[1],
		                      numbers[2] } );
		builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
	}

	void generate_code_state::trap_if( llvm::Value *condition,
	                                   daw::string_view name,
	                                   std::string const &what,
	                                   std::vector<llvm::Value *> const &numbers,
	                                   llvm::Value *at ) {
		auto *f = builder.GetInsertBlock( )->getParent( );
		auto const n = static_cast<std::string>( name );
		if( condition->getType( )->isVectorTy( ) ) {
			// A check of each lane of a vector fails when any lane does
			condition = builder.CreateOrReduce( condition );
		}
		if( auto const *known = llvm::dyn_cast<llvm::ConstantInt>( condition );
		    known and known->isZero( ) ) {
			return;
		}
		auto *stop = llvm::BasicBlock::Create( ctx, n, f );
		auto *cont = llvm::BasicBlock::Create( ctx, n + ".ok", f );
		builder.CreateCondBr( condition, stop, cont );
		builder.SetInsertPoint( stop );
		if( evaluating ) {
			// Says which check, and where
			forbidden( std::format( "it reached a precondition violation ({})", n ),
			           false );
		} else if( not numbers.empty( ) ) {
			trap_with( what, numbers, at );
		} else {
			trap( what.empty( ) ? describe_check( n ) : what, at );
		}
		builder.CreateUnreachable( );
		builder.SetInsertPoint( cont );
	}

	namespace {
		/// The LLVM intrinsic that gives a wrapped result and whether it did not
		/// fit
		[[nodiscard]] llvm::Intrinsic::ID with_overflow( ArithmeticOp op,
		                                                 bool is_signed ) {
			switch( op ) {
			case ArithmeticOp::Add:
				return is_signed ? llvm::Intrinsic::sadd_with_overflow
				                 : llvm::Intrinsic::uadd_with_overflow;
			case ArithmeticOp::Subtract:
				return is_signed ? llvm::Intrinsic::ssub_with_overflow
				                 : llvm::Intrinsic::usub_with_overflow;
			case ArithmeticOp::Multiply:
				return is_signed ? llvm::Intrinsic::smul_with_overflow
				                 : llvm::Intrinsic::umul_with_overflow;
			case ArithmeticOp::Divide:
			case ArithmeticOp::Remainder:
				break;
			}
			impl::do_error( "Division has no overflow intrinsic" );
		}
	} // namespace

	llvm::Value *generate_code_state::arithmetic_overflows( ArithmeticOp op,
	                                                        check::TypePtr t,
	                                                        llvm::Value *l,
	                                                        llvm::Value *r ) {
		bool const is_signed = check::lane_is_signed( t );
		auto *type = l->getType( );
		switch( op ) {
		case ArithmeticOp::Add:
		case ArithmeticOp::Subtract:
		case ArithmeticOp::Multiply:
			return builder.CreateExtractValue(
			  builder.CreateIntrinsic(
			    with_overflow( op, is_signed ), { type }, { l, r } ),
			  1 );
		case ArithmeticOp::Divide:
		case ArithmeticOp::Remainder: {
			// Only the lowest value divided by -1
			if( not is_signed ) {
				return llvm::Constant::getNullValue(
				  llvm::CmpInst::makeCmpResultType( type ) );
			}
			auto const lowest =
			  llvm::APInt::getSignedMinValue( type->getScalarSizeInBits( ) );
			return builder.CreateAnd(
			  builder.CreateICmpEQ( l, llvm::ConstantInt::get( type, lowest ) ),
			  builder.CreateICmpEQ( r, llvm::ConstantInt::getSigned( type, -1 ) ) );
		}
		}
		impl::do_error( "Unexpected arithmetic" );
	}

	llvm::Value *generate_code_state::integer_arithmetic( ArithmeticOp op,
	                                                      OnOverflow mode,
	                                                      check::TypePtr t,
	                                                      llvm::Value *l,
	                                                      llvm::Value *r ) {
		auto &b = builder;
		auto *type = l->getType( );
		bool const is_signed = check::lane_is_signed( t );
		auto const bits = type->getScalarSizeInBits( );
		auto *zero = llvm::Constant::getNullValue( type );
		auto *lowest =
		  llvm::ConstantInt::get( type, llvm::APInt::getSignedMinValue( bits ) );
		auto *highest =
		  llvm::ConstantInt::get( type,
		                          is_signed ? llvm::APInt::getSignedMaxValue( bits )
		                                    : llvm::APInt::getMaxValue( bits ) );
		switch( op ) {
		case ArithmeticOp::Add:
		case ArithmeticOp::Subtract:
		case ArithmeticOp::Multiply: {
			if( mode == OnOverflow::Wrap ) {
				return op == ArithmeticOp::Add        ? b.CreateAdd( l, r )
				       : op == ArithmeticOp::Subtract ? b.CreateSub( l, r )
				                                      : b.CreateMul( l, r );
			}
			if( mode == OnOverflow::Saturate and op != ArithmeticOp::Multiply ) {
				bool const adds = op == ArithmeticOp::Add;
				auto const id =
				  is_signed
				    ? ( adds ? llvm::Intrinsic::sadd_sat : llvm::Intrinsic::ssub_sat )
				    : ( adds ? llvm::Intrinsic::uadd_sat : llvm::Intrinsic::usub_sat );
				return b.CreateIntrinsic( id, { type }, { l, r } );
			}
			auto *pair =
			  b.CreateIntrinsic( with_overflow( op, is_signed ), { type }, { l, r } );
			auto *value = b.CreateExtractValue( pair, 0 );
			auto *overflowed = b.CreateExtractValue( pair, 1 );
			if( mode == OnOverflow::Trap ) {
				trap_if( overflowed, "int.overflow", t->display_name( ) + " overflow" );
				return value;
			}
			// A product that does not fit is below the lowest value when the signs
			// differ
			auto *nearest =
			  is_signed
			    ? b.CreateSelect(
			        b.CreateICmpSLT( b.CreateXor( l, r ), zero ), lowest, highest )
			    : static_cast<llvm::Value *>( highest );
			return b.CreateSelect( overflowed, nearest, value );
		}
		case ArithmeticOp::Divide:
		case ArithmeticOp::Remainder: {
			trap_if( b.CreateICmpEQ( r, zero ), "div.zero" );
			bool const is_remainder = op == ArithmeticOp::Remainder;
			if( not is_signed ) {
				return is_remainder ? b.CreateURem( l, r ) : b.CreateUDiv( l, r );
			}
			if( mode == OnOverflow::Trap ) {
				trap_if( arithmetic_overflows( op, t, l, r ),
				         "int.overflow",
				         t->display_name( ) + " overflow" );
				return is_remainder ? b.CreateSRem( l, r ) : b.CreateSDiv( l, r );
			}
			// LLVM's sdiv and srem are undefined for the lowest value and -1, so -1
			// is replaced with 1.  Dividing by -1 is negation, and the remainder is 0
			// for either
			auto *is_neg_one =
			  b.CreateICmpEQ( r, llvm::ConstantInt::getSigned( type, -1 ) );
			auto *divisor =
			  b.CreateSelect( is_neg_one, llvm::ConstantInt::get( type, 1 ), r );
			if( is_remainder ) {
				return b.CreateSRem( l, divisor );
			}
			auto *negated =
			  integer_arithmetic( ArithmeticOp::Subtract, mode, t, zero, l );
			return b.CreateSelect( is_neg_one, negated, b.CreateSDiv( l, divisor ) );
		}
		}
		impl::do_error( "Unexpected arithmetic" );
	}

	bool generate_code_state::block_terminated( ) {
		return builder.GetInsertBlock( )->getTerminator( ) != nullptr;
	}

	std::string generate_code_state::mangled_name(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		auto result = ( f.owner ? f.owner->name + "." : std::string( ) ) + f.name;
		if( f.name == "as" ) {
			// Conversions differ only by the type they convert to
			result += ' ' + f.checked_result_type->display_name( );
		}
		// A class's own types are in its name
		for( std::size_t n = f.owner ? f.owner->type_bindings.size( ) : 0U;
		     n < f.type_bindings.size( );
		     ++n ) {
			result += '[' + f.type_bindings[n].first + '=' +
			          f.type_bindings[n].second->display_name( ) + ']';
		}
		result += '(';
		bool first = true;
		for( auto const &p : f.params ) {
			if( not first ) {
				result += ',';
			}
			first = false;
			result += p->checked_type->display_name( );
		}
		result += ')';
		return result;
	}
} // namespace daw::basically::compile
