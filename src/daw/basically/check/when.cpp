// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//
// WHEN, the IF that is decided while compiling and makes no scope

#include "checker.h"

namespace daw::basically::check::detail {
	bool checker::when_condition( ASTNodeExpression &condition ) {
		auto const boolean = prog.types.get( "Boolean" );
		auto const t = check_expr( condition, boolean );
		fail_if( t != boolean,
		         std::format( "A WHEN condition must be a Boolean, not {}",
		                      type_name( t ) ) );
		if( auto const known = known_from_types( condition ); known ) {
			return *known;
		}
		if( auto const constant = constant_condition( condition ); constant ) {
			return *constant;
		}
		fail_if( not signatures_ready,
		         "This WHEN is needed before the program's functions can be run, "
		         "so its condition cannot call one" );
		auto const value =
		  evaluate_value( condition, boolean, "A WHEN condition", false );
		auto const *result =
		  value
		    ? dynamic_cast<ASTNodeExpressionValueBoolean const *>( value->get( ) )
		    : nullptr;
		fail_if( not result,
		         "A WHEN condition must be worked out while compiling" );
		return result->value;
	}

	std::vector<ASTNode const *> checker::expand_when( ASTNodeBlock &block,
	                                                   std::size_t n ) {
		auto &when = static_cast<ASTNodeStatementWhen &>( *block.body[n] );
		auto const here = impl::location_scope( when.line, when.file );
		auto &taken =
		  when_condition( *when.condition ) ? when.true_block : when.false_block;
		auto added = std::vector<ASTNode const *>( );
		auto body = daw::vector<ASTNodePtr>( );
		for( std::size_t i = 0; i < n; ++i ) {
			body.push_back( std::move( block.body[i] ) );
		}
		if( taken ) {
			for( auto &item : taken->body ) {
				added.push_back( item.get( ) );
				body.push_back( std::move( item ) );
			}
		}
		for( std::size_t i = n + 1; i < block.body.size( ); ++i ) {
			body.push_back( std::move( block.body[i] ) );
		}
		block.body = std::move( body );
		return added;
	}

	void checker::resolve_whens( class_info &ci ) {
		if( ci.decl->whens.empty( ) ) {
			return;
		}
		auto &decl = const_cast<ASTNodeStatementClass &>( *ci.decl );
		auto const here = impl::location_scope( decl.line, decl.file );
		fail_if( resolving_whens.contains( &ci ),
		         std::format( "CLASS {}: the condition of a WHEN in it needs the "
		                      "class's members, which depend on "
		                      "the WHEN",
		                      decl.name ) );
		struct restore_state {
			checker &self;
			class_info const *ci;
			function_context *ctx;
			std::string owner;
			std::vector<std::pair<std::string,
			                      ASTNodeExpressionTypeName const *>> const *bindings;
			ASTNodeStatementClass const *cls;
			~restore_state( ) {
				self.resolving_whens.erase( ci );
				self.ctx = ctx;
				self.const_owner = std::move( owner );
				self.outer_bindings = bindings;
				self.outer_class = cls;
			}
		};
		{
			resolving_whens.insert( &ci );
			auto const restore =
			  restore_state{ *this,
			                 &ci,
			                 std::exchange( ctx, nullptr ),
			                 std::exchange( const_owner, constants_of( decl ) ),
			                 std::exchange( outer_bindings, &decl.type_bindings ),
			                 std::exchange( outer_class, &decl ) };
			auto const flatten = [&]( this auto const &self,
			                          ASTNodeStatementClass &part ) -> void {
				// Every condition first, in order, then the members are moved in,
				// last first, so that the earlier places stay right
				auto taken = std::vector<ASTNodeStatementClass *>( );
				for( auto &when : part.whens ) {
					auto const at = impl::location_scope( when.line, when.file );
					auto *chosen = when_condition( *when.condition )
					                 ? when.true_part.get( )
					                 : when.false_part.get( );
					if( chosen ) {
						self( *chosen );
					}
					taken.push_back( chosen );
				}
				auto insert = []( auto &into, auto &from, std::size_t at ) {
					auto result = std::remove_cvref_t<decltype( into )>( );
					for( std::size_t i = 0; i < at; ++i ) {
						result.push_back( std::move( into[i] ) );
					}
					for( auto &item : from ) {
						result.push_back( std::move( item ) );
					}
					for( std::size_t i = at; i < into.size( ); ++i ) {
						result.push_back( std::move( into[i] ) );
					}
					into = std::move( result );
				};
				for( auto i = part.whens.size( ); i-- > 0; ) {
					if( auto *chosen = taken[i]; chosen ) {
						insert(
						  part.variables, chosen->variables, part.whens[i].variable_at );
						insert(
						  part.functions, chosen->functions, part.whens[i].function_at );
						insert(
						  part.operators, chosen->operators, part.whens[i].operator_at );
					}
				}
				part.whens.clear( );
			};
			flatten( decl );
			collect_class( ci );
		}
		// A generic class's are signed by ensure_signed
		if( not decl.generic and unsigned_classes.erase( &ci ) > 0 ) {
			sign_class( ci );
		}
	}

	void checker::sign_class( class_info &ci ) {
		for( auto *f : class_functions( ci ) ) {
			prepare_signature( *f );
		}
		classify_constructors( ci );
		check_index_operators( ci );
		check_conversion_operators( ci );
	}
} // namespace daw::basically::check::detail
