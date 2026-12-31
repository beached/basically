// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "daw/basically/ast.h"
#include "daw/basically/ast/ast_node_statement_const.h"
#include "daw/basically/ast/payload_binding.h"
#include "daw/basically/compile.h"
#include "daw/basically/compile/certain_violation.h"
#include "daw/basically/compile/generate_code_state.h"

#include <array>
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
	llvm::StructType *generate_code_state::array_type( unsigned rank ) {
		auto const name =
		  rank == 1 ? std::string( "Array" ) : "Array" + std::to_string( rank );
		if( auto *t = llvm::StructType::getTypeByName( ctx, name ); t ) {
			return t;
		}
		// Elements, size, capacity, and requested over-alignment
		auto *ptr = llvm::PointerType::getUnqual( ctx );
		auto *i64 = llvm::Type::getInt64Ty( ctx );
		if( rank > 1 ) {
			// Then the size of each dimension
			return llvm::StructType::create( ctx,
			                                 { ptr,
			                                   i64,
			                                   i64,
			                                   builder.getInt8Ty( ),
			                                   llvm::ArrayType::get( i64, rank ) },
			                                 name );
		}
		return llvm::StructType::create(
		  ctx, { ptr, i64, i64, builder.getInt8Ty( ) }, name );
	}

	llvm::Type *generate_code_state::llvm_type( check::TypePtr t ) {
		auto const info = check::get_type_info( t );
		switch( info.kind ) {
		case check::TypeKind::Boolean:
			return llvm::Type::getInt1Ty( ctx );
		case check::TypeKind::SignedInteger:
		case check::TypeKind::UnsignedInteger:
		case check::TypeKind::Byte:
		case check::TypeKind::Char8:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Enum:
			return llvm::Type::getIntNTy( ctx, info.bits );
		case check::TypeKind::Handle:
			return llvm::PointerType::getUnqual( ctx );
		case check::TypeKind::Float:
			return info.bits == 32 ? llvm::Type::getFloatTy( ctx )
			                       : llvm::Type::getDoubleTy( ctx );
		case check::TypeKind::Array:
			return array_type( t->rank );
		case check::TypeKind::FixedArray:
			// The elements in place, as one dimension
			return llvm::ArrayType::get(
			  llvm_type( element_of( t ) ),
			  static_cast<std::uint64_t>( check::fixed_count( t ) ) );
		case check::TypeKind::Class:
			return class_type( t );
		case check::TypeKind::Any:
			// The error, with its type
			return error_type( );
		case check::TypeKind::Vector: {
			auto *lane = info.element == check::TypeKind::Float
			               ? ( info.bits == 32 ? llvm::Type::getFloatTy( ctx )
			                                   : llvm::Type::getDoubleTy( ctx ) )
			               : llvm::Type::getIntNTy( ctx, info.bits );
			return llvm::FixedVectorType::get( lane, info.lanes );
		}
		}
		not_implemented( );
	}

	llvm::Type *generate_code_state::llvm_param_type( check::TypePtr t ) {
		if( check::passed_by_pointer( t ) ) {
			return llvm::PointerType::getUnqual( ctx );
		}
		return llvm_type( t );
	}

	llvm::Value *generate_code_state::widen( llvm::Value *v, check::TypePtr from,
	                                         check::TypePtr to ) {
		daw_fail_if( not check::implicitly_convertible( from, to ),
		             "Unexpected implicit conversion" );
		if( from == to ) {
			return v;
		}
		if( check::is_vector( to ) ) {
			// A value copied into every lane, widened to the element first
			auto *vector = llvm::cast<llvm::FixedVectorType>( llvm_type( to ) );
			auto *lane = vector->getElementType( );
			if( v->getType( ) != lane ) {
				v = check::lane_is_float( to )    ? builder.CreateFPExt( v, lane )
				    : check::lane_is_signed( to ) ? builder.CreateSExt( v, lane )
				                                  : builder.CreateZExt( v, lane );
			}
			return builder.CreateVectorSplat( vector->getNumElements( ), v );
		}
		auto const info = check::get_type_info( from );
		switch( info.kind ) {
		case check::TypeKind::SignedInteger:
			return builder.CreateSExt( v, llvm_type( to ) );
		case check::TypeKind::UnsignedInteger:
			return builder.CreateZExt( v, llvm_type( to ) );
		case check::TypeKind::Float:
			return builder.CreateFPExt( v, llvm_type( to ) );
		case check::TypeKind::Boolean:
		case check::TypeKind::Byte:
		case check::TypeKind::Char8:
		case check::TypeKind::CodePoint:
		case check::TypeKind::Enum:
		case check::TypeKind::Handle:
		case check::TypeKind::Array:
		case check::TypeKind::FixedArray:
		case check::TypeKind::Class:
		case check::TypeKind::Any:
		case check::TypeKind::Vector:
			break;
		}
		not_implemented( );
	}

	llvm::Value *
	generate_code_state::generate_as( ast::ASTNodeExpression const &e,
	                                  check::TypePtr to ) {
		auto *v = e.generate_code( *this );
		daw_fail_if( not v, "Expected a value" );
		return widen( v, e.checked_type, to );
	}

	llvm::Value *generate_code_state::default_value( check::TypePtr t ) {
		if( check::is_enum( t ) ) {
			// The first it lists, as 0 need not be one of its values
			return enum_constant( t, t->enum_decl->values.front( ).number );
		}
		return llvm::Constant::getNullValue( llvm_type( t ) );
	}

	namespace {
		/// The variable an assignable expression refers to, for spotting an
		/// object passed both as a MUTABLE argument and a read-only one
		[[nodiscard]] ast::ASTNode const *
		root_variable( ast::ASTNodeExpression const &e ) {
			if( auto const *id = dynamic_cast<ast::ASTNodeIdentifier const *>( &e );
			    id ) {
				// A FOREACH element is an element of its group
				if( auto const *fe =
				      dynamic_cast<ast::ASTNodeStatementLoopForEach const *>(
				        id->declaration );
				    fe and fe->group_is_variable ) {
					return root_variable( *fe->group );
				}
				// A CONST is made where it is used, as a literal is, so it is not a
				// variable
				if( dynamic_cast<ast::ASTNodeStatementConst const *>(
				      id->declaration ) ) {
					return nullptr;
				}
				// A payload binding is part of the VARIANT
				if( auto const binding = ast::as_payload_binding( id->declaration );
				    binding.source ) {
					if( auto const *root = root_variable( *binding.source ); root ) {
						return root;
					}
				}
				return id->declaration;
			}
			if( auto const *ix =
			      dynamic_cast<ast::ASTNodeExpressionIndex const *>( &e );
			    ix and not ix->created_element ) {
				return root_variable( *ix->target );
			}
			if( auto const *m =
			      dynamic_cast<ast::ASTNodeExpressionMemberAccess const *>( &e );
			    m ) {
				return root_variable( *m->object );
			}
			if( auto const *b =
			      dynamic_cast<ast::ASTNodeExpressionBracketed const *>( &e );
			    b ) {
				return root_variable( *b->expression );
			}
			return nullptr;
		}
	} // namespace

	ast::ASTNode const *
	generate_code_state::root_of( ast::ASTNodeExpression const &e ) const {
		auto const *root = root_variable( e );
		return root and prog->member_of.contains( root ) ? current_function : root;
	}

	bool generate_code_state::lambda_changes( ast::ASTNodeExpression const &arg,
	                                          ast::ASTNode const *root ) const {
		return lambdas_change( prog->lambdas_in( arg.checked_type ), root );
	}

	bool generate_code_state::callee_changes(
	  ast::ASTNodeStatementFunctionUser const &f, ast::ASTNode const *root ) {
		if( not f.owner ) {
			return false;
		}
		auto it = owner_lambdas.find( f.owner );
		if( it == owner_lambdas.end( ) ) {
			it = owner_lambdas
			       .emplace( f.owner, std::vector<check::class_info const *>( ) )
			       .first;
			for( auto const &[t, ci] : prog->classes ) {
				if( ci.decl == f.owner ) {
					it->second = prog->lambdas_in( t );
					break;
				}
			}
		}
		return lambdas_change( it->second, root );
	}

	bool generate_code_state::lambdas_change(
	  std::vector<check::class_info const *> const &lambdas,
	  ast::ASTNode const *root ) const {
		return std::any_of(
		  lambdas.begin( ), lambdas.end( ), [&]( auto const *lc ) {
			  return std::any_of(
			    lc->captures.begin( ), lc->captures.end( ), [&]( auto const &c ) {
				    return c.changed and root_of( *c.source ) == root;
			    } );
		  } );
	}

	bool generate_code_state::is_empty_object( check::TypePtr t ) {
		if( not t or not check::is_object( t ) or check::is_array( t ) or
		    needs_destroy( t ) ) {
			return false;
		}
		if( check::is_fixed_array( t ) ) {
			return is_empty_object( element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) or it->second.copy_constructor ) {
			return false;
		}
		return module->getDataLayout( ).getTypeAllocSize( class_type( t ) ) == 0;
	}

	bool generate_code_state::has_copy_constructor( check::TypePtr t ) const {
		if( not t or not check::is_object( t ) ) {
			return false;
		}
		if( check::is_array( t ) or check::is_fixed_array( t ) ) {
			return has_copy_constructor( element_of( t ) );
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) ) {
			return false;
		}
		if( it->second.copy_constructor ) {
			return true;
		}
		return std::any_of( it->second.members.begin( ),
		                    it->second.members.end( ),
		                    [&]( auto const *m ) {
			                    return has_copy_constructor( m->checked_type );
		                    } );
	}

	bool generate_code_state::has_fixed_array( check::TypePtr t ) const {
		if( not t or not check::is_object( t ) ) {
			return false;
		}
		if( check::is_fixed_array( t ) ) {
			return true;
		}
		if( check::is_array( t ) ) {
			return false;
		}
		auto const it = prog->classes.find( t );
		if( it == prog->classes.end( ) ) {
			return false;
		}
		return std::any_of( it->second.members.begin( ),
		                    it->second.members.end( ),
		                    [&]( auto const *m ) {
			                    return has_fixed_array( m->checked_type );
		                    } );
	}

	bool generate_code_state::has_cache_member( check::TypePtr t ) const {
		auto seen = std::set<check::TypePtr>( );
		auto check = [&]( auto &self, check::TypePtr cur ) -> bool {
			if( not cur or not check::is_object( cur ) ) {
				return false;
			}
			if( check::is_array( cur ) or check::is_fixed_array( cur ) ) {
				return self( self, element_of( cur ) );
			}
			if( not seen.insert( cur ).second ) {
				return false;
			}
			auto const it = prog->classes.find( cur );
			if( it == prog->classes.end( ) ) {
				return false;
			}
			return std::any_of( it->second.members.begin( ),
			                    it->second.members.end( ),
			                    [&]( auto const *m ) {
				                    return m->is_cache or self( self, m->checked_type );
			                    } );
		};
		return check( check, t );
	}

	bool generate_code_state::is_deeply_readonly_type( check::TypePtr t ) const {
		auto seen = std::set<check::TypePtr>( );
		auto check = [&]( auto &self, check::TypePtr cur ) -> bool {
			if( not cur ) {
				return false;
			}
			if( check::is_handle( cur ) ) {
				return false;
			}
			if( check::is_array( cur ) or check::is_fixed_array( cur ) ) {
				return self( self, element_of( cur ) );
			}
			if( not check::is_class( cur ) ) {
				return true;
			}
			if( not seen.insert( cur ).second ) {
				return true;
			}
			auto const it = prog->classes.find( cur );
			if( it == prog->classes.end( ) ) {
				return false;
			}
			auto const &ci = it->second;
			if( ci.is_mutable_view or ci.is_dispatch_table or
			    ( ci.is_lambda and not ci.captures.empty( ) ) ) {
				return false;
			}
			return std::all_of(
			  ci.members.begin( ), ci.members.end( ), [&]( auto const *m ) {
				  return not m->is_cache and self( self, m->checked_type );
			  } );
		};
		return check( check, t );
	}

	llvm::Type *generate_code_state::register_object_type( check::TypePtr t ) {
		if( not t or not check::is_class( t ) or is_empty_object( t ) or
		    needs_destroy( t ) or not copyable( t ) or has_copy_constructor( t ) ) {
			return nullptr;
		}
		auto const &layout = module->getDataLayout( );
		auto *st = class_type( t );
		auto const size = layout.getTypeAllocSize( st ).getFixedValue( );
		auto const reg_bytes = layout.getPointerSize( );
		if( size == 0 or size > 2 * reg_bytes ) {
			return nullptr;
		}
		// If the struct has at most 2 scalar leaf fields, passing it directly lets
		// LLVM place each field in its natural register class (GPR or FP/SIMD).
		// With more fields (e.g. 4 Bytes), pack into 1-2 integer registers so LLVM
		// does not expand each field into its own argument register
		unsigned leaves = 0;
		auto count_leaves = [&]( auto &self, llvm::Type *ty ) -> void {
			if( leaves > 2 ) {
				return;
			}
			if( auto *sub = llvm::dyn_cast<llvm::StructType>( ty ) ) {
				for( auto *elem : sub->elements( ) ) {
					self( self, elem );
				}
			} else if( auto *arr = llvm::dyn_cast<llvm::ArrayType>( ty ) ) {
				if( arr->getNumElements( ) > 2 ) {
					leaves = 3;
					return;
				}
				for( std::uint64_t i = 0; i < arr->getNumElements( ); ++i ) {
					self( self, arr->getElementType( ) );
				}
			} else {
				++leaves;
			}
		};
		count_leaves( count_leaves, st );
		if( leaves <= 2 ) {
			return st;
		}
		if( size <= reg_bytes ) {
			return llvm::IntegerType::get( ctx, static_cast<unsigned>( size * 8 ) );
		}
		return llvm::StructType::get(
		  ctx,
		  { llvm::IntegerType::get( ctx, static_cast<unsigned>( reg_bytes * 8 ) ),
		    llvm::IntegerType::get(
		      ctx, static_cast<unsigned>( ( size - reg_bytes ) * 8 ) ) },
		  true );
	}

	llvm::Value *
	generate_code_state::load_register_object( check::TypePtr t,
	                                           llvm::Value *address ) {
		auto *reg_t = register_object_type( t );
		auto const align =
		  module->getDataLayout( ).getABITypeAlign( class_type( t ) );
		return builder.CreateAlignedLoad( reg_t, address, align );
	}

	void generate_code_state::store_register_object( check::TypePtr t,
	                                                 llvm::Value *value,
	                                                 llvm::Value *address ) {
		auto const align =
		  module->getDataLayout( ).getABITypeAlign( class_type( t ) );
		builder.CreateAlignedStore( value, address, align );
	}

	bool generate_code_state::passes_result(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		return f.checked_result_type and
		       check::is_object( f.checked_result_type ) and
		       not is_empty_object( f.checked_result_type );
	}

	bool
	generate_code_state::passes_me( ast::ASTNodeStatementFunctionUser const &f ) {
		return f.owner and
		       not is_empty_object( prog->types.find( f.owner->name, 0 ) );
	}

	bool generate_code_state::passes_me_by_value(
	  ast::ASTNodeStatementFunctionUser const &f ) {
		if( not passes_me( f ) or f.mutates_me or f.is_constructor or
		    f.is_destructor or f.views_object ) {
			return false;
		}
		auto const owner_t = prog->types.find( f.owner->name, 0 );
		if( f.is_unsafe and has_fixed_array( owner_t ) ) {
			return false;
		}
		return register_object_type( owner_t ) != nullptr;
	}

	bool generate_code_state::passes_param(
	  ast::ASTNodeStatementFunctionParam const &p ) {
		return not is_empty_object( p.checked_type );
	}

	bool generate_code_state::passes_param_by_value(
	  ast::ASTNodeStatementFunctionUser const &f,
	  ast::ASTNodeStatementFunctionParam const &p ) {
		if( p.is_mutable or p.is_viewed or not passes_param( p ) ) {
			return false;
		}
		if( f.is_unsafe and has_fixed_array( p.checked_type ) ) {
			return false;
		}
		return register_object_type( p.checked_type ) != nullptr;
	}

	llvm::Value *generate_code_state::call(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<ast::ASTNodeExpression const *> const &args, llvm::Value *me,
	  llvm::Value *sret, ast::ASTNode const *me_root, bool never_inline,
	  bool always_inline, bool must_tail ) {
		return call_with( f,
		                  argument_values( f, args, me_root, true, me ),
		                  me,
		                  sret,
		                  true,
		                  never_inline,
		                  always_inline,
		                  must_tail );
	}

	llvm::Value *generate_code_state::atomic_intrinsic(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<llvm::Value *> const &arguments ) {
		using Ordering = llvm::AtomicOrdering;
		auto name = std::string_view( f.intrinsic );
		name.remove_prefix( std::string_view( "atomic_" ).size( ) );
		if( name.ends_with( "_at" ) ) {
			name.remove_suffix( 3 );
		}
		// The members of each ENUM of orders, in the order they are declared
		static constexpr auto load_orders =
		  std::array{ Ordering::Monotonic,
		              Ordering::Acquire,
		              Ordering::SequentiallyConsistent };
		static constexpr auto store_orders =
		  std::array{ Ordering::Monotonic,
		              Ordering::Release,
		              Ordering::SequentiallyConsistent };
		static constexpr auto memory_orders =
		  std::array{ Ordering::Monotonic,
		              Ordering::Acquire,
		              Ordering::Release,
		              Ordering::AcquireRelease,
		              Ordering::SequentiallyConsistent };
		auto const order = [&]( std::size_t n, auto const &orders ) {
			auto const *known = llvm::dyn_cast<llvm::ConstantInt>( arguments[n] );
			return known ? orders.at( known->getZExtValue( ) )
			             : Ordering::SequentiallyConsistent;
		};
		auto &b = builder;
		auto *place = arguments[0];
		auto const &layout = module->getDataLayout( );
		auto const align_of = [&]( llvm::Type *t ) {
			return llvm::Align( layout.getTypeStoreSize( t ).getFixedValue( ) );
		};
		if( name == "load" ) {
			auto *type = llvm_type( f.checked_result_type );
			auto const how = order( 1, load_orders );
			auto *result = b.CreateAlignedLoad( type, place, align_of( type ) );
			result->setAtomic( how );
			return result;
		}
		if( name.starts_with( "compare_exchange" ) ) {
			auto const success = order( 3, memory_orders );
			auto const failure = order( 4, load_orders );
			auto *expected = arguments[1];
			auto *desired = arguments[2];
			auto *type = desired->getType( );
			auto *pair = b.CreateAtomicCmpXchg( place,
			                                    b.CreateLoad( type, expected ),
			                                    desired,
			                                    align_of( type ),
			                                    success,
			                                    failure );
			pair->setWeak( name.ends_with( "weak" ) );
			b.CreateStore( b.CreateExtractValue( pair, 0 ), expected );
			return b.CreateExtractValue( pair, 1 );
		}
		auto *value = arguments[1];
		auto const align = align_of( value->getType( ) );
		if( name == "store" ) {
			b.CreateAlignedStore( value, place, align )
			  ->setAtomic( order( 2, store_orders ) );
			return nullptr;
		}
		using Operation = llvm::AtomicRMWInst::BinOp;
		auto const operation = name == "fetch_add"   ? Operation::Add
		                       : name == "fetch_sub" ? Operation::Sub
		                       : name == "fetch_or"  ? Operation::Or
		                                             : Operation::Xchg;
		return b.CreateAtomicRMW(
		  operation, place, value, align, order( 2, memory_orders ) );
	}

	llvm::Value *generate_code_state::llvm_intrinsic(
	  ast::ASTNodeStatementFunctionUser const &f,
	  std::vector<llvm::Value *> const &arguments ) {
		auto const &name = f.intrinsic;
		auto const describe = std::format( "INTRINSIC \"{}\" of {}", name, f.name );
		auto const id = llvm::Intrinsic::lookupIntrinsicID( name );
		if( id == llvm::Intrinsic::not_intrinsic ) {
			impl::do_error( describe + " is not one of LLVM's intrinsics" );
		}
		auto params = std::vector<llvm::Type *>( );
		for( auto const &param : f.params ) {
			params.push_back( llvm_type( param->checked_type ) );
		}
		auto *result_type = f.checked_result_type
		                      ? llvm_type( f.checked_result_type )
		                      : llvm::Type::getVoidTy( ctx );
		auto *type = llvm::FunctionType::get( result_type, params, false );
		auto show = []( llvm::Type const *t ) {
			auto text = std::string( );
			auto out = llvm::raw_string_ostream( text );
			t->print( out );
			return text;
		};
		// The types of an overloaded intrinsic, such as llvm.ctpop's, come from
		// the declaration
		auto overloads = llvm::SmallVector<llvm::Type *>( );
		if( not llvm::Intrinsic::getIntrinsicSignature( id, type, overloads ) ) {
			auto const expected =
			  llvm::Intrinsic::isOverloaded( id )
			    ? std::string( ", for any of the types it is overloaded for" )
			    : ": LLVM's is " + show( llvm::Intrinsic::getType( ctx, id ) );
			impl::do_error(
			  std::format( "{} is declared as {}, which is not its signature{}",
			               describe,
			               show( type ),
			               expected ) );
		}
		auto *declaration =
		  llvm::Intrinsic::getOrInsertDeclaration( module.get( ), id, overloads );
		if( name != llvm::Intrinsic::getBaseName( id ) and
		    declaration->getName( ) != name ) {
			impl::do_error(
			  std::format( "{}: for the declared types, LLVM's name is {}",
			               describe,
			               declaration->getName( ).str( ) ) );
		}
		// Another target's intrinsic cannot be compiled.  The function calling it
		// is an error unless it is unused, e.g. in a branch for another target
		if( llvm::Intrinsic::isTargetIntrinsic( id ) ) {
			auto const prefix = std::string_view( name ).substr( 5 ).substr(
			  0, std::string_view( name ).substr( 5 ).find( '.' ) );
			auto const target = llvm::Triple::getArchTypePrefix(
			  module->getTargetTriple( ).getArch( ) );
			if( prefix != std::string_view( target.data( ), target.size( ) ) ) {
				unsupported.emplace_back(
				  builder.GetInsertBlock( )->getParent( ),
				  std::format( "{} is for {} CPUs, not {}",
				               describe,
				               prefix,
				               module->getTargetTriple( ).str( ) ) );
				builder.CreateIntrinsic( llvm::Intrinsic::trap, { } );
				return result_type->isVoidTy( ) ? nullptr
				                                : llvm::PoisonValue::get( result_type );
			}
		}
		for( unsigned n = 0; n < arguments.size( ); ++n ) {
			if( declaration->hasParamAttribute( n, llvm::Attribute::ImmArg ) and
			    not llvm::isa<llvm::Constant>( arguments[n] ) ) {
				impl::do_error( std::format(
				  "Argument {} of {} must be a constant, as LLVM needs its value "
				  "when compiling",
				  n + 1U,
				  f.name ) );
			}
		}
		return builder.CreateCall( declaration, arguments );
	}
} // namespace daw::basically::compile
