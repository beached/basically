// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//
// The copies of nodes that a pack expands, see pack_expansion.h

#include "daw/basically/ast/pack_expansion.h"
#include "daw/basically/ast/ast_node.h"
#include "daw/basically/ast/ast_node_block.h"
#include "daw/basically/ast/ast_node_expression_function_call.h"
#include "daw/basically/ast/ast_node_expression_operator_call.h"
#include "daw/basically/ast/ast_node_expression_operator_builtin_assignment.h"
#include "daw/basically/ast/ast_node_expression_pack_expand.h"
#include "daw/basically/ast/ast_node_expression_pack_forward.h"
#include "daw/basically/ast/ast_node_expression_postfix.h"
#include "daw/basically/ast/ast_node_expression_type_ops.h"
#include "daw/basically/ast/ast_node_expression_typeid.h"
#include "daw/basically/ast/ast_node_expression_value_bool.h"
#include "daw/basically/ast/ast_node_expression_value_integer.h"
#include "daw/basically/ast/ast_node_expression_value_string.h"
#include "daw/basically/ast/ast_node_identifier.h"
#include "daw/basically/ast/ast_node_statement_break.h"
#include "daw/basically/ast/ast_node_statement_continue.h"
#include "daw/basically/ast/ast_node_statement_enum.h"
#include "daw/basically/ast/ast_node_statement_if_else_endif.h"
#include "daw/basically/ast/ast_node_statement_loop_for_each.h"
#include "daw/basically/ast/ast_node_statement_loop_loop_endloop.h"
#include "daw/basically/ast/ast_node_statement_var.h"
#include "daw/basically/ast/ast_node_statement_when.h"

#include <cstdint>
#include <utility>

namespace daw::basically::ast {
	namespace {
		/// Whether a BREAK or CONTINUE is directly in a FOREACH body copied for
		/// the pack, rather than in a loop of its own there
		[[nodiscard]] bool in_unrolled_body( ) {
			auto const *x = current_expansion;
			return x and x->unrolled > 0 and x->loops == 0;
		}

		[[nodiscard]] ASTNodeBlockPtr block_of( ASTNodePtr node ) {
			auto result = daw::make_unique<ASTNodeBlock>( );
			result->append( std::move( node ) );
			return result;
		}

		/// A loop whose body runs once: its step block leaves it, and CONTINUE
		/// goes to the step block
		[[nodiscard]] ASTNodePtr once( ASTNodeBlockPtr body ) {
			return daw::make_unique<ASTNodeStatementLoopLoopEndLoop>(
			  std::move( body ),
			  block_of( daw::make_unique<ASTNodeStatementBreak>( ) ) );
		}

		/// The arguments of a call, with ...pack replaced by the pack's arguments
		/// and ...expression by a copy of the expression for each, in order
		[[nodiscard]] daw::vector<ASTNodeExpressionPtr>
		clone_arguments( daw::vector<ASTNodeExpressionPtr> const &params ) {
			auto result = daw::vector<ASTNodeExpressionPtr>( );
			auto *x = current_expansion;
			for( auto const &p : params ) {
				auto const *expand =
				  dynamic_cast<ASTNodeExpressionPackExpand const *>( p.get( ) );
				if( expand and x and not x->pack.empty( ) ) {
					// The arguments are values in the function, as in a FOREACH
					x->has_foreach = true;
					auto saved_variable = std::exchange( x->variable, x->pack );
					auto saved_element = std::move( x->element );
					for( std::size_t n = 0; n < x->count; ++n ) {
						x->element = pack_element( x->pack, n );
						auto const uses = x->element_uses;
						result.push_back( clone_node( expand->expression ) );
						if( x->element_uses == uses ) {
							impl::do_error( std::format(
							  "An argument ...expression has to use the pack {}", x->pack ) );
						}
					}
					x->variable = std::move( saved_variable );
					x->element = std::move( saved_element );
					continue;
				}
				auto const *forward =
				  dynamic_cast<ASTNodeExpressionPackForward const *>( p.get( ) );
				if( forward and x and forward->pack == x->pack ) {
					for( std::size_t n = 0; n < x->count; ++n ) {
						if( n < x->literals.size( ) and x->literals[n] ) {
							// A literal stays one
							auto copy = x->literals[n]->clone( );
							auto *e = dynamic_cast<ASTNodeExpression *>( copy.get( ) );
							(void)copy.release( );
							result.push_back( ASTNodeExpressionPtr( e ) );
						} else {
							result.push_back( daw::make_unique<ASTNodeIdentifier>(
							  pack_element( x->pack, n ) ) );
						}
						result.back( )->line = p->line;
						result.back( )->file = p->file;
					}
					continue;
				}
				result.push_back( clone_node( p ) );
			}
			return result;
		}

		/// Copies a loop's parts, counting it as a loop inside a FOREACH body
		/// copied for a pack
		template<typename F>
		[[nodiscard]] auto as_loop( F copy ) {
			auto *x = current_expansion;
			if( x ) {
				++x->loops;
			}
			auto result = copy( );
			if( x ) {
				--x->loops;
			}
			return result;
		}
		/// Copies a FOREACH body count times, in order, each copy its own block.
		/// set_copy prepares copy n.  BREAK and CONTINUE directly in the body
		/// work as in a loop
		template<typename SetCopy>
		[[nodiscard]] daw::unique_ptr<ASTNode>
		unroll( pack_expansion &x, std::string const &variable, ASTNode const &body,
		        std::size_t count, SetCopy set_copy ) {
			auto copies = std::vector<ASTNodeBlockPtr>( );
			auto saved = std::make_pair( std::exchange( x.variable, variable ),
			                             std::exchange( x.element, std::string( ) ) );
			auto const saved_loops = std::exchange( x.loops, 0U );
			auto const saved_break = std::exchange( x.has_break, false );
			auto const saved_continue = std::exchange( x.has_continue, false );
			auto saved_broken = std::exchange(
			  x.broken,
			  std::format(
			    "{}.broken.{}", x.pack.empty( ) ? "members" : x.pack, x.flags++ ) );
			++x.unrolled;
			for( std::size_t n = 0; n < count; ++n ) {
				set_copy( n );
				auto copy = body.clone( );
				auto *block = dynamic_cast<ASTNodeBlock *>( copy.get( ) );
				if( not block ) {
					impl::do_error( "Unexpected loop body" );
				}
				(void)copy.release( );
				copies.push_back( ASTNodeBlockPtr( block ) );
			}
			--x.unrolled;
			auto const has_break = x.has_break;
			auto const has_continue = x.has_continue;
			auto broken = std::move( x.broken );
			x.loops = saved_loops;
			x.variable = std::move( saved.first );
			x.element = std::move( saved.second );
			x.has_break = saved_break;
			x.has_continue = saved_continue;
			x.broken = std::move( saved_broken );
			auto result = daw::make_unique<ASTNodeBlock>( );
			if( not has_break and not has_continue ) {
				for( auto &copy : copies ) {
					result->append( std::move( copy ) );
				}
				return result;
			}
			// Each copy runs in a loop of its own, which CONTINUE leaves.  A BREAK
			// also sets broken, which then leaves the loop around them all
			auto inner = daw::make_unique<ASTNodeBlock>( );
			for( auto &copy : copies ) {
				inner->append( once( std::move( copy ) ) );
				if( has_break ) {
					inner->append( daw::make_unique<ASTNodeStatementIfElseEndIf>(
					  daw::make_unique<ASTNodeIdentifier>( broken ),
					  block_of( daw::make_unique<ASTNodeStatementBreak>( ) ) ) );
				}
			}
			if( not has_break ) {
				return inner;
			}
			result->append( daw::make_unique<ASTNodeStatementVar>(
			  daw::make_unique<ASTNodeIdentifier>( broken ),
			  ASTNodeExpressionPtr(
			    daw::make_unique<ASTNodeExpressionValueBoolean>( false ) ) ) );
			result->append( once( std::move( inner ) ) );
			return result;
		}

		/// In a copy of a FOREACH body for a member, the member its variable
		/// stands for when e is that variable
		[[nodiscard]] reflected_member const *
		member_of( ASTNodeExpression const *e ) {
			auto const *x = current_expansion;
			auto const *id = dynamic_cast<ASTNodeIdentifier const *>( e );
			if( not x or not x->members or not x->member or not id or
			    id->identifier_name != x->variable ) {
				return nullptr;
			}
			return x->member;
		}

		[[nodiscard]] ASTNodeExpressionPtr text_literal( std::string const &text ) {
			return daw::make_unique<ASTNodeExpressionValueString>( text );
		}
	} // namespace

	daw::unique_ptr<ASTNode> ASTNodeStatementBreak::clone( ) const {
		if( in_unrolled_body( ) ) {
			// Leaves the copy of the body, and sets the variable that skips the
			// copies after it
			auto *x = current_expansion;
			x->has_break = true;
			auto result = daw::make_unique<ASTNodeBlock>( );
			result->append(
			  daw::make_unique<ASTNodeExpressionOperatorBuiltinAssignment>(
			    daw::make_unique<ASTNodeIdentifier>( x->broken ),
			    daw::make_unique<ASTNodeExpressionValueBoolean>( true ) ) );
			result->append( daw::make_unique<ASTNodeStatementBreak>( ) );
			return result;
		}
		return daw::make_unique<ASTNodeStatementBreak>( );
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementContinue::clone( ) const {
		if( in_unrolled_body( ) ) {
			// Leaves the copy of the body, so the next copy runs
			current_expansion->has_continue = true;
		}
		return daw::make_unique<ASTNodeStatementContinue>( );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionFunctionCall::clone( ) const {
		if( object_call ) {
			// Checking moved the arguments to it
			return object_call->clone( );
		}
		if( collecting_names ) {
			collecting_names->used.push_back( identifier );
		}
		auto result = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  renamed_type( identifier ), clone_arguments( params ) );
		result->type_args = clone_type_arguments( type_args );
		result->constructed = clone_node( constructed );
		result->variant_index = variant_index;
		result->variant_owner = variant_owner;
		result->condition_text = condition_text;
		return result;
	}

	daw::unique_ptr<ASTNode> ASTNodeIdentifier::clone( ) const {
		if( collecting_names ) {
			collecting_names->used.push_back( identifier_name );
		}
		if( auto const *x = current_expansion; x and x->annotations ) {
			if( identifier_name == x->variable and x->annotation ) {
				return x->annotation->clone( );
			}
			return daw::make_unique<ASTNodeIdentifier>( identifier_name );
		}
		if( auto const *x = current_expansion; x and x->members ) {
			if( identifier_name == x->variable and x->member ) {
				auto const &v = identifier_name;
				if( x->kind == member_loop_kind::functions ) {
					impl::do_error(
					  std::format( "{0} stands for each member function of a foreach "
						             "over std.refl.member_functions, "
					               "so it can only be used as {0}.name or in "
					               "std.refl.annotations/has_annotation/annotation",
					               v ) );
				}
				if( x->kind == member_loop_kind::signatures ) {
					impl::do_error(
					  std::format( "{0} stands for each function of a foreach over "
						             "std.refl.constructors or "
					               "std.refl.overloads, so it can only be used as "
					               "{0}.name, {0}.index or in a std.refl query "
					               "about a function, such as std.refl.parameters( {0} )",
					               v ) );
				}
				if( x->kind == member_loop_kind::parameters ) {
					impl::do_error(
					  std::format( "{0} stands for each parameter of a foreach over "
						             "std.refl.parameters, so it can only be "
					               "used as {0}.name, {0}.index or in a std.refl query "
					               "about a parameter, such as "
					               "std.refl.typeof( {0} )",
					               v ) );
				}
				if( x->kind == member_loop_kind::enumerators ) {
					impl::do_error(
					  std::format( "{0} stands for each enumerator of a foreach over "
						             "std.refl.enumerators, "
					               "so it can only be used as {0}.name, {0}.value or in "
					               "std.refl.annotations/has_annotation/annotation",
					               v ) );
				}
				impl::do_error( std::format(
				  "{0} stands for each member variable of a foreach over "
				  "std.refl.members, "
				  "so it can only be used as {0}.name, std.refl.member( value, {0} ), "
				  "std.refl.typeof( {0} ), std.refl.typename( {0} ), or in "
				  "std.refl.annotations/has_annotation/annotation",
				  v ) );
			}
			return daw::make_unique<ASTNodeIdentifier>( identifier_name );
		}
		if( auto const *x = current_expansion; x ) {
			// In a FOREACH body copied for the pack, its variable is the argument
			if( not x->variable.empty( ) and identifier_name == x->variable ) {
				++current_expansion->element_uses;
				return daw::make_unique<ASTNodeIdentifier>( x->element );
			}
			if( identifier_name == x->pack ) {
				impl::do_error(
				  std::format( "The pack {} can only be used by foreach, size( ) and "
					             "passing it on as ...{}",
				               x->pack,
				               x->pack ) );
			}
		}
		return daw::make_unique<ASTNodeIdentifier>(
		  renamed_type( identifier_name ) );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionCall::clone( ) const {
		if( object_call ) {
			// Checking moved the callee and the arguments to it
			return object_call->clone( );
		}
		// std.refl.member( value, f )( args ), for a function f from
		// std.refl.member_functions, calls that function of value
		if( auto const *r =
		      dynamic_cast<ASTNodeExpressionReflection const *>( callee.get( ) );
		    r and r->query == "member" and r->params.size( ) == 2 ) {
			if( auto const *f = member_of( r->params[1].get( ) );
			    f and current_expansion->kind == member_loop_kind::functions ) {
				return daw::make_unique<ASTNodeExpressionMethodCall>(
				  clone_node( r->params[0] ), f->name, clone_arguments( params ) );
			}
		}
		return daw::make_unique<ASTNodeExpressionCall>( clone_node( callee ),
		                                                clone_arguments( params ) );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionMethodCall::clone( ) const {
		if( object_call ) {
			return object_call->clone( );
		}
		if( auto const *x = current_expansion;
		    x and method == "size" and params.empty( ) ) {
			// The pack's size( ) is the number of its arguments
			if( auto const *id =
			      dynamic_cast<ASTNodeIdentifier const *>( object.get( ) );
			    id and id->identifier_name == x->pack ) {
				return daw::make_unique<ASTNodeExpressionValueInt64>(
				  static_cast<std::int64_t>( x->count ) );
			}
		}
		auto result = daw::make_unique<ASTNodeExpressionMethodCall>(
		  clone_node( object ), method, clone_arguments( params ) );
		result->type_args = clone_type_arguments( type_args );
		return result;
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementLoopLoopEndLoop::clone( ) const {
		return as_loop( [&] {
			return daw::make_unique<ASTNodeStatementLoopLoopEndLoop>(
			  clone_node( loop_body ), clone_node( step_body ) );
		} );
	}

	daw::unique_ptr<ASTNode> ASTNodeStatementLoopForEach::clone( ) const {
		if( collecting_names ) {
			collecting_names->declared.insert( element );
		}
		auto *x = current_expansion;
		auto const *id = dynamic_cast<ASTNodeIdentifier const *>( group.get( ) );
		if( not x or not id or id->identifier_name != x->pack ) {
			return as_loop( [&] {
				auto result = daw::make_unique<ASTNodeStatementLoopForEach>(
				  element, clone_node( group ), clone_node( loop_body ) );
				result->is_readonly = is_readonly;
				return result;
			} );
		}
		x->has_foreach = true;
		return unroll( *x, element, *loop_body, x->count, [x]( std::size_t n ) {
			x->element = pack_element( x->pack, n );
		} );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionMemberAccess::clone( ) const {
		if( auto const *m = member_of( object.get( ) ); m ) {
			if( current_expansion->kind == member_loop_kind::enumerators and
			    member == "value" ) {
				return daw::make_unique<ASTNodeExpressionValueEnum>( m->enum_name,
				                                                     m->enum_index );
			}
			if( member == "index" ) {
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( daw::make_unique<ASTNodeExpressionValueInt64>(
				  static_cast<std::int64_t>( m->index ) ) );
				return daw::make_unique<ASTNodeExpressionReflection>(
				  "index", std::move( args ) );
			}
			if( member != "name" ) {
				if( current_expansion->kind == member_loop_kind::enumerators ) {
					impl::do_error( std::format(
					  "An enumerator that a foreach over std.refl.enumerators "
					  "stands for has only .name, .value and .index, not .{}",
					  member ) );
				}
				if( current_expansion->kind == member_loop_kind::alternatives ) {
					impl::do_error( std::format(
					  "An alternative that a foreach over std.refl.alternatives "
					  "stands for has only .name and .index, not .{}",
					  member ) );
				}
				if( current_expansion->kind == member_loop_kind::signatures or
				    current_expansion->kind == member_loop_kind::parameters ) {
					impl::do_error( std::format(
					  "A {} that a foreach stands for has only .name and .index, not .{}",
					  current_expansion->kind == member_loop_kind::signatures
					    ? "function"
					    : "parameter",
					  member ) );
				}
				impl::do_error(
				  std::format( "A member that a foreach over std.refl.members or "
					             "std.refl.member_functions stands for has only .name "
				               "and .index, not .{}",
				               member ) );
			}
			// A query whose answer is the name, so that an IF on it is decided by
			// types, and the branch not taken is not checked
			auto args = daw::vector<ASTNodeExpressionPtr>( );
			args.push_back( text_literal( m->name ) );
			return daw::make_unique<ASTNodeExpressionReflection>( "name",
			                                                      std::move( args ) );
		}
		auto result = daw::make_unique<ASTNodeExpressionMemberAccess>(
		  clone_node( object ), member );
		result->allow_private = allow_private;
		result->named_by_line = named_by_line;
		result->variant_index = variant_index;
		result->is_variant_payload = is_variant_payload;
		result->variant_owner = variant_owner;
		return result;
	}

	namespace {
		/// A std.refl query whose answer is already known
		[[nodiscard]] daw::unique_ptr<ASTNode>
		known_answer( std::string const &query, ASTNodeExpressionPtr answer ) {
			auto args = daw::vector<ASTNodeExpressionPtr>( );
			args.push_back( std::move( answer ) );
			return daw::make_unique<ASTNodeExpressionReflection>( query,
			                                                      std::move( args ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> known_flag( bool value ) {
			return known_answer(
			  "flag", daw::make_unique<ASTNodeExpressionValueBoolean>( value ) );
		}

		/// The answer of a query about an item that stands for a function or a
		/// parameter, or null when it is not one
		[[nodiscard]] daw::unique_ptr<ASTNode>
		signature_query( std::string const &query, reflected_member const &m ) {
			auto const kind = current_expansion->kind;
			if( query == "is_member_line" ) {
				if( not m.item_kind ) {
					impl::do_error(
					  "std.refl.is_member_line requires an item from a foreach over "
					  "std.refl.block_items" );
				}
				return known_flag( m.item_kind == member_loop_kind::variables );
			}
			auto const needs = [&]( member_loop_kind wanted, std::string_view what ) {
				if( kind != wanted ) {
					impl::do_error(
					  std::format( "std.refl.{} requires {}", query, what ) );
				}
			};
			auto const need_function = [&] {
				needs( member_loop_kind::signatures,
				       "a function from a foreach over std.refl.constructors or "
				       "std.refl.overloads" );
			};
			auto const need_parameter = [&] {
				needs( member_loop_kind::parameters,
				       "a parameter from a foreach over std.refl.parameters" );
			};
			// These give a type or a list, so they keep the function they are about
			if( query == "parameters" or query == "result_type" or
			    query == "has_result" or query == "overloads" ) {
				if( query == "overloads" ) {
					needs( member_loop_kind::functions,
					       "an item from a foreach over std.refl.member_functions" );
				} else {
					need_function( );
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( text_literal( m.name ) );
				auto result = daw::make_unique<ASTNodeExpressionReflection>(
				  query, std::move( args ) );
				result->target = m.target;
				return result;
			}
			if( query == "parameter_count" ) {
				need_function( );
				return known_answer(
				  "index",
				  daw::make_unique<ASTNodeExpressionValueInt64>(
				    static_cast<std::int64_t>(
				      m.target.func_decls.front( )->params.size( ) ) ) );
			}
			if( query == "is_mutable" ) {
				need_parameter( );
				return known_flag( m.is_mutable );
			}
			if( query == "has_default" ) {
				need_parameter( );
				return known_flag( m.has_default );
			}
			if( query == "has_type" ) {
				need_parameter( );
				return known_flag( m.has_type );
			}
			if( query == "is_readonly" and kind == member_loop_kind::parameters ) {
				return known_flag( m.is_readonly );
			}
			if( query == "is_private" and kind == member_loop_kind::signatures ) {
				return known_flag( m.target.func_decls.front( )->access ==
				                   Access::Private );
			}
			return nullptr;
		}
	} // namespace

	namespace {
		/// The answer of a WHEN condition that is std.refl.is_member_line( item )
		/// or NOT of it, in the copy being made for item
		[[nodiscard]] std::optional<bool>
		member_line_condition( ASTNodeExpression const *e ) {
			if( auto const *b =
			      dynamic_cast<ASTNodeExpressionBracketed const *>( e ) ) {
				return member_line_condition( b->expression.get( ) );
			}
			if( auto const *op =
			      dynamic_cast<ASTNodeExpressionOperatorCall const *>( e );
			    op and not op->left and op->identifier == "not" ) {
				auto const value = member_line_condition( op->right.get( ) );
				return value ? std::optional<bool>( not *value ) : std::nullopt;
			}
			auto const *r = dynamic_cast<ASTNodeExpressionReflection const *>( e );
			if( not r or r->query != "is_member_line" or r->params.size( ) != 1 ) {
				return std::nullopt;
			}
			auto const *item = member_of( r->params[0].get( ) );
			if( not item or not item->item_kind ) {
				return std::nullopt;
			}
			return item->item_kind == member_loop_kind::variables;
		}
	} // namespace

	daw::unique_ptr<ASTNode> ASTNodeStatementWhen::clone( ) const {
		// The body of a FOREACH over std.refl.block_items is copied for member
		// lines and for functions, so what is only for the other is not copied
		if( auto const known = member_line_condition( condition.get( ) ); known ) {
			auto taken = clone_node( *known ? true_block : false_block );
			return daw::make_unique<ASTNodeStatementWhen>(
			  daw::make_unique<ASTNodeExpressionValueBoolean>( true ),
			  taken ? std::move( taken ) : daw::make_unique<ASTNodeBlock>( ),
			  ASTNodeBlockPtr( ) );
		}
		return daw::make_unique<ASTNodeStatementWhen>( clone_node( condition ),
		                                               clone_node( true_block ),
		                                               clone_node( false_block ) );
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionReflection::clone( ) const {
		if( not target.bound and params.size( ) == 1 ) {
			if( auto const *item = member_of( params[0].get( ) ); item ) {
				if( auto result = signature_query( query, *item ); result ) {
					return result;
				}
			}
		}
		if( collecting_names and query == "value" ) {
			// It has no value, so what uses it cannot be worked out while compiling
			collecting_names->used.push_back( "std.refl.value" );
		}
		if( ( query == "annotations" or query == "has_annotation" or
		      query == "annotation" or query == "is_readonly" or
		      query == "is_private" ) and
		    not target.bound and not params.empty( ) ) {
			if( auto const *m = member_of( params[0].get( ) ); m ) {
				if( ( query == "is_readonly" or query == "is_private" ) and
				    current_expansion->kind != member_loop_kind::variables ) {
					impl::do_error( std::format(
					  "std.refl.{} on a reflected item requires a member variable from "
					  "std.refl.members or std.refl.all_members",
					  query ) );
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( text_literal( m->name ) );
				for( std::size_t n = 1; n < params.size( ); ++n ) {
					args.push_back( clone_node( params[n] ) );
				}
				auto result = daw::make_unique<ASTNodeExpressionReflection>(
				  query, std::move( args ) );
				result->target = m->target;
				return result;
			}
		}
		auto const *m =
		  params.empty( ) ? nullptr : member_of( params.back( ).get( ) );
		if( query == "has_payload" and not params.empty( ) ) {
			if( auto const *alt = member_of( params[0].get( ) ); alt ) {
				if( current_expansion->kind != member_loop_kind::alternatives ) {
					impl::do_error(
					  "std.refl.has_payload requires an alternative from a foreach over "
					  "std.refl.alternatives" );
				}
				auto args = daw::vector<ASTNodeExpressionPtr>( );
				args.push_back( daw::make_unique<ASTNodeExpressionValueBoolean>(
				  not alt->is_unit_alternative ) );
				return daw::make_unique<ASTNodeExpressionReflection>(
				  "has_payload", std::move( args ) );
			}
		}
		if( query == "is_alternative" and params.size( ) == 2 ) {
			if( auto const *alt = member_of( params[1].get( ) ); alt ) {
				if( current_expansion->kind != member_loop_kind::alternatives ) {
					impl::do_error(
					  "std.refl.is_alternative requires an alternative from a foreach "
					  "over std.refl.alternatives" );
				}
				auto is_node = daw::make_unique<ASTNodeExpressionIsType>(
				  clone_node( params[0] ),
				  daw::make_unique<ASTNodeExpressionTypeName>( alt->enum_name + "." +
				                                               alt->name ) );
				is_node->variant_index = alt->index;
				return is_node;
			}
		}
		if( query == "payload" and params.size( ) == 2 ) {
			if( auto const *alt = member_of( params[1].get( ) ); alt ) {
				if( current_expansion->kind != member_loop_kind::alternatives ) {
					impl::do_error(
					  "std.refl.payload requires an alternative from a foreach over "
					  "std.refl.alternatives" );
				}
				auto access = daw::make_unique<ASTNodeExpressionMemberAccess>(
				  clone_node( params[0] ), alt->name );
				access->is_variant_payload = true;
				access->variant_index = alt->index;
				access->variant_owner = alt->enum_name;
				return access;
			}
		}
		if( query == "make_alternative" and params.size( ) >= 2 ) {
			if( auto const *alt = member_of( params[1].get( ) ); alt ) {
				if( current_expansion->kind != member_loop_kind::alternatives ) {
					impl::do_error(
					  "std.refl.make_alternative requires an alternative from a foreach "
					  "over std.refl.alternatives" );
				}
				auto call_args = daw::vector<ASTNodeExpressionPtr>( );
				if( params.size( ) == 3 ) {
					call_args.push_back( clone_node( params[2] ) );
				}
				auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
				  alt->name, std::move( call_args ) );
				call->constructed = daw::unique_ptr<ASTNodeExpressionTypeName>(
				  static_cast<ASTNodeExpressionTypeName *>(
				    params[0]->clone( ).release( ) ) );
				call->variant_index = alt->index;
				call->variant_owner = alt->enum_name;
				return call;
			}
		}
		if( m and query == "member" ) {
			if( current_expansion->kind != member_loop_kind::variables ) {
				impl::do_error(
				  "std.refl.member gives a member variable of a foreach over "
				  "std.refl.members or std.refl.all_members, or a function from "
				  "std.refl.member_functions that is called" );
			}
			auto access = daw::make_unique<ASTNodeExpressionMemberAccess>(
			  clone_node( params[0] ), m->name );
			access->allow_private = m->allow_private;
			if( m->target.var_decl ) {
				access->named_by_line = m->target.var_decl->refers_to;
			}
			return access;
		}
		if( m and query == "typename" and
		    ( current_expansion->kind == member_loop_kind::variables or
		      current_expansion->kind == member_loop_kind::alternatives or
		      current_expansion->kind == member_loop_kind::parameters ) ) {
			// The name of the member's, parameter's or alternative's payload type
			auto args = daw::vector<ASTNodeExpressionPtr>( );
			// A generic parameter has none, which is an error only where it is used
			auto type =
			  m->has_type
			    ? daw::make_unique<ASTNodeExpressionTypeName>( m->type, m->rank )
			    : daw::make_unique<ASTNodeExpressionTypeName>(
			        std::format( "the type of {}, which is generic", m->name ), 0U );
			type->extents = m->extents;
			type->known = m->known_type;
			args.push_back( std::move( type ) );
			return daw::make_unique<ASTNodeExpressionReflection>( query,
			                                                      std::move( args ) );
		}
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		for( auto const &p : params ) {
			args.push_back( clone_node( p ) );
		}
		auto result =
		  daw::make_unique<ASTNodeExpressionReflection>( query, std::move( args ) );
		result->target = target;
		return result;
	}

	daw::unique_ptr<ASTNode> ASTNodeExpressionTypeName::clone( ) const {
		auto const *r =
		  dynamic_cast<ASTNodeExpressionReflection const *>( computed.get( ) );
		if( auto const *m = r and r->query == "typeof"
		                      ? member_of( r->params[0].get( ) )
		                      : nullptr;
		    m and ( current_expansion->kind == member_loop_kind::variables or
		            current_expansion->kind == member_loop_kind::alternatives or
		            current_expansion->kind == member_loop_kind::parameters ) ) {
			if( not m->has_type ) {
				// No type has this name, so it is an error only where it is used
				return daw::make_unique<ASTNodeExpressionTypeName>(
				  std::format( "the type of {}, which is generic", m->name ), 0U );
			}
			if( current_expansion->kind == member_loop_kind::alternatives and
			    m->is_unit_alternative ) {
				// No type has this name, so it is an error only where it is used
				return daw::make_unique<ASTNodeExpressionTypeName>(
				  std::format( "the payload of {}, which has none", m->name ), 0U );
			}
			// std.refl.typeof( m ) is the member's or alternative's payload type
			auto type =
			  daw::make_unique<ASTNodeExpressionTypeName>( m->type, m->rank );
			type->extents = m->extents;
			type->known = m->known_type;
			if( rank == 0 and extent_exprs.empty( ) ) {
				return type;
			}
			// std.refl.typeof( m )[], an array of them
			auto result = daw::make_unique<ASTNodeExpressionTypeName>( "", rank );
			result->element = std::move( type );
			for( auto const &e : extent_exprs ) {
				result->extent_exprs.push_back( clone_node( e ) );
			}
			return result;
		}
		auto result = daw::make_unique<ASTNodeExpressionTypeName>(
		  renamed_type( identifier ), rank );
		result->known = known;
		result->computed = clone_node( computed );
		result->element = clone_node( element );
		result->outer = clone_node( outer );
		result->value = clone_node( value );
		result->is_signature = is_signature;
		for( auto const &t : signature_params ) {
			result->signature_params.push_back( clone_node( t ) );
		}
		result->signature_mutable = signature_mutable;
		result->signature_result = clone_node( signature_result );
		for( auto const &t : type_args ) {
			result->type_args.push_back( clone_node( t ) );
		}
		for( auto const &e : extent_exprs ) {
			result->extent_exprs.push_back( clone_node( e ) );
		}
		result->extents = extents;
		return result;
	}

	daw::unique_ptr<ASTNodeBlock>
	unroll_members( ASTNodeStatementLoopForEach const &loop,
	                std::vector<reflected_member> const &list,
	                member_loop_kind kind ) {
		auto x = pack_expansion{ };
		x.members = true;
		x.kind = kind;
		auto *saved = std::exchange( current_expansion, &x );
		struct restore {
			pack_expansion *saved;
			~restore( ) {
				current_expansion = saved;
			}
		} const restore_it{ saved };
		auto result = unroll(
		  x, loop.element, *loop.loop_body, list.size( ), [&]( std::size_t n ) {
			  x.member = &list[n];
			  x.kind = list[n].item_kind.value_or( kind );
		  } );
		auto *block = dynamic_cast<ASTNodeBlock *>( result.get( ) );
		(void)result.release( );
		return daw::unique_ptr<ASTNodeBlock>( block );
	}

	daw::unique_ptr<ASTNodeBlock>
	unroll_annotations( ASTNodeStatementLoopForEach const &loop,
	                    std::vector<ASTNodeExpression const *> const &values ) {
		auto x = pack_expansion{ };
		x.annotations = true;
		auto *saved = std::exchange( current_expansion, &x );
		struct restore {
			pack_expansion *saved;
			~restore( ) {
				current_expansion = saved;
			}
		} const restore_it{ saved };
		auto result = unroll(
		  x, loop.element, *loop.loop_body, values.size( ), [&]( std::size_t n ) {
			  x.annotation = values[n];
		  } );
		auto *block = dynamic_cast<ASTNodeBlock *>( result.get( ) );
		(void)result.release( );
		return daw::unique_ptr<ASTNodeBlock>( block );
	}

	llvm::Value *ASTNodeExpressionPackExpand::generate_code(
	  compile::generate_code_state & ) const {
		// The checking pass does not allow one that copying did not replace
		impl::do_error( "...expression was not replaced" );
	}

	llvm::Value *ASTNodeExpressionPackForward::generate_code(
	  compile::generate_code_state & ) const {
		// The checking pass does not allow one that copying did not replace
		impl::do_error( "...pack was not replaced" );
	}
} // namespace daw::basically::ast
