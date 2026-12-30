// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

// std.Function( of Signature ) is a VARIANT with an alternative for each type
// of callable the program makes into one.  All of them are known once checking
// is done, and its operator () is then a SWITCH that calls the one it holds. So
// the analyses of what is changed and thrown see ordinary calls

namespace daw::basically::check::detail {
	namespace {
		/// Makes nodes that are at one place in the source
		struct at_place {
			decltype( ASTNode::line ) line;
			decltype( ASTNode::file ) file;

			template<typename Node>
			[[nodiscard]] daw::unique_ptr<Node>
			operator( )( daw::unique_ptr<Node> node ) const {
				node->line = line;
				node->file = file;
				return node;
			}

			[[nodiscard]] ASTNodeExpressionPtr name( std::string_view text ) const {
				return ( *this )( daw::make_unique<ASTNodeIdentifier>( text ) );
			}

			[[nodiscard]] daw::unique_ptr<ASTNodeExpressionTypeName>
			type( TypePtr t ) const {
				auto result = ( *this )( daw::make_unique<ASTNodeExpressionTypeName>(
				  t->identifier, t->rank ) );
				result->extents = t->extents;
				return result;
			}
		};

		[[nodiscard]] std::string parameter_name( std::size_t n ) {
			return "$p" + std::to_string( n );
		}

		void append_parameter( ASTNodeStatementFunctionUser &f, at_place const &at,
		                       std::string const &name, TypePtr t,
		                       bool is_mutable ) {
			auto param =
			  at( daw::make_unique<ASTNodeStatementFunctionParam>( name ) );
			param->type = at.type( t );
			param->is_mutable = is_mutable;
			f.params.push_back( std::move( param ) );
		}

		[[nodiscard]] daw::vector<ASTNodeExpressionPtr>
		parameter_names( at_place const &at, std::size_t count ) {
			auto result = daw::vector<ASTNodeExpressionPtr>( );
			for( std::size_t n = 0; n < count; ++n ) {
				result.push_back( at.name( parameter_name( n ) ) );
			}
			return result;
		}
	} // namespace

	TypePtr checker::signature_type( ASTNodeExpressionTypeName &name ) {
		auto info = signature_info{ };
		auto text = std::string( "function(" );
		for( std::size_t n = 0; n < name.signature_params.size( ); ++n ) {
			auto const t = resolve_type( *name.signature_params[n] );
			fail_if( signatures.contains( t ),
			         "A signature's parameter cannot be a signature" );
			info.params.push_back( t );
			info.is_mutable.push_back( name.signature_mutable[n] );
			text += ( n == 0 ? " " : ", " ) + type_name( t ) +
			        ( name.signature_mutable[n] ? " mutable" : "" );
		}
		text += " )";
		if( name.signature_result ) {
			info.result = resolve_type( *name.signature_result );
			fail_if( signatures.contains( info.result ),
			         "A signature's result cannot be a signature" );
			text += " as " + type_name( info.result );
		}
		auto &result = signature_types[text];
		if( not result ) {
			prog.types.types.push_back(
			  daw::make_unique<ASTNodeExpressionTypeName>( text ) );
			prog.types.types.back( )->is_signature = true;
			result = prog.types.types.back( ).get( );
			signatures[result] = std::move( info );
		}
		return result;
	}

	/// operator ()( $p0 as T0, ... ) as R
	///   Pre( self.has_value( ), "..." )
	void checker::declare_function_call( ASTNodeStatementClass &copy,
	                                     TypePtr signature ) {
		auto const found = signatures.find( signature );
		fail_if( found == signatures.end( ),
		         "std.Function takes a signature: std.Function( of function( Int64 "
		         ") as Int64 )" );
		auto const &info = found->second;
		auto const at = at_place{ copy.line, copy.file };
		auto call = at( daw::make_unique<ASTNodeStatementFunctionUser>( "()" ) );
		for( std::size_t n = 0; n < info.params.size( ); ++n ) {
			append_parameter(
			  *call, at, parameter_name( n ), info.params[n], info.is_mutable[n] );
		}
		if( info.result ) {
			call->set_result_type( at.type( info.result ) );
		}
		call->contracts.push_back(
		  { at( daw::make_unique<ASTNodeExpressionMethodCall>(
		      at.name( "self" ),
		      "has_value",
		      daw::vector<ASTNodeExpressionPtr>( ) ) ),
		    false,
		    at( daw::make_unique<ASTNodeExpressionValueString>(
		      "a std.Function with nothing in it was called",
		      ast::IsConstant::Yes ) ),
		    { },
		    "has_value( )" } );
		call->body = daw::make_unique<ASTNodeBlock>( );
		copy.append_operator( at(
		  daw::make_unique<ASTNodeStatementOperator>( std::move( call ), 0U ) ) );
	}

	bool checker::is_function_conversion( TypePtr from, TypePtr to ) {
		if( not from or not to or from == to or
		    not function_values.contains( to ) ) {
			return false;
		}
		auto const *ci = class_of( from );
		return ci and has_call_operator( *ci );
	}

	/// The alternative of ci that holds a from, adding it the first time
	checker::function_target const &checker::add_function_target( class_info &ci,
	                                                              TypePtr from ) {
		auto &fv = function_values.at( ci.type );
		if( auto const found = fv.targets.find( from );
		    found != fv.targets.end( ) ) {
			return found->second;
		}
		fail_if( fv.filled,
		         std::format( "A {} cannot be made into a {} here",
		                      type_name( from ),
		                      type_name( ci.type ) ) );
		auto &source = *class_of( from );
		ensure_members( source );
		fail_if( source.is_dispatch_table,
		         std::format( "A dispatch table cannot be kept in a {}",
		                      type_name( ci.type ) ) );
		fail_if( not compute_copyable( source ),
		         std::format( "A {} cannot be copied, so a {} cannot hold it",
		                      type_name( from ),
		                      type_name( ci.type ) ) );
		auto const info = signatures.at( fv.signature );
		auto const at = at_place{
		  static_cast<decltype( ASTNode::line )>( impl::error_location.line ),
		  impl::error_location.file };
		bool const held = not source.captures.empty( ) or
		                  not source.members.empty( ) or
		                  source.destructor != nullptr;
		auto const held_type =
		  held ? instantiate_class( "__Held", { from } ) : nullptr;

		// FUNCTION ( $held AS __Held( of T ), $p0 AS T0, ... )
		//   RETURN $held.boxed.value( $p0, ... )
		// or for a callable that holds nothing
		//   VAR $callable AS T
		//   RETURN $callable( $p0, ... )
		auto const number = function_adapter_count++;
		auto const adapter_name = "$function_value" + std::to_string( number );
		auto adapter =
		  at( daw::make_unique<ASTNodeStatementFunctionUser>( adapter_name ) );
		if( held ) {
			append_parameter( *adapter, at, "$held", held_type, false );
		}
		for( std::size_t n = 0; n < info.params.size( ); ++n ) {
			append_parameter(
			  *adapter, at, parameter_name( n ), info.params[n], info.is_mutable[n] );
		}
		adapter->passes_caller_place = true;
		adapter->body = daw::make_unique<ASTNodeBlock>( );
		auto call = ASTNodeExpressionPtr( );
		// A FUNCTION's name is called as written, so that its Pre is checked here
		auto const named = std::find_if(
		  function_objects.begin( ), function_objects.end( ), [&]( auto const &f ) {
			  return f.second == from;
		  } );
		ASTNodeExpressionFunctionCall const *by_name = nullptr;
		if( named != function_objects.end( ) ) {
			auto direct = at( daw::make_unique<ASTNodeExpressionFunctionCall>(
			  named->first, parameter_names( at, info.params.size( ) ) ) );
			by_name = direct.get( );
			call = std::move( direct );
		} else if( held ) {
			auto boxed = at( daw::make_unique<ASTNodeExpressionMemberAccess>(
			  at.name( "$held" ), "boxed" ) );
			call = at( daw::make_unique<ASTNodeExpressionMethodCall>(
			  std::move( boxed ),
			  "value",
			  parameter_names( at, info.params.size( ) ) ) );
		} else {
			auto object = at( daw::make_unique<ASTNodeStatementVar>(
			  at( daw::make_unique<ASTNodeIdentifier>( "$callable" ) ),
			  at.type( from ) ) );
			adapter->body->append( std::move( object ) );
			call = at( daw::make_unique<ASTNodeExpressionFunctionCall>(
			  "$callable", parameter_names( at, info.params.size( ) ) ) );
		}
		adapter->body->append(
		  at( daw::make_unique<ASTNodeStatementReturn>( std::move( call ) ) ) );
		auto *result = adapter.get( );
		function_adapters.insert( result );
		prog.instances.push_back( std::move( adapter ) );
		callables.push_back( callable{ result->name, false, result } );
		prepare_signature( *result );
		auto *const saved_ctx = ctx;
		try {
			ensure_checked( *result );
		} catch( impl::compile_error const &error ) {
			// The adapter is not the program's, so its error is given as the
			// conversion's
			// What was being checked when it came is gone
			ctx = saved_ctx;
			auto const prefix = "In FUNCTION " + adapter_name + ": ";
			auto const at_adapter = error.message.find( prefix );
			if( at_adapter == std::string::npos ) {
				throw;
			}
			fail( std::format(
			  "A {} cannot hold {}: {}",
			  type_name( ci.type ),
			  named != function_objects.end( ) ? named->first
			                                   : "a " + type_name( from ),
			  error.message.substr( at_adapter + prefix.size( ) ) ) );
		}
		auto const given = result->checked_result_type;
		fail_if(
		  given != info.result and
		    not( given and info.result and
		         implicitly_convertible( given, info.result ) ),
		  std::format( "A {} cannot hold a {}, which gives {}",
		               type_name( ci.type ),
		               type_name( from ),
		               given ? type_name( given ) : std::string( "nothing" ) ) );
		// The adapter widens what the callable gives
		result->checked_result_type = info.result;
		// As in a call, a parameter can be wider than the signature's, but one that
		// is MUTABLE writes back, so it is the same type
		auto require_accepts = [&]( ASTNodeStatementFunctionUser const &f ) {
			for( std::size_t n = 0; n < info.params.size( ) and n < f.params.size( );
			     ++n ) {
				auto const wanted = f.params[n]->checked_type;
				bool const is_mutable = f.params[n]->is_mutable;
				bool const widens =
				  not is_mutable and not info.is_mutable[n] and
				  ( implicitly_convertible( info.params[n], wanted ) or
				    views_as( info.params[n], wanted ) );
				fail_if(
				  is_mutable != info.is_mutable[n] or
				    ( wanted != info.params[n] and not widens ),
				  std::format( "A {} cannot hold {}, whose parameter {} is a {}{}",
				               type_name( ci.type ),
				               by_name ? named->first : "a " + type_name( from ),
				               n + 1,
				               type_name( f.params[n]->checked_type ),
				               f.params[n]->is_mutable ? " mutable" : "" ) );
			}
		};
		if( by_name and by_name->target ) {
			require_accepts( *by_name->target );
		}
		ensure_signed( source );
		auto const operators = std::count_if(
		  source.methods.begin( ), source.methods.end( ), []( auto const *f ) {
			  return f->name == "()";
		  } );
		for( auto const *f : source.methods ) {
			if( operators == 1 and f->name == "()" and not f->is_generic( ) and
			    f->params.size( ) == info.params.size( ) ) {
				require_accepts( *f );
			}
		}

		auto alternative_name = "$target" + std::to_string( number );
		auto alternative = at( daw::make_unique<ASTNodeStatementVar>(
		  at( daw::make_unique<ASTNodeIdentifier>( alternative_name ) ),
		  held ? at.type( held_type )
		       : daw::unique_ptr<ASTNodeExpressionTypeName>( ) ) );
		alternative->is_unit_alternative = not held;
		alternative->checked_type = held_type;
		auto *added = alternative.get( );
		const_cast<ASTNodeStatementClass *>( ci.decl )->append_variable(
		  std::move( alternative ) );
		auto const index = ci.alternatives.size( );
		ci.alternatives.push_back( added );
		prog.member_of[added] = &ci;
		if( held ) {
			ci.members.push_back( added );
		}
		return fv.targets
		  .emplace( from,
		            function_target{ index, result, held, impl::error_location } )
		  .first->second;
	}

	TypePtr checker::check_function_value( ASTNodeExpressionPtr &expr,
	                                       TypePtr to ) {
		auto const from = check_expr( *expr, to );
		if( not is_function_conversion( from, to ) ) {
			return from;
		}
		make_function_value( expr, to );
		return to;
	}

	void checker::make_function_value( ASTNodeExpressionPtr &expr, TypePtr to ) {
		auto const from = expr->checked_type;
		auto const here = impl::location_scope( expr->line, expr->file );
		auto &ci = *class_of( to );
		ensure_members( ci );
		auto const target = add_function_target( ci, from );
		auto const at = at_place{ expr->line, expr->file };
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		if( target.held ) {
			auto held = daw::vector<ASTNodeExpressionPtr>( );
			held.push_back( std::move( expr ) );
			args.push_back( at( daw::make_unique<ASTNodeExpressionFunctionCall>(
			  ci.alternatives[target.alternative]->checked_type->identifier,
			  std::move( held ) ) ) );
		}
		auto made = at( daw::make_unique<ASTNodeExpressionFunctionCall>(
		  ci.alternatives[target.alternative]->identifier->identifier_name,
		  std::move( args ) ) );
		made->constructed = at.type( to );
		made->variant_index = target.alternative;
		expr = std::move( made );
		(void)check_expr( *expr, to );
	}

	void checker::check_function_targets( ) {
		for( auto const &[t, fv] : function_values ) {
			if( not prog.classes.contains( t ) ) {
				continue;
			}
			for( auto const &[from, target] : fv.targets ) {
				auto const &source = *class_of( from );
				if( source.is_lambda ) {
					continue;
				}
				auto const here =
				  impl::location_scope( target.where.line, target.where.file );
				for( auto const *f : source.methods ) {
					fail_if( f->name == "()" and f->mutates_me,
					         std::format( "A {0} cannot hold a {1}, as OPERATOR () of "
					                      "{1} changes it, and calling a "
					                      "std.Function does not change it",
					                      type_name( t ),
					                      type_name( from ) ) );
				}
			}
		}
	}

	/// SWITCH self
	///   CASE F.__empty, F.__shape
	///     precondition_violation( )
	///   CASE F.$target0( $held )
	///     RETURN $function_value0( $held, $p0, ... )
	///   ...
	void checker::fill_function_values( ) {
		bool filled = true;
		while( filled ) {
			filled = false;
			for( auto &[t, fv] : function_values ) {
				if( fv.filled or not prog.classes.contains( t ) ) {
					continue;
				}
				fv.filled = true;
				filled = true;
				auto &ci = prog.classes.at( t );
				auto &f = *fv.call;
				auto const at = at_place{ f.line, f.file };
				auto const &info = signatures.at( fv.signature );
				auto choose =
				  at( daw::make_unique<ASTNodeStatementSwitch>( at.name( "self" ) ) );
				auto alternative = [&]( std::size_t n ) {
					auto result = at( daw::make_unique<ASTNodeExpressionTypeName>(
					  ci.alternatives[n]->identifier->identifier_name ) );
					result->outer = at.type( t );
					return at(
					  daw::make_unique<ASTNodeSwitchCaseValue>( std::move( result ) ) );
				};
				{
					auto values = daw::vector<ASTNodeSwitchCaseValuePtr>( );
					values.push_back( alternative( 0 ) );
					values.push_back( alternative( 1 ) );
					auto body = daw::make_unique<ASTNodeBlock>( );
					body->append( at( daw::make_unique<ASTNodeExpressionFunctionCall>(
					  "precondition_violation",
					  daw::vector<ASTNodeExpressionPtr>( ) ) ) );
					choose->cases.push_back( at( daw::make_unique<ASTNodeSwitchCase>(
					  std::move( values ), std::move( body ) ) ) );
				}
				for( auto const &[from, target] : fv.targets ) {
					auto values = daw::vector<ASTNodeSwitchCaseValuePtr>( );
					values.push_back( alternative( target.alternative ) );
					auto args = daw::vector<ASTNodeExpressionPtr>( );
					if( target.held ) {
						args.push_back( at.name( "$held" ) );
					}
					for( std::size_t n = 0; n < info.params.size( ); ++n ) {
						args.push_back( at.name( parameter_name( n ) ) );
					}
					auto call = at( daw::make_unique<ASTNodeExpressionFunctionCall>(
					  target.adapter->name, std::move( args ) ) );
					auto body = daw::make_unique<ASTNodeBlock>( );
					if( info.result ) {
						body->append( at(
						  daw::make_unique<ASTNodeStatementReturn>( std::move( call ) ) ) );
					} else {
						body->append( std::move( call ) );
					}
					auto one = at( daw::make_unique<ASTNodeSwitchCase>(
					  std::move( values ), std::move( body ) ) );
					if( target.held ) {
						one->binding_name = "$held";
					}
					choose->cases.push_back( std::move( one ) );
				}
				f.body->append( std::move( choose ) );
				f.end_unreachable = true;
				unfilled_functions.erase( &f );
				auto const here = impl::location_scope( f.line, f.file );
				ensure_checked( f );
			}
		}
	}
} // namespace daw::basically::check::detail
