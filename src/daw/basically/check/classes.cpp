// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

#include "daw/basically/ast/payload_binding.h"

namespace daw::basically::check::detail {
	// ************************************************************
	// Errors
	// ************************************************************
	void checker::fail( std::string const &message ) const {
		if( ctx ) {
			impl::do_error( std::format( "{}: {}{}",
			                             context_label( *ctx->function ),
			                             message,
			                             made_at_label( ctx->function->owner ) ) );
		}
		// The prelude's own classes, such as __Maybe, mean nothing to a program
		if( outer_class and outer_class->generic and
		    not message.starts_with( "In class" ) and
		    not outer_class->name.starts_with( "__" ) ) {
			impl::do_error(
			  std::format( "In class {}: {}", outer_class->name, message ) );
		}
		impl::do_error( message );
	}
	bool checker::is_operator( ASTNodeStatementFunctionUser const &f ) const {
		if( auto const it = callables_by_name.find( f.name );
		    it != callables_by_name.end( ) ) {
			for( auto const &c : it->second ) {
				if( c.function == &f ) {
					return c.is_operator;
				}
			}
		}
		return false;
	}
	std::string checker::type_name( TypePtr t ) {
		return t ? t->display_name( ) : std::string( "no value" );
	}
	/// A function's name for messages: Class.Name for a member function
	std::string checker::function_label( ASTNodeStatementFunctionUser const &f ) {
		return f.owner ? f.owner->name + "." + f.name : f.name;
	}
	/// Where a message comes from: In FUNCTION Name, or In OPERATOR Name
	std::string
	checker::context_label( ASTNodeStatementFunctionUser const &f ) const {
		if( f.owner and f.owner->name.starts_with( "lambda at " ) ) {
			return std::format( "In the {}", f.owner->name );
		}
		constexpr auto value_prefix = std::string_view( "function " );
		if( f.owner and f.owner->name.starts_with( value_prefix ) ) {
			// The OPERATOR () of a FUNCTION's name used as a value
			return std::format( "In {}, used as a value",
			                    f.owner->name.substr( value_prefix.size( ) ) );
		}
		bool const op =
		  is_operator( f ) or
		  ( f.owner and ( f.name == "()" or f.name == "[]" or f.name == "[]=" ) );
		return std::format( "In {} {}{}",
		                    op ? "operator" : "function",
		                    function_label( f ),
		                    bindings_label( f ).empty( )
		                      ? std::string( )
		                      : " with " + bindings_label( f ) );
	}
	/// The types a copy of a function was made for, e.g. T = Int32
	std::string checker::bindings_label( ASTNodeStatementFunctionUser const &f ) {
		auto result = std::string( );
		// The class's own are in its name
		auto const of_class = f.owner ? f.owner->type_bindings.size( ) : 0U;
		for( std::size_t n = of_class; n < f.type_bindings.size( ); ++n ) {
			auto const &[name, t] = f.type_bindings[n];
			result += std::format(
			  "{}{} = {}", result.empty( ) ? "" : ", ", name, type_name( t ) );
		}
		return result;
	}
	class_info *checker::class_of( TypePtr t ) {
		if( not t or t->rank != 0 or t->number or not t->extents.empty( ) ) {
			return nullptr;
		}
		if( auto it = class_by_type.find( t ); it != class_by_type.end( ) ) {
			ensure_signed( *it->second );
			return it->second;
		}
		return nullptr;
	}
	void checker::use_instance( std::size_t n ) {
		if( attempts > 0 ) {
			asked_instances.push_back( n );
		} else {
			class_instances[n].used = true;
		}
	}
	/// The class whose name a class's CONSTs start with
	std::string const &checker::constants_of( ASTNodeStatementClass const &c ) {
		// Each copy of a CUSTOMIZABLE CLASS has its own
		return c.generic and not c.generic->is_customizable ? c.generic->name
		                                                    : c.name;
	}
	/// For an error in a copy of a generic class, where it was first used
	std::string checker::made_at_label( ASTNodeStatementClass const *c ) const {
		if( not c or not c->generic ) {
			return { };
		}
		auto const it = class_instance_of.find( c->name );
		if( it == class_instance_of.end( ) or
		    class_instances[it->second].where.in_prelude( ) ) {
			return { };
		}
		auto const &where = class_instances[it->second].where;
		return std::format( ".  {} is first used at {}",
		                    c->name,
		                    line_name( where.line, where.file ) );
	}
	bool checker::is_number_param( std::vector<std::string> const &numbers,
	                               std::string const &name ) {
		return std::find( numbers.begin( ), numbers.end( ), name ) !=
		       numbers.end( );
	}
	/// What stands for a number where a generic class has its types
	TypePtr checker::number_type( std::int64_t value ) {
		auto &result = number_types[value];
		if( not result ) {
			auto literal =
			  daw::make_unique<ast::ASTNodeExpressionValueInt64>( value );
			literal->checked_type = prog.types.get( "Int64" );
			auto c = daw::make_unique<ASTNodeStatementConst>( std::to_string( value ),
			                                                  std::move( literal ) );
			c->file = ast::SourceFile::Prelude;
			auto type =
			  daw::make_unique<ASTNodeExpressionTypeName>( std::to_string( value ) );
			type->number = c.get( );
			prog.number_constants.push_back( std::move( c ) );
			result = prog.types.add( std::move( type ) );
		}
		return result;
	}
	/// An argument for a number of a generic class
	TypePtr checker::number_argument( ASTNodeExpressionTypeName &name,
	                                  std::string const &what ) {
		fail_if( static_cast<bool>( name.outer ),
		         std::format( "{} is a number, not the type {}",
		                      what,
		                      name.display_name( ) ) );
		bool const is_name = not name.value and not name.computed and
		                     not name.element and name.rank == 0 and
		                     name.type_args.empty( ) and name.extent_exprs.empty( );
		if( is_name ) {
			if( auto const t = find_alias( name.identifier ); t and t->number ) {
				return t;
			}
			fail_if( find_type( name.identifier, 0 ) != nullptr,
			         std::format(
			           "{} is a number, not the type {}", what, name.identifier ) );
		}
		auto value = is_name
		               ? ASTNodeExpressionPtr(
		                   daw::make_unique<ASTNodeIdentifier>( name.identifier ) )
		               : clone_node( name.value );
		fail_if( not value,
		         std::format( "{} is a number, not the type {}",
		                      what,
		                      name.display_name( ) ) );
		auto const int64 = prog.types.get( "Int64" );
		require_convertible( check_expr( *value, int64 ), int64, what );
		if( auto const known = constant_extent( *value ); known ) {
			return number_type( static_cast<std::int64_t>( *known ) );
		}
		// One that calls functions
		(void)evaluable( *value, int64, what, false );
		auto c =
		  daw::make_unique<ASTNodeStatementConst>( what, std::move( value ) );
		c->line = name.line;
		c->file = name.file;
		auto *constant = c.get( );
		prog.number_constants.push_back( std::move( c ) );
		add_pending_constant( pending_constant{
		  constant, int64, ctx ? ctx->function : nullptr, impl::error_location } );
		auto const worked_out = constant_extent( value_of( constant ) );
		fail_if(
		  not worked_out,
		  std::format( "{} must be a constant that the compiler can work out here",
		               what ) );
		return number_type( static_cast<std::int64_t>( *worked_out ) );
	}
	/// The type of a generic class's copy for types, which is made when it
	/// is the first use of them
	TypePtr
	checker::instantiate_class( std::string const &name,
	                            std::vector<TypePtr> const &types,
	                            ASTNodeStatementClass const *alternative ) {
		auto const found = generic_classes.find( name );
		if( found == generic_classes.end( ) ) {
			fail( unknown_name(
			  name,
			  std::format( "{} is not a generic class, so it takes no ( of ... )",
				             name ) ) );
		}
		auto const &generic = *found->second;
		// Those before the pack, and how many the pack stands for
		auto const fixed =
		  generic.type_params.size( ) - ( generic.pack_type.empty( ) ? 0U : 1U );
		auto const packed = types.size( ) < fixed ? 0U : types.size( ) - fixed;
		auto const param_name = [&]( std::size_t n ) {
			return n < fixed ? generic.type_params[n]
			                 : ast::pack_element( generic.pack_type, n - fixed );
		};
		fail_if( not generic.pack_type.empty( ) and types.size( ) < fixed,
		         std::format( "class {} takes at least {} type{}, not {}",
		                      name,
		                      fixed,
		                      fixed == 1 ? "" : "s",
		                      types.size( ) ) );
		fail_if( generic.pack_type.empty( ) and types.size( ) != fixed,
		         std::format( "class {} takes {} type{}, not {}",
		                      name,
		                      generic.type_params.size( ),
		                      generic.type_params.size( ) == 1 ? "" : "s",
		                      types.size( ) ) );
		for( std::size_t n = 0; n < types.size( ); ++n ) {
			auto const param = param_name( n );
			bool const number = is_number_param( generic.number_params, param );
			fail_if( number and not types[n]->number,
			         std::format( "{} of class {} is a number, not the type {}",
			                      param,
			                      name,
			                      type_name( types[n] ) ) );
			fail_if( not number and types[n]->number,
			         std::format( "{} of class {} is a type, not the number {}",
			                      param,
			                      name,
			                      type_name( types[n] ) ) );
		}
		auto full = name + "( of ";
		auto depth = 1U;
		bool of_handle = false;
		for( std::size_t n = 0; n < types.size( ); ++n ) {
			auto const t = types[n];
			if( t->number ) {
				full += ( n == 0 ? "" : ", " ) + t->identifier;
				continue;
			}
			if( signatures.contains( t ) ) {
				// Not a type of values, so nothing else asks what it is
				full += ( n == 0 ? "" : ", " ) + t->identifier;
				continue;
			}
			fail_if( is_any( t ), "Any can only be the type of a catch variable" );
			full += ( n == 0 ? "" : ", " ) + type_name( t );
			auto const element = prog.types.innermost( t );
			of_handle = of_handle or is_handle( element );
			if( auto it = class_instance_of.find( element->identifier );
			    it != class_instance_of.end( ) ) {
				depth = std::max( depth, class_instances[it->second].depth + 1U );
			}
		}
		full += " )";
		if( alternative ) {
			// A type of its own, by its name
			full = alternative->name;
		}
		if( auto it = class_instance_of.find( full );
		    it != class_instance_of.end( ) ) {
			use_instance( it->second );
			return class_instances[it->second].type;
		}
		fail_if(
		  depth > 16U,
		  std::format( "class {} uses itself with ever more types, such as {}...",
			             name,
		               full.substr( 0, 80 ) ) );
		if( not generic.number_params.empty( ) ) {
			// One that uses itself with another number does not end by itself
			fail_if( ++number_copies[name] > 1000U,
			         std::format( "class {} is used with more than 1000 different "
			                      "sets of numbers, the last {}, as if it "
			                      "uses itself with ever more numbers",
			                      name,
			                      full.substr( 0, 80 ) ) );
		}
		if( signatures_ready ) {
			require_class_where( generic, full, types );
		}
		auto copy = daw::make_unique<ASTNodeStatementClass>( full );
		copy->line = generic.line;
		copy->file = generic.file;
		copy->layout = generic.layout;
		copy->is_sendable = generic.is_sendable;
		copy->alignment = clone_node( generic.alignment );
		copy->generic = &generic;
		for( auto const &a : generic.annotations ) {
			copy->annotations.push_back( clone_node( a ) );
		}
		for( std::size_t n = 0; n < types.size( ); ++n ) {
			copy->type_bindings.emplace_back( param_name( n ), types[n] );
		}
		auto prepare = [&]( ASTNodeStatementFunction &f ) {
			if( f.name == generic.name ) {
				f.name = full;
			}
			f.type_bindings = copy->type_bindings;
			// As for a generic function, only code that can use a Handle can
			// use one made for it
			f.is_unsafe = f.is_unsafe or of_handle;
		};
		auto const copy_members = [&]( this auto const &self,
		                               ASTNodeStatementClass const &from,
		                               ASTNodeStatementClass &to ) -> void {
			for( auto const &v : from.variables ) {
				if( not v->is_pack ) {
					to.append_variable( clone_node( v ) );
					continue;
				}
				// One member for each type of the pack
				for( std::size_t n = 0; n < packed; ++n ) {
					// Its name is the pack's, which the copy is not to expand
					auto *saved = std::exchange( ast::current_expansion, nullptr );
					auto member = clone_node( v );
					ast::current_expansion = saved;
					member->is_pack = false;
					member->identifier->identifier_name =
					  ast::pack_element( v->identifier->identifier_name, n );
					member->type->identifier = ast::pack_element( generic.pack_type, n );
					to.append_variable( std::move( member ) );
				}
			}
			for( auto const &f : from.functions ) {
				to.append_function( clone_node( f ) );
				prepare( *to.functions.back( ) );
			}
			for( auto const &op : from.operators ) {
				auto o = daw::make_unique<ASTNodeStatementOperator>(
				  clone_node( op->m_func ), op->m_precedence );
				o->line = op->line;
				o->file = op->file;
				prepare( *o->m_func );
				to.append_operator( std::move( o ) );
			}
			for( auto const &when : from.whens ) {
				auto part = [&]( daw::unique_ptr<ASTNodeStatementClass> const &p ) {
					auto result = daw::unique_ptr<ASTNodeStatementClass>( );
					if( p ) {
						result = daw::make_unique<ASTNodeStatementClass>( to.name );
						result->layout = to.layout;
						self( *p, *result );
					}
					return result;
				};
				auto w = class_when{ };
				w.condition = clone_node( when.condition );
				w.true_part = part( when.true_part );
				w.false_part = part( when.false_part );
				w.variable_at = when.variable_at;
				w.function_at = when.function_at;
				w.operator_at = when.operator_at;
				w.line = when.line;
				w.file = when.file;
				to.whens.push_back( std::move( w ) );
			}
		};
		if( generic.is_customizable ) {
			copy->block =
			  alternative ? alternative : find_customization( generic, types );
			auto renames = std::map<std::string, std::string, std::less<>>( );
			if( copy->block and not copy->block->type_params.empty( ) ) {
				// The block's ( of ... ) names are the class's too.  Where the point
				// has one that the block uses for another type, the point's is renamed
				auto const matched = match_customization( *copy->block, types );
				daw_fail_if( not matched, "A generic customize no longer matches" );
				for( auto const &[param, bound] : *matched ) {
					copy->block_with += std::format(
					  "{}{} = {}",
					  copy->block_with.empty( ) ? "" : ", ",
					  param,
					  bound->number ? bound->identifier : type_name( bound ) );
					auto const at =
					  std::ranges::find( copy->type_bindings, param, []( auto const &b ) {
						  return b.first;
					  } );
					if( at != copy->type_bindings.end( ) ) {
						if( at->second == bound ) {
							continue;
						}
						renames[param] = param + "'";
						at->first = param + "'";
					}
					copy->type_bindings.emplace_back( param, bound );
				}
			}
			merge_customization(
			  generic, copy->block, *copy, full, renames, prepare );
		} else {
			// The functions are copied with the pack member standing for its
			// members, as a function with a pack is for its arguments
			auto const pack_member =
			  std::ranges::find_if( generic.variables, []( auto const &v ) {
				  return v->is_pack;
			  } );
			if( pack_member == generic.variables.end( ) ) {
				copy_members( generic, *copy );
			} else {
				auto expansion = ast::pack_expansion{
				  ( *pack_member )->identifier->identifier_name, packed };
				auto *saved = std::exchange( ast::current_expansion, &expansion );
				copy_members( generic, *copy );
				ast::current_expansion = saved;
				add_pack_access( *copy, expansion.pack, packed );
			}
		}
		auto const *invariant_from =
		  generic.invariant_fn or not copy->block ? &generic : copy->block;
		if( invariant_from->invariant_fn ) {
			auto cloned =
			  daw::make_unique<ASTNodeStatementFunctionUser>( "$invariant" );
			cloned->access = ast::Access::Private;
			cloned->line = invariant_from->invariant_fn->line;
			cloned->file = invariant_from->invariant_fn->file;
			cloned->type_bindings = copy->type_bindings;
			cloned->is_unsafe = of_handle;
			cloned->owner = copy.get( );
			for( auto const &ic : invariant_from->invariant_fn->contracts ) {
				std::vector<ASTNodeExpressionPtr> cloned_args{ };
				cloned_args.reserve( ic.message_args.size( ) );
				for( auto const &arg : ic.message_args ) {
					cloned_args.push_back( clone_node( arg ) );
				}
				cloned->contracts.push_back( { clone_node( ic.condition ),
				                               true,
				                               clone_node( ic.message ),
				                               std::move( cloned_args ),
				                               ic.condition_text } );
			}
			copy->invariant_fn = std::move( cloned );
		}
		bool const is_function =
		  generic.name == "std.Function" and ast::is_prelude( generic.file );
		if( is_function ) {
			declare_function_call( *copy, types[0] );
		}
		auto const &decl = *copy;
		prog.function_classes.push_back( std::move( copy ) );
		auto const t = prog.types.get_class( decl, full );
		auto &ci = prog.classes[t];
		ci.decl = &decl;
		ci.type = t;
		class_by_type[t] = &ci;
		class_by_name[t->identifier] = t;
		class_by_decl[&decl] = &ci;
		class_instance_of[full] = class_instances.size( );
		class_instances.push_back(
		  class_instance{ t, depth, impl::error_location, false } );
		use_instance( class_instances.size( ) - 1U );
		if( ci.decl->whens.empty( ) ) {
			collect_class( ci );
		} else if( signatures_ready ) {
			resolve_whens( ci );
		}
		if( is_function ) {
			auto &fv = function_values[t];
			fv.signature = types[0];
			auto const call = std::find_if(
			  ci.methods.begin( ), ci.methods.end( ), []( auto const *f ) {
				  return f->name == "()";
			  } );
			daw_fail_if( call == ci.methods.end( ),
			             "std.Function has no operator ()" );
			fv.call = *call;
			unfilled_functions.insert( fv.call );
		}
		if( generic.name == "__Maybe" and ast::is_prelude( generic.file ) ) {
			daw_fail_if( ci.members.size( ) != 2, "Unexpected members of __Maybe" );
			ci.present = ci.members[0];
			ci.maybe = ci.members[1];
		}
		if( generic.name == "__Boxed" and ast::is_prelude( generic.file ) ) {
			daw_fail_if( ci.members.size( ) != 1, "Unexpected members of __Boxed" );
			ci.maybe = ci.members[0];
			ci.is_boxed = true;
		}
		if( ( generic.name == "std.View" or generic.name == "std.MutableView" ) and
		    ast::is_prelude( generic.file ) ) {
			daw_fail_if( types.size( ) != 1, "View expects one type argument" );
			auto const viewed = types[0];
			bool const is_mut = generic.name == "std.MutableView";
			ci.is_view = true;
			ci.is_mutable_view = is_mut;
			ci.viewed_type = viewed;
			if( is_array( viewed ) or is_fixed_array( viewed ) ) {
				ci.is_contiguous_view = true;
				ci.view_element_type = prog.types.element_of( viewed );
				// Contiguous array views only need { data_ptr, count } (16 bytes, 2
				// registers)
				auto &mutable_decl = const_cast<ASTNodeStatementClass &>( *ci.decl );
				prog.member_of.erase( ci.members[1] );
				ci.members.erase( ci.members.begin( ) + 1 );
				mutable_decl.variables.erase( mutable_decl.variables.begin( ) + 1 );
			} else if( auto *tci = class_of( viewed ); tci ) {
				fail_if( tci->is_view,
				         "A View cannot view another View; use .view( ) or "
				         ".mutable_view( ) on the View instead" );
				auto const int64 = prog.types.get( "Int64" );
				auto const needs = std::format(
				  "{}( of {} ): class {} needs function size( ) as Int64 and "
				  "operator []( index as Int64 ){}",
				  generic.name,
				  type_name( viewed ),
				  tci->decl->name,
				  is_mut ? " and operator []=( index as Int64, value )" : "" );
				ensure_signed( *tci );
				// The classes are signed in turn, so this one's turn may not have
				// come yet
				for( auto *f : class_functions( *tci ) ) {
					if( f->name != "size" and f->name != "[]" and f->name != "[]=" ) {
						continue;
					}
					bool const unsigned_param = std::any_of(
					  f->params.begin( ), f->params.end( ), []( auto const &p ) {
						  return p->type and not p->checked_type;
					  } );
					if( unsigned_param or
					    ( f->result_type and not f->checked_result_type ) ) {
						prepare_signature( *f );
					}
				}
				ASTNodeStatementFunctionUser *size_fn = nullptr;
				for( auto *mf : tci->methods ) {
					if( mf->name == "size" and mf->params.empty( ) ) {
						size_fn = mf;
						break;
					}
				}
				fail_if( not size_fn, needs );
				check_access(
				  size_fn->access, *tci, std::format( "size of {}", tci->decl->name ) );
				fail_if( size_fn->checked_result_type != int64, needs );
				ASTNodeStatementFunctionUser *getter = nullptr;
				for( auto *gf : tci->getters ) {
					if( gf->params.size( ) != 1 ) {
						continue;
					}
					auto const &param = *gf->params[0];
					if( param.type and param.checked_type == int64 ) {
						getter = gf;
						break;
					}
					if( not getter and
					    ( not param.type or
					      implicitly_convertible( int64, param.checked_type ) ) ) {
						getter = gf;
					}
				}
				fail_if( not getter, needs );
				check_access( getter->access,
				              *tci,
				              std::format( "operator [] of {}", tci->decl->name ) );
				if( getter->is_generic( ) ) {
					getter = instantiate( *getter, { int64 } );
				}
				fail_if( not getter->checked_result_type,
				         std::format( "operator [] of class {} needs a result",
				                      tci->decl->name ) );
				ci.view_size = size_fn;
				ci.view_getter = getter;
				ci.view_element_type = getter->checked_result_type;
				if( is_mut ) {
					auto *setter = find_setter( *tci, *getter );
					fail_if( not setter, needs );
					check_access( setter->access,
					              *tci,
					              std::format( "operator []= of {}", tci->decl->name ) );
					ci.view_setter = setter;
				}
			} else {
				fail( std::format(
				  "{}( of {} ): {} is not viewable (needs an array, fixed array, or a "
				  "class with size( ) as Int64 and operator []( index as Int64 ))",
				  generic.name,
				  type_name( viewed ),
				  type_name( viewed ) ) );
			}
			// Bind __Element so View / MutableView methods resolve their element type
			auto &mutable_decl = const_cast<ASTNodeStatementClass &>( *ci.decl );
			mutable_decl.type_bindings.emplace_back( "__Element",
			                                         ci.view_element_type );
			for( auto *fn : class_functions( ci ) ) {
				fn->type_bindings.emplace_back( "__Element", ci.view_element_type );
			}
		}
		return t;
	}
	/// The [] and []= of each element of a class's pack member, which a
	/// constant index picks among.  A class with its own OPERATOR [] has only
	/// that
	void checker::add_pack_access( ASTNodeStatementClass &copy,
	                               std::string const &member,
	                               std::size_t count ) {
		if( std::ranges::any_of( copy.operators, []( auto const &op ) {
			    auto const *f =
			      ast::dyn_cast<ASTNodeStatementFunctionUser>( op->m_func.get( ) );
			    return f and ( f->name == "[]" or f->name == "[]=" );
		    } ) ) {
			return;
		}
		for( std::size_t n = 0; n < count; ++n ) {
			auto const element = ast::pack_element( member, n );
			auto const *v = std::ranges::find_if(
			                  copy.variables,
			                  [&]( auto const &m ) {
				                  return m->identifier->identifier_name == element;
			                  } )
			                  ->get( );
			for( bool const is_set : { false, true } ) {
				auto f = daw::make_unique<ASTNodeStatementFunctionUser>(
				  is_set ? "[]=" : "[]" );
				f->line = v->line;
				f->file = v->file;
				f->pack_index = static_cast<int>( n );
				f->type_bindings = copy.type_bindings;
				auto index = daw::make_unique<ASTNodeStatementFunctionParam>( "_" );
				index->type = daw::make_unique<ASTNodeExpressionTypeName>( "Int64" );
				f->params.push_back( std::move( index ) );
				auto body = daw::make_unique<ASTNodeBlock>( );
				auto access = daw::make_unique<ASTNodeIdentifier>( element );
				access->line = v->line;
				access->file = v->file;
				if( is_set ) {
					auto value =
					  daw::make_unique<ASTNodeStatementFunctionParam>( "value" );
					value->type = clone_node( v->type );
					f->params.push_back( std::move( value ) );
					auto source = daw::make_unique<ASTNodeIdentifier>( "value" );
					source->line = v->line;
					source->file = v->file;
					auto assignment =
					  daw::make_unique<ASTNodeExpressionOperatorBuiltinAssignment>(
					    std::move( access ), std::move( source ) );
					assignment->line = v->line;
					assignment->file = v->file;
					body->append( std::move( assignment ) );
				} else {
					f->set_result_type( clone_node( v->type ) );
					auto result =
					  daw::make_unique<ASTNodeStatementReturn>( std::move( access ) );
					result->line = v->line;
					result->file = v->file;
					body->append( std::move( result ) );
				}
				f->body = std::move( body );
				f->end_line = v->line;
				copy.append_operator(
				  daw::make_unique<ASTNodeStatementOperator>( std::move( f ), 0U ) );
			}
		}
	}
	/// An error when a generic class's WHERE is FALSE for types
	void checker::require_class_where( ASTNodeStatementClass const &generic,
	                                   std::string const &full,
	                                   std::vector<TypePtr> const &types ) {
		if( not generic.where ) {
			return;
		}
		auto f = daw::make_unique<ASTNodeStatementFunctionUser>( generic.name );
		f->line = generic.line;
		f->file = generic.file;
		f->where = clone_node( generic.where );
		auto const fixed =
		  generic.type_params.size( ) - ( generic.pack_type.empty( ) ? 0U : 1U );
		for( std::size_t n = 0; n < types.size( ); ++n ) {
			f->type_bindings.emplace_back(
			  n < fixed ? generic.type_params[n]
				          : ast::pack_element( generic.pack_type, n - fixed ),
			  types[n] );
		}
		auto const why = unmet_where( *f, { }, full );
		fail_if( not why.empty( ),
		         std::format( "class {} {}", generic.name, why ) );
	}
	/// Resolves the signatures of an instance's functions, the first time
	void checker::ensure_signed( class_info &ci ) {
		if( signatures_ready and not resolving_whens.contains( &ci ) ) {
			resolve_whens( ci );
		}
		if( not ci.decl->generic or not signatures_ready ) {
			return;
		}
		auto &st = signature_states[&ci];
		if( st != CheckState::NotStarted ) {
			return;
		}
		st = CheckState::InProgress;
		// An error in an attempt can have left some of it
		ci.has_default_constructor = false;
		ci.default_constructor = nullptr;
		ci.copy_constructor = nullptr;
		auto types = std::vector<TypePtr>( );
		for( auto const &[name, t] : ci.decl->type_bindings ) {
			types.push_back( t );
		}
		require_class_where( *ci.decl->generic, ci.decl->name, types );
		for( auto *f : class_functions( ci ) ) {
			prepare_signature( *f );
		}
		check_replaced_functions( ci );
		classify_constructors( ci );
		check_index_operators( ci );
		check_conversion_operators( ci );
		st = CheckState::Done;
	}
	/// Checks the functions of an instance that the compiler calls on its
	/// own when there is an object of it
	void checker::ensure_lifetime( class_info &ci, bool made_by_default ) {
		if( not ci.decl->generic ) {
			return;
		}
		auto later = [&]( ASTNodeStatementFunctionUser const *f ) {
			if( f and states[f] == CheckState::NotStarted ) {
				pending_functions.push_back(
				  const_cast<ASTNodeStatementFunctionUser *>( f ) );
			}
		};
		later( ci.destructor );
		later( ci.copy_constructor );
		if( made_by_default ) {
			later( ci.default_constructor );
		}
		check_pending_functions( );
	}
	void checker::check_pending_functions( ) {
		while( checking_members == 0 and not pending_functions.empty( ) ) {
			auto *f = pending_functions.back( );
			pending_functions.pop_back( );
			ensure_checked( *f );
		}
	}
	/// Checks what every instance needs for its code to be generated.  An
	/// instance that was only asked about, and does not check, is dropped
	void checker::finish_class_instances( ) {
		// Those the program uses are first, as checking them can use others
		auto next = [&] {
			auto unused = class_instances.size( );
			for( std::size_t n = 0; n < class_instances.size( ); ++n ) {
				if( class_instances[n].finished ) {
					continue;
				}
				if( class_instances[n].used ) {
					return n;
				}
				unused = std::min( unused, n );
			}
			return unused;
		};
		for( auto n = next( ); n < class_instances.size( ); n = next( ) ) {
			class_instances[n].finished = true;
			auto const instance = class_instances[n];
			auto const here =
			  impl::location_scope( instance.where.line, instance.where.file );
			auto finish = [&] {
				auto &ci = prog.classes.at( instance.type );
				ensure_signed( ci );
				ensure_members( ci );
				ensure_lifetime( ci, false );
			};
			if( instance.used ) {
				(void)recover( finish );
			} else if( not attempt( finish ) ) {
				drop_class( instance.type );
			}
		}
	}
	/// Forgets an instance that does not check, and what mentions it
	void checker::drop_class( TypePtr t ) {
		auto &ci = prog.classes.at( t );
		auto const name = t->identifier;
		auto const mentions = [&]( TypePtr x ) {
			return x and x->identifier == name;
		};
		for( auto const *m : ci.members ) {
			prog.member_of.erase( m );
		}
		auto functions = daw::vector<ASTNodeStatementFunctionUser const *>( );
		for( auto const *f : prog.functions ) {
			bool const uses =
			  f->owner == ci.decl or mentions( f->checked_result_type ) or
			  std::any_of(
			    f->params.begin( ), f->params.end( ), [&]( auto const &p ) {
				    return mentions( p->checked_type );
			    } );
			if( not uses ) {
				functions.push_back( f );
			}
		}
		prog.functions = std::move( functions );
		for( auto const &k : ci.decl->constants ) {
			if( instance_constants.erase( k->name ) != 0 ) {
				std::erase_if( globals.names, [&]( auto const &entry ) {
					return entry.second == k.get( );
				} );
			}
		}
		member_states.erase( &ci );
		copyable_states.erase( &ci );
		signature_states.erase( &ci );
		class_by_type.erase( t );
		class_by_name.erase( t->identifier );
		class_by_decl.erase( ci.decl );
		prog.classes.erase( t );
		class_instance_of.erase( name );
		prog.types.drop_by_identifier( name, dropped_types );
	}
	/// Whether code can be generated for a class now
	bool checker::is_complete( class_info const &ci ) {
		auto const members = member_states[&ci];
		if( not ci.decl->whens.empty( ) ) {
			return false;
		}
		if( not ci.decl->generic ) {
			return members != CheckState::InProgress;
		}
		auto done = [&]( ASTNodeStatementFunctionUser const *f ) {
			return not f or states[f] == CheckState::Done;
		};
		return members == CheckState::Done and done( ci.destructor ) and
		       done( ci.copy_constructor );
	}
	class_info &checker::class_of( ASTNodeStatementClass const *decl ) {
		if( auto it = class_by_decl.find( decl ); it != class_by_decl.end( ) ) {
			return *it->second;
		}
		impl::do_error( "Unexpected class" );
	}
	/// The class whose member function is being checked, if any
	class_info *checker::current_class( ) {
		if( not ctx or not ctx->function->owner ) {
			return nullptr;
		}
		return &class_of( ctx->function->owner );
	}
	/// The class of self where code is checked: the current class, or in a
	/// lambda, the class of the self it captured, through nested lambdas
	class_info *checker::self_class( ) {
		auto *ci = current_class( );
		while( ci and ci->is_lambda ) {
			class_info *next = nullptr;
			for( auto const &c : ci->captures ) {
				if( is_me( c.decl->name ) ) {
					next = class_of( c.decl->checked_type );
				}
			}
			ci = next;
		}
		return ci;
	}
	/// self, the object a member function runs on.  Like a keyword, its case
	/// does not matter
	bool checker::is_me( std::string_view name ) {
		constexpr std::string_view self = "self";
		if( name.size( ) != self.size( ) ) {
			return false;
		}
		for( std::size_t n = 0; n < self.size( ); ++n ) {
			auto const c = name[n];
			if( ( c >= 'A' and c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c ) !=
			    self[n] ) {
				return false;
			}
		}
		return true;
	}
	bool checker::is_old( std::string_view name ) {
		constexpr std::string_view word = "old";
		if( name.size( ) != word.size( ) ) {
			return false;
		}
		for( std::size_t n = 0; n < word.size( ); ++n ) {
			auto const c = name[n];
			if( ( c >= 'A' and c <= 'Z' ? static_cast<char>( c - 'A' + 'a' ) : c ) !=
			    word[n] ) {
				return false;
			}
		}
		return true;
	}
	ASTNodeStatementVar *checker::find_member( class_info const &ci,
	                                           std::string_view name ) {
		if( ci.decl->layout == ClassLayout::Variant ) {
			return nullptr;
		}
		for( auto *m : ci.members ) {
			if( m->identifier->identifier_name == name ) {
				return m;
			}
		}
		return nullptr;
	}
	bool checker::has_method( class_info const &ci, std::string_view name ) {
		for( auto const *f : ci.methods ) {
			if( f->name == name ) {
				return true;
			}
		}
		return false;
	}
	void checker::check_access( Access access, class_info const &ci,
	                            std::string const &what ) {
		fail_if( access == Access::Private and not written_in( ci.decl ),
		         std::format( "{} is private to class {}", what, ci.decl->name ) );
	}
	/// Works out the types of a class's member variables, checking their
	/// initializers.  A class cannot contain itself.  An array of it is not
	/// containing it, as the elements are on the heap
	void checker::ensure_members( class_info &ci ) {
		resolve_whens( ci );
		auto &st = member_states[&ci];
		if( st == CheckState::Done ) {
			return;
		}
		fail_if(
		  st == CheckState::InProgress,
		  std::format( "class {} contains itself.  Use an array for recursive "
			             "data",
		               ci.decl->name ) );
		st = CheckState::InProgress;
		auto *saved = std::exchange( ctx, nullptr );
		// A member's value can use the class's CONSTs by name
		auto saved_owner = std::exchange( const_owner, constants_of( *ci.decl ) );
		auto const *saved_bindings =
		  std::exchange( outer_bindings, &ci.decl->type_bindings );
		auto const *saved_class = std::exchange( outer_class, ci.decl );
		++checking_members;
		fail_if(
		  ci.decl->layout == ClassLayout::Union and ci.members.empty( ),
		  std::format( "class {} is layout union, so it needs a member variable",
			             ci.decl->name ) );
		if( ci.decl->alignment ) {
			ci.requested_alignment =
			  check_alignment( *ci.decl->alignment, "Class alignment" );
		}
		std::uint64_t max_member_align = 1;
		if( ci.decl->layout == ClassLayout::Variant ) {
			bool first_defaultable = false;
			for( std::size_t idx = 0; idx < ci.alternatives.size( ); ++idx ) {
				auto *alt = ci.alternatives[idx];
				auto const what = std::format( "In variant {}: the alternative {}",
				                               ci.decl->name,
				                               alt->identifier->identifier_name );
				if( alt->is_unit_alternative ) {
					if( idx == 0 ) {
						first_defaultable = true;
					}
					continue;
				}
				TypePtr t = resolve_type( *alt->type );
				fail_if( not t, what + " needs a type" );
				if( auto *mc = class_of( prog.types.in_place( t ) ); mc ) {
					ensure_members( *mc );
					if( idx == 0 ) {
						first_defaultable = mc->has_default_constructor;
					}
					ensure_lifetime( *mc, idx == 0 and mc->has_default_constructor );
				} else if( idx == 0 ) {
					first_defaultable = true;
				}
				fail_if(
				  is_handle( prog.types.innermost( t ) ),
				  what +
				    " is a Handle, which is unsafe, so it cannot be an alternative" );
				alt->checked_type = t;
				if( ci.requested_alignment != 0 ) {
					auto const elem_align = type_alignment( t );
					max_member_align = std::max( max_member_align, elem_align );
				}
			}
			ci.has_default_constructor = first_defaultable;
			if( ci.requested_alignment != 0 ) {
				fail_if( ci.requested_alignment < max_member_align,
				         std::format(
				           "Variant alignment {} is less than the natural alignment {}",
				           ci.requested_alignment,
				           max_member_align ) );
			}
			ctx = saved;
			const_owner = std::move( saved_owner );
			outer_bindings = saved_bindings;
			outer_class = saved_class;
			--checking_members;
			st = CheckState::Done;
			check_pending_functions( );
			return;
		}
		for( auto *m : ci.members ) {
			auto const what = std::format( "In class {}: the member variable {}",
			                               ci.decl->name,
			                               m->identifier->identifier_name );
			TypePtr t = m->type ? resolve_type( *m->type ) : nullptr;
			// Refused here, before any code is made for the class
			auto const at_member = impl::location_scope( m->line, m->file );
			fail_if( t and ( is_array( t ) or is_fixed_array( t ) ) and
			           is_non_escaping( t ),
			         "An array cannot hold a View or a lambda that captures one" );
			if( m->alignment ) {
				m->requested_alignment =
				  check_alignment( *m->alignment, "Member alignment" );
			}
			if( m->rhs ) {
				auto r = check_expr( *m->rhs, t );
				if( t ) {
					require_convertible( r, t, what );
				} else {
					fail_if( not r, what + " needs a value" );
					t = r;
				}
			}
			fail_if( not t, what + " needs a type or a value" );
			// An array's elements are on the heap, so an array of a class,
			// even this one, does not contain it.  Nor does a __Boxed.  A fixed
			// array's elements are in place, so it does
			if( auto *mc = class_of( prog.types.in_place( t ) );
			    mc and not ci.is_boxed ) {
				ensure_members( *mc );
				bool const made = not m->rhs and m != ci.maybe;
				fail_if(
				  made and not mc->has_default_constructor,
				  std::format( "{} needs a value, as class {} has no constructor "
					             "that takes no arguments",
				               what,
				               mc->decl->name ) );
				ensure_lifetime( *mc, made );
			}
			fail_if( is_handle( prog.types.innermost( t ) ) and
			           m->access != Access::Private,
			         what + " is a Handle, which is unsafe, so it must be private" );
			if( ci.decl->layout == ClassLayout::Union ) {
				check_union_member( *m, t, what );
			}
			fail_if( ci.decl->layout == ClassLayout::C and not is_c_value( t ),
			         std::format(
			           "{} is a {}, which C does not have.  class {} is layout c, "
			           "so its member variables can only be numbers, Booleans, "
			           "Char8s, Bytes, Handles, layout c classes and fixed arrays "
			           "of them",
			           what,
			           type_name( t ),
			           ci.decl->name ) );
			m->checked_type = t;
			if( m->requested_alignment != 0 or ci.requested_alignment != 0 ) {
				auto const elem_align = ci.is_boxed
				                          ? type_alignment( prog.types.get( "Handle" ) )
				                          : type_alignment( t );
				if( m->requested_alignment != 0 ) {
					fail_if( m->requested_alignment < elem_align,
					         std::format(
					           "Member alignment {} is less than the type alignment {}",
					           m->requested_alignment,
					           elem_align ) );
				}
				max_member_align = std::max(
				  max_member_align, std::max( elem_align, m->requested_alignment ) );
			}
		}
		if( ci.requested_alignment != 0 ) {
			fail_if(
			  ci.requested_alignment < max_member_align,
			  std::format( "Class alignment {} is less than the natural alignment {}",
			               ci.requested_alignment,
			               max_member_align ) );
		}
		check_replaced_variables( ci );
		if( ci.decl->generic and ci.decl->generic->is_customizable ) {
			// Mistakes are found though nothing uses them
			for( auto const &k : ci.decl->constants ) {
				check_instance_constant( k->name );
			}
		}
		ctx = saved;
		const_owner = std::move( saved_owner );
		outer_bindings = saved_bindings;
		outer_class = saved_class;
		--checking_members;
		st = CheckState::Done;
		check_pending_functions( );
	}
	/// Why a type is more than its bits, or nothing when it is not:
	/// std.bit_cast and std.read_as can make one from bits, and give them.
	/// Anything the program can see all of is, unless it refers to memory
	std::string checker::not_plain( TypePtr t ) {
		auto const info = get_type_info( t );
		switch( info.kind ) {
		case TypeKind::Boolean:
		case TypeKind::SignedInteger:
		case TypeKind::UnsignedInteger:
		case TypeKind::Float:
		case TypeKind::Byte:
		case TypeKind::Char8:
		case TypeKind::CodePoint:
		case TypeKind::Enum:
			return { };
		case TypeKind::Vector:
			return is_mask( t )
			         ? std::format( "{} is a mask, whose lanes are not bytes",
			                        type_name( t ) )
			         : std::string( );
		case TypeKind::FixedArray:
			return not_plain( prog.types.element_of( t ) );
		case TypeKind::Handle:
		case TypeKind::Array:
		case TypeKind::Any:
			return std::format( "{} refers to memory", type_name( t ) );
		case TypeKind::Class:
			break;
		}
		auto *ci = class_of( t );
		if( not ci ) {
			return std::format( "{} is not known", type_name( t ) );
		}
		ensure_members( *ci );
		if( t == prog.string_type ) {
			return "String refers to memory";
		}
		if( ci->is_lambda or ci->maybe ) {
			return std::format( "{} is made by the compiler", type_name( t ) );
		}
		if( ci->destructor or ci->copy_constructor ) {
			return std::format( "{} has a {}",
			                    type_name( t ),
			                    ci->destructor ? "destructor" : "copy constructor" );
		}
		if( ci->decl->layout == ClassLayout::Union ) {
			return std::format(
			  "{} is layout union, and nothing says which member it holds",
			  type_name( t ) );
		}
		if( ci->decl->layout == ClassLayout::Variant ) {
			return std::format( "{} is a variant, not plain bits", type_name( t ) );
		}
		if( ci->members.empty( ) ) {
			return std::format( "{} has no member variables", type_name( t ) );
		}
		for( auto const *m : ci->members ) {
			if( m->access == Access::Private ) {
				return std::format(
				  "{}.{} is private", type_name( t ), m->identifier->identifier_name );
			}
			if( auto why = not_plain( m->checked_type ); not why.empty( ) ) {
				return why;
			}
		}
		return { };
	}
	/// Whether a type, or anything in it, has a destructor or copy
	/// constructor, which would run whatever its memory holds
	bool checker::has_lifetime( TypePtr t ) {
		return any_held( t, []( TypePtr, class_info const *ci ) {
			return ci and ( ci->destructor or ci->copy_constructor );
		} );
	}
	/// The members of a LAYOUT UNION share their memory, and nothing says
	/// which one it holds, so they can only be plain values
	void checker::check_union_member( ASTNodeStatementVar const &m, TypePtr t,
	                                  std::string const &what ) {
		fail_if( static_cast<bool>( m.rhs ),
		         what +
		           " cannot have a value, as it shares its memory with the others. "
		           " A layout "
		           "union starts as all zeros" );
		fail_if( not is_c_value( t ) or has_lifetime( t ),
		         std::format( "{} is a {}.  The member variables of a layout union "
		                      "can only be numbers, "
		                      "Booleans, Char8s, Bytes, Handles, layout c or "
		                      "layout union classes with no "
		                      "destructor or copy constructor, in them or their "
		                      "members, and fixed arrays of them",
		                      what,
		                      type_name( t ) ) );
	}
	/// Whether a type has a LAYOUT UNION with a Float in it
	bool checker::has_float_union( TypePtr t, bool in_union ) {
		t = prog.types.innermost( t );
		auto *ci = class_of( t );
		if( not ci ) {
			return in_union and get_type_info( t ).kind == TypeKind::Float;
		}
		ensure_members( *ci );
		in_union = in_union or ci->decl->layout == ClassLayout::Union;
		return std::any_of(
		  ci->members.begin( ), ci->members.end( ), [&]( auto const *m ) {
			  return has_float_union( m->checked_type, in_union );
		  } );
	}
	/// What a member of a LAYOUT UNION has depends on which one was last
	/// assigned, so only assigning to one is safe
	void checker::check_union_access( class_info const &ci,
	                                  ASTNodeExpression const &e,
	                                  std::string const &member ) const {
		fail_if( ci.decl->layout == ClassLayout::Union and
		           not( ctx and ctx->function->is_unsafe ) and
		           not assigned_places.contains( &e ),
		         std::format( "Reading {}.{} is an unsafe operation, as class {} "
		                      "is layout union, so it "
		                      "can only be done in an unsafe function",
		                      ci.decl->name,
		                      member,
		                      ci.decl->name ) );
	}
	/// Notes the variable or member an assignment changes, and those it is in
	void checker::note_assigned( ASTNodeExpression const *e ) {
		while( e ) {
			assigned_places.insert( e );
			if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( e ); b ) {
				e = b->expression.get( );
			} else if( auto const *m =
			             ast::dyn_cast<ASTNodeExpressionMemberAccess>( e );
			           m ) {
				e = m->object.get( );
			} else if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( e );
			           ix ) {
				e = ix->target.get( );
			} else {
				return;
			}
		}
	}
	/// Before a class is constructed.  Constructing only needs its
	/// constructors, so a member initializer can make the class it is in,
	/// e.g. VAR children = Node[0] in CLASS Node
	void checker::ensure_members_for_construction( class_info &ci ) {
		if( member_states[&ci] != CheckState::InProgress ) {
			ensure_members( ci );
		}
		ensure_lifetime( ci, false );
	}
	/// Registers a class's type, so that it can be used before its members
	/// are checked
	void checker::register_class( ASTNodeStatementClass &c ) {
		for( auto const &a : c.aliases ) {
			class_alias_names.insert( a->identifier->identifier );
		}
		fail_if( c.name == "Type",
		         "class Type: Type is what a parameter that is a type is declared "
		         "as, T as Type const" );
		fail_if( generic_classes.contains( c.name ) or
		           find_type( c.name, 0 ) != nullptr,
		         std::format( "class {}: {} is already a type", c.name, c.name ) );
		auto packs = 0U;
		for( auto const &v : c.variables ) {
			if( not v->is_pack ) {
				continue;
			}
			++packs;
			fail_if( c.pack_type.empty( ) or not v->type or
			           v->type->identifier != c.pack_type or v->type->rank != 0 or
			           not v->type->type_args.empty( ),
			         std::format( "class {}: a member that is a pack is written "
			                      "as ...Ts, for the ...Ts in ( of ... )",
			                      c.name ) );
			fail_if( static_cast<bool>( v->rhs ),
			         std::format( "class {}: a member that is a pack has no value",
			                      c.name ) );
		}
		fail_if(
		  packs > 1U,
		  std::format( "class {} can have one member that is a pack", c.name ) );
		if( not c.type_params.empty( ) ) {
			check_type_names( std::format( "class {}", c.name ), c.type_params );
			generic_classes.emplace( c.name, &c );
			return;
		}
		auto t = prog.types.get_class( c, c.name );
		auto &ci = prog.classes[t];
		ci.decl = &c;
		ci.type = t;
		class_by_type[t] = &ci;
		class_by_name[t->identifier] = t;
		class_by_decl[&c] = &ci;
		if( c.name == "std.Char8View" and ast::is_system( c.file ) ) {
			ci.is_view = true;
			ci.is_contiguous_view = true;
			ci.viewed_type = prog.types.get( "Char8", 1 );
			ci.view_element_type = prog.types.get( "Char8" );
		}
		if( c.name == "std.CStringView" and ast::is_system( c.file ) ) {
			ci.is_view = true;
			ci.is_contiguous_view = true;
			ci.viewed_type = prog.types.get( "Byte", 1 );
			ci.view_element_type = prog.types.get( "Byte" );
		}
		if( c.name == "std.BitView" and ast::is_system( c.file ) ) {
			ci.is_view = true;
			ci.is_mutable_view = false;
			ci.is_contiguous_view = false;
			ci.view_element_type = prog.types.get( "Boolean" );
		}
		if( c.name == "std.MutableBitView" and ast::is_system( c.file ) ) {
			ci.is_view = true;
			ci.is_mutable_view = true;
			ci.is_contiguous_view = false;
			ci.view_element_type = prog.types.get( "Boolean" );
		}
	}
	// ************************************************************
	// Enums
	// ************************************************************
	/// Registers an ENUM's type.  Its numbers are worked out later, by
	/// number_enum, as they can use CONSTs
	void checker::register_enum( ASTNodeStatementEnum &e ) {
		auto const here = impl::location_scope( e.line, e.file );
		declared_enums.push_back( &e );
		fail_if( e.name == "Type",
		         "enum Type: Type is what a parameter that is a type is declared "
		         "as, T as Type const" );
		fail_if( generic_classes.contains( e.name ) or
		           find_type( e.name, 0 ) != nullptr,
		         std::format( "enum {}: {} is already a type", e.name, e.name ) );
		auto held = type_info{ TypeKind::Boolean, 0 };
		bool const known = builtin_type_info( e.underlying, held );
		bool const integer = held.kind == TypeKind::SignedInteger or
		                     held.kind == TypeKind::UnsignedInteger;
		fail_if( not known or not integer or held.bits > 64U,
		         std::format( "enum {}: it is held as an integer of up to 64 bits, "
		                      "such as UInt8 or Int32, "
		                      "not {}",
		                      e.name,
		                      e.underlying ) );
		// Interned now, as debug information needs it
		(void)prog.types.get( e.underlying );
		auto names = std::set<std::string_view>( );
		for( auto const &v : e.values ) {
			auto const at = impl::location_scope( v.line, e.file );
			fail_if( not names.insert( v.name ).second,
			         std::format( "enum {}: {} is declared twice", e.name, v.name ) );
		}
		auto const enum_t = prog.types.get_enum( e );
		prog.enums.push_back( enum_t );
		enum_by_name[enum_t->identifier] = enum_t;
	}
	/// The number an ENUM's value is given with =: integer literals and
	/// CONSTs, and +, -, *, /, %, <<, >>, &, |, ^ and ! of them.  Empty when
	/// it is anything else, or does not fit in 65 bits
	std::optional<__int128> checker::enum_number( ASTNodeExpression const &e ) {
		constexpr auto limit = __int128{ 1 } << 64;
		auto in_range = []( __int128 v ) {
			return v >= -limit and v <= limit ? std::optional<__int128>( v )
			                                  : std::nullopt;
		};
		if( auto const c = constant_value( e ); c ) {
			auto const *v = std::get_if<__int128>( &*c );
			return v ? in_range( *v ) : std::nullopt;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return enum_number( *b->expression );
		}
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			auto const *c = ast::dyn_cast<ASTNodeStatementConst>( i->declaration );
			return c ? enum_number( value_of( c ) ) : std::nullopt;
		}
		auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		auto const right =
		  op and op->right ? enum_number( *op->right ) : std::nullopt;
		if( not right ) {
			return std::nullopt;
		}
		auto const &name = op->identifier;
		if( not op->left ) {
			return name == "-"   ? in_range( -*right )
			       : name == "+" ? right
			                     : std::nullopt;
		}
		auto const left = enum_number( *op->left );
		if( not left ) {
			return std::nullopt;
		}
		auto product = __int128{ 0 };
		if( name == "+" ) {
			return in_range( *left + *right );
		}
		if( name == "-" ) {
			return in_range( *left - *right );
		}
		if( name == "*" ) {
			return __builtin_mul_overflow( *left, *right, &product )
			         ? std::nullopt
			         : in_range( product );
		}
		if( ( name == "/" or name == "%" ) and *right != 0 ) {
			return in_range( name == "/" ? *left / *right : *left % *right );
		}
		if( name == "<<" and *right >= 0 and *right < 64 ) {
			return __builtin_mul_overflow( *left, __int128{ 1 } << *right, &product )
			         ? std::nullopt
			         : in_range( product );
		}
		if( name == ">>" and *right >= 0 and *right < 64 ) {
			return in_range( *left >> *right );
		}
		if( name == "&" ) {
			return in_range( *left & *right );
		}
		if( name == "|" ) {
			return in_range( *left | *right );
		}
		if( name == "^" ) {
			return in_range( *left ^ *right );
		}
		return std::nullopt;
	}
	/// Works out the numbers of an ENUM's values, the first time
	void checker::number_enum( ASTNodeStatementEnum const &decl ) {
		if( decl.is_numbered ) {
			return;
		}
		auto &e = const_cast<ASTNodeStatementEnum &>( decl );
		auto const here = impl::location_scope( e.line, e.file );
		fail_if(
		  e.is_numbering,
		  std::format( "enum {}: the number of one of its values uses the enum",
			             e.name ) );
		e.is_numbering = true;
		auto const held = prog.types.get( e.underlying );
		auto next = __int128{ 0 };
		auto names = std::map<__int128, std::string_view>( );
		for( auto &v : e.values ) {
			auto const at = impl::location_scope( v.line, e.file );
			if( v.value ) {
				auto const t = check_expr( *v.value, held );
				auto const number =
				  t and is_integer( t ) ? enum_number( *v.value ) : std::nullopt;
				fail_if( not number,
				         std::format( "enum {}: the number of {} has to be an integer "
				                      "constant, such as 3, a "
				                      "const, or 1 << 4",
				                      e.name,
				                      v.name ) );
				next = *number;
			}
			fail_if( not integer_fits( next, held ),
			         std::format( "enum {}: the number of {} does not fit in {}",
			                      e.name,
			                      v.name,
			                      e.underlying ) );
			auto const [it, is_new] = names.emplace( next, v.name );
			fail_if(
			  not is_new,
			  std::format(
			    "enum {}: {} and {} are the same number.  For another name, use "
			    "const {} = {}.{}",
			    e.name,
			    it->second,
			    v.name,
			    v.name,
			    e.name,
			    it->second ) );
			v.number = next;
			++next;
		}
		e.is_numbering = false;
		e.is_numbered = true;
	}
	/// Which of an ENUM's values has a number, or empty
	std::optional<std::size_t> checker::enum_index( TypePtr t, __int128 number ) {
		number_enum( *t->enum_decl );
		auto const &values = t->enum_decl->values;
		for( std::size_t n = 0; n < values.size( ); ++n ) {
			if( values[n].number == number ) {
				return n;
			}
		}
		return std::nullopt;
	}
	/// An expression for the value of an ENUM with a number
	ASTNodeExpressionPtr checker::enum_literal( TypePtr t, __int128 number,
	                                            ASTNode const &where ) {
		auto const index = enum_index( t, number );
		fail_if( not index,
		         std::format( "Unexpected value of enum {}", type_name( t ) ) );
		auto literal =
		  daw::make_unique<ASTNodeExpressionValueEnum>( t->identifier, *index );
		literal->line = where.line;
		literal->file = where.file;
		return literal;
	}
	/// FUNCTION ( value AS Enum ) AS String
	///   SWITCH value
	///     CASE Enum.name
	///       RETURN "name"
	///     ...
	ASTNodeStatementFunctionUser *checker::enum_text( TypePtr t ) {
		if( auto it = enum_texts.find( t ); it != enum_texts.end( ) ) {
			return it->second;
		}
		auto const &decl = *t->enum_decl;
		auto const here = impl::location_scope( decl.line, decl.file );
		auto locate = [&]( auto node ) {
			node->line = decl.line;
			node->file = decl.file;
			return node;
		};
		auto f = locate( daw::make_unique<ASTNodeStatementFunctionUser>(
		  "text of " + type_name( t ) ) );
		auto param =
		  locate( daw::make_unique<ASTNodeStatementFunctionParam>( "value" ) );
		param->type =
		  daw::make_unique<ASTNodeExpressionTypeName>( t->identifier, 0U );
		f->params.push_back( std::move( param ) );
		f->result_type =
		  daw::make_unique<ASTNodeExpressionTypeName>( "std.String", 0U );
		auto choose = locate( daw::make_unique<ASTNodeStatementSwitch>(
		  locate( daw::make_unique<ASTNodeIdentifier>( "value" ) ) ) );
		for( std::size_t n = 0; n < decl.values.size( ); ++n ) {
			auto text = locate(
			  daw::make_unique<ASTNodeExpressionValueString>( decl.values[n].name ) );
			text->escaped = false;
			auto body = locate( daw::make_unique<ASTNodeBlock>( ) );
			body->append( locate(
			  daw::make_unique<ASTNodeStatementReturn>( std::move( text ) ) ) );
			auto values = daw::vector<ast::ASTNodeSwitchCaseValuePtr>( );
			values.push_back( locate( daw::make_unique<ASTNodeSwitchCaseValue>(
			  locate( daw::make_unique<ASTNodeExpressionValueEnum>( t->identifier,
			                                                        n ) ) ) ) );
			choose->cases.push_back( locate( daw::make_unique<ASTNodeSwitchCase>(
			  std::move( values ), std::move( body ) ) ) );
		}
		f->body = locate( daw::make_unique<ASTNodeBlock>( ) );
		f->body->append( std::move( choose ) );
		auto *result = f.get( );
		prog.instances.push_back( std::move( f ) );
		enum_texts[t] = result;
		prepare_signature( *result );
		ensure_checked( *result );
		return result;
	}
	/// Sorts a class's members and functions into constructors, the
	/// destructor and member functions
	void checker::collect_class( class_info &ci ) {
		auto const &c = *ci.decl;
		for( auto const &op : c.operators ) {
			auto *f =
			  ast::dyn_cast<ASTNodeStatementFunctionUser>( op->m_func.get( ) );
			fail_if( not f, "Unexpected operator definition" );
			f->owner = &c;
			if( f->name == "as" ) {
				ci.conversions.push_back( f );
			} else if( f->name == "()" ) {
				// Called as a member function named ()
				ci.methods.push_back( f );
			} else {
				( f->name == "[]" ? ci.getters : ci.setters ).push_back( f );
			}
		}
		for( auto const &v : c.variables ) {
			auto const &name = v->identifier->identifier_name;
			if( c.layout == ClassLayout::Variant ) {
				bool const dup =
				  std::any_of( ci.alternatives.begin( ),
				               ci.alternatives.end( ),
				               [&]( auto const *a ) {
					               return a->identifier->identifier_name == name;
				               } );
				fail_if( dup,
				         std::format( "variant {}: alternative {} is declared twice",
				                      c.name,
				                      name ) );
				fail_if( is_me( name ),
				         std::format( "variant {}: self cannot be an alternative name",
				                      c.name ) );
				ci.alternatives.push_back( v.get( ) );
				prog.member_of[v.get( )] = &ci;
				if( not v->is_unit_alternative ) {
					// So that copying, destroying and the analyses see the payloads.
					// find_member does not, as only one of them is there at a time
					ci.members.push_back( v.get( ) );
				}
				continue;
			}
			fail_if( find_member( ci, name ) != nullptr,
			         std::format( "class {}: {} is declared twice", c.name, name ) );
			fail_if(
			  is_me( name ),
			  std::format( "class {}: self cannot be a member name", c.name ) );
			ci.members.push_back( v.get( ) );
			prog.member_of[v.get( )] = &ci;
		}
		if( c.invariant_fn ) {
			c.invariant_fn->owner = &c;
			auto const here =
			  impl::location_scope( c.invariant_fn->line, c.invariant_fn->file );
			fail_if(
			  c.layout == ClassLayout::Union,
			  std::format( "class {}: a layout union class cannot have an invariant",
				             c.name ) );
			// C code writes their memory, where nothing checks it
			fail_if(
			  c.layout == ClassLayout::C,
			  std::format( "class {}: a layout c class cannot have an invariant",
				             c.name ) );
		}
		for( auto const &fn : c.functions ) {
			auto *f = ast::dyn_cast<ASTNodeStatementFunctionUser>( fn.get( ) );
			fail_if( not f, "Unexpected member function" );
			f->owner = &c;
			if( f->name == c.name ) {
				fail_if( c.layout == ClassLayout::Variant,
				         std::format( "variant {} cannot declare constructors; "
				                      "construct alternatives with {}.Name",
				                      c.name,
				                      c.name ) );
				f->is_constructor = true;
				fail_if(
				  static_cast<bool>( f->result_type ),
				  std::format( "class {}: a constructor has no result type", c.name ) );
				ci.constructors.push_back( f );
			} else if( f->name.starts_with( '~' ) ) {
				fail_if(
				  c.layout == ClassLayout::Variant,
				  std::format( "variant {} cannot declare a destructor", c.name ) );
				f->is_destructor = true;
				fail_if(
				  ci.destructor != nullptr,
				  std::format( "class {} has more than one destructor", c.name ) );
				fail_if(
				  static_cast<bool>( f->result_type ),
				  std::format( "class {}: a destructor has no result type", c.name ) );
				ci.destructor = f;
			} else {
				fail_if( f->is_implicit,
				         std::format( "class {}: implicit only applies to a "
				                      "constructor or operator as, not function {}",
				                      c.name,
				                      f->name ) );
				fail_if(
				  std::any_of( ci.alternatives.begin( ),
				               ci.alternatives.end( ),
				               [&]( auto const *a ) {
					               return a->identifier->identifier_name == f->name;
				               } ),
				  std::format( "variant {}: {} is both an alternative and a function",
					             c.name,
				               f->name ) );
				fail_if( find_member( ci, f->name ) != nullptr,
				         std::format( "class {}: {} is both a member variable and a "
				                      "member function",
				                      c.name,
				                      f->name ) );
				ci.methods.push_back( f );
			}
		}
	}
	/// After the signatures are known: the copy and default constructors
	void checker::classify_constructors( class_info &ci ) {
		if( ci.constructors.empty( ) ) {
			ci.has_default_constructor = true;
			return;
		}
		for( auto *f : ci.constructors ) {
			if( missing_names.contains( f ) ) {
				continue;
			}
			// A constructor that takes just the class is its copy constructor,
			// which only classes that cannot otherwise be copied have
			if( f->params.size( ) == 1 and f->params[0]->type and
			    f->params[0]->checked_type == ci.type ) {
				fail_if( f->is_implicit,
				         std::format( "class {}: a copy constructor cannot be implicit",
				                      ci.decl->name ) );
				fail_if( ci.copy_constructor,
				         std::format( "class {} has more than one copy constructor",
				                      ci.decl->name ) );
				fail_if(
				  static_cast<bool>( f->where ),
				  std::format( "class {}: a copy constructor cannot have a where",
					             ci.decl->name ) );
				ci.copy_constructor = f;
				continue;
			}
			if( f->is_implicit ) {
				fail_if( not accepts_count( *f, 1 ) or f->params.empty( ) or
				           f->params[0]->is_mutable or not f->params[0]->type or
				           not f->type_params.empty( ),
				         std::format( "class {}: an implicit constructor must take one "
				                      "typed non-mutable parameter",
				                      ci.decl->name ) );
			}
			fail_if(
			  f->where and accepts_count( *f, 0 ),
			  std::format(
			    "class {}: a constructor that takes no arguments cannot have a where",
			    ci.decl->name ) );
			if( accepts_count( *f, 0 ) ) {
				fail_if( ci.has_default_constructor,
				         std::format( "class {} has more than one constructor that "
				                      "takes no arguments",
				                      ci.decl->name ) );
				ci.has_default_constructor = true;
				ci.default_constructor = f;
			}
		}
	}
	/// Whether objects of type t can be copied.  A Handle itself can, in
	/// UNSAFE code; it is the classes holding one that cannot
	bool checker::type_copyable( TypePtr t ) {
		if( is_array( t ) or is_fixed_array( t ) ) {
			return type_copyable( prog.types.element_of( t ) );
		}
		auto *c = class_of( t );
		return not c or compute_copyable( *c );
	}
	/// Why an object of type t cannot be given to another thread, or empty
	/// when it can.  An object is only ever in one place, so it is what a
	/// Handle refers to that two threads could share: a Handle on its own,
	/// or an object whose copies refer to the same thing
	std::string checker::not_sendable( TypePtr t, std::set<TypePtr> &seen ) {
		if( is_array( t ) or is_fixed_array( t ) ) {
			return not_sendable( prog.types.element_of( t ), seen );
		}
		if( is_handle( t ) ) {
			return "a Handle can refer to what another thread uses";
		}
		auto *ci = class_of( t );
		if( not ci or not seen.insert( t ).second ) {
			return { };
		}
		if( ci->is_view ) {
			return "a View cannot leave the function that made it";
		}
		if( function_values.contains( t ) ) {
			// Which callables it can hold is not known until checking is done
			return "a std.Function cannot be sent to another thread";
		}
		ensure_members_for_construction( *ci );
		// UNSAFE SENDABLE speaks for the class's own Handles.  Its other members,
		// such as those of a generic class's types, still have to be sendable
		if( ci->copy_constructor and not ci->decl->is_sendable ) {
			return std::format(
			  "{} has a copy constructor, so its copies can share what its Handle "
			  "refers to",
			  type_name( t ) );
		}
		for( auto const &c : ci->captures ) {
			if( auto why = not_sendable( c.decl->checked_type, seen );
			    not why.empty( ) ) {
				return std::format( "it captures {}: {}", c.decl->name, why );
			}
		}
		for( auto const *m : ci->members ) {
			// A class that holds a Handle and cannot be copied is its only owner
			auto const mt = m->checked_type;
			if( not mt or is_handle( prog.types.innermost( mt ) ) ) {
				continue;
			}
			if( auto why = not_sendable( mt, seen ); not why.empty( ) ) {
				return std::format( "its member {} cannot be sent: {}",
				                    m->identifier->identifier_name,
				                    why );
			}
		}
		return { };
	}
	/// A class that holds a Handle, or a member that cannot be copied, can
	/// only be moved, unless it has a copy constructor
	bool checker::compute_copyable( class_info &ci ) {
		auto &state = copyable_states[&ci];
		if( state == CheckState::Done ) {
			return ci.copyable;
		}
		if( ci.is_view ) {
			ci.copyable = true;
			state = CheckState::Done;
			return true;
		}
		if( state == CheckState::InProgress ) {
			// Through an array or a Box of itself; whether it can be copied is up
			// to its other members
			copyable_assumed = true;
			return true;
		}
		state = CheckState::InProgress;
		++copyable_depth;
		if( member_states[&ci] == CheckState::NotStarted ) {
			ensure_members( ci );
		}
		for( auto const *m : ci.members ) {
			auto const mt = m->checked_type;
			if( not mt ) {
				// Still being checked
				copyable_assumed = true;
				continue;
			}
			auto const &member = m->identifier->identifier_name;
			if( is_handle( prog.types.innermost( mt ) ) ) {
				ci.not_copyable_reason =
				  std::format( "its member {} is a Handle", member );
			} else if( not type_copyable( mt ) ) {
				ci.not_copyable_reason =
				  std::format( "its member {} cannot be copied", member );
			}
			if( not ci.not_copyable_reason.empty( ) ) {
				break;
			}
		}
		for( auto const &c : ci.captures ) {
			if( ci.not_copyable_reason.empty( ) and
			    not type_copyable( c.decl->checked_type ) ) {
				ci.not_copyable_reason =
				  std::format( "it has {}, which cannot be copied", c.decl->name );
			}
		}
		--copyable_depth;
		// That it can be copied is only certain once nothing it depends on is
		// still being worked out
		bool const certain =
		  not ci.not_copyable_reason.empty( ) or not copyable_assumed or
		  ( copyable_depth == 0 and member_states[&ci] == CheckState::Done );
		if( copyable_depth == 0 ) {
			copyable_assumed = false;
		}
		if( ci.copy_constructor ) {
			fail_if(
			  certain and ci.not_copyable_reason.empty( ),
			  std::format(
			    "class {}: only a class that cannot otherwise be copied, as it "
			    "holds a Handle, has a copy constructor.  Copying copies each "
			    "member variable",
			    ci.decl->name ) );
			fail_if( not ci.copy_constructor->is_unsafe,
			         std::format(
			           "class {}: its copy constructor must be unsafe, as it copies "
			           "what a Handle refers to",
			           ci.decl->name ) );
		}
		ci.copyable = ci.not_copyable_reason.empty( ) or ci.copy_constructor;
		state = certain ? CheckState::Done : CheckState::NotStarted;
		return ci.copyable;
	}
	bool checker::compute_needs_destroy( class_info &ci ) {
		if( ci.is_lambda ) {
			// Its copies own copies of the variables
			ci.needs_destroy = not ci.captures.empty( );
			return ci.needs_destroy;
		}
		if( ci.destructor or ci.is_boxed ) {
			ci.needs_destroy = true;
			return true;
		}
		if( member_states[&ci] == CheckState::NotStarted ) {
			ensure_members( ci );
		}
		for( auto const *m : ci.members ) {
			if( not m->checked_type ) {
				// Still being checked
				continue;
			}
			if( is_array( m->checked_type ) ) {
				// An array frees its elements' storage
				ci.needs_destroy = true;
			} else if( auto *mc = class_of( m->checked_type );
			           mc and compute_needs_destroy( *mc ) ) {
				ci.needs_destroy = true;
			}
		}
		return ci.needs_destroy;
	}
	/// The variable an assignable expression refers to: a variable, a
	/// parameter, self, or a member of one of them.  Null otherwise
	ASTNode const *checker::lvalue_root( ASTNodeExpression const &e ) {
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ); id ) {
			// A FOREACH element is an element of the group
			if( auto const *fe =
			      ast::dyn_cast<ASTNodeStatementLoopForEach>( id->declaration );
			    fe and fe->group_is_variable ) {
				return lvalue_root( *fe->group );
			}
			// A lib variable is only read
			if( ast::dyn_cast<ASTNodeStatementDeclare>( id->declaration ) ) {
				return nullptr;
			}
			return id->declaration;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e );
		    m ) {
			return lvalue_root( *m->object );
		}
		if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( &e );
		    ix and not ix->created_element ) {
			return lvalue_root( *ix->target );
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return lvalue_root( *b->expression );
		}
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e );
		    r and r->query == "value" ) {
			return r;
		}
		return nullptr;
	}
	/// The CONST that an assignable expression is part of, through the
	/// elements of FOREACH loops over it, or null
	ASTNodeStatementConst const *
	checker::constant_root( ASTNodeExpression const &e ) {
		auto const *root = lvalue_root( e );
		while( auto const *fe =
		         ast::dyn_cast<ASTNodeStatementLoopForEach>( root ) ) {
			root = lvalue_root( *fe->group );
		}
		return ast::dyn_cast<ASTNodeStatementConst>( root );
	}
	/// Whether an assignable expression is an element of an array, or a
	/// member of one, whose storage moves when the array changes size
	bool checker::through_index( ASTNodeExpression const &e ) {
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ); id ) {
			if( auto const binding = ast::as_payload_binding( id->declaration );
			    binding.source ) {
				return through_index( *binding.source );
			}
			// The element of a class is a copy that is written back, so only
			// array elements refer into storage
			auto const *fe =
			  ast::dyn_cast<ASTNodeStatementLoopForEach>( id->declaration );
			return fe and not fe->getter;
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e );
		    m ) {
			return through_index( *m->object );
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return through_index( *b->expression );
		}
		if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( &e ); ix ) {
			return not ix->created_element and not ix->getter and not ix->assigned;
		}
		return false;
	}
	TypePtr checker::check_construct( ASTNodeExpressionFunctionCall &call,
	                                  class_info &ci ) {
		call.constructs = true;
		take_type_args( call.params, call.type_args );
		auto args = std::vector<ASTNodeExpression *>( );
		for( auto &p : call.params ) {
			args.push_back( p.get( ) );
		}
		bool memberwise = false;
		(void)resolve_constructor(
		  ci, args, call.target, call.type_args, &memberwise );
		call.is_memberwise = memberwise;
		if( call.target ) {
			apply_implicit_conversions( call.params, *call.target );
		} else if( call.is_memberwise ) {
			for( std::size_t n = 0; n < ci.members.size( ); ++n ) {
				(void)apply_implicit_conversion(
				  call.params[n], ci.members[n]->checked_type, false );
			}
		}
		return ci.type;
	}
	/// The constructor that makes a ci from args, in target.  Returns
	/// whether it is the implicit copy, for which target is null.  target is
	/// also null for the implicit constructor of a class that declares none
	bool checker::resolve_constructor(
	  class_info &ci, std::vector<ASTNodeExpression *> const &args,
	  ASTNodeStatementFunctionUser const *&target,
	  daw::vector<ast::TypeArgument> const &type_args, bool *memberwise ) {
		ensure_members_for_construction( ci );
		target = nullptr;
		if( memberwise ) {
			*memberwise = false;
		}
		if( args.size( ) == 1 and type_args.empty( ) and
		    not is_untyped_literal( *args[0] ) and
		    check_expr( *args[0], nullptr ) == ci.type ) {
			// The implicit copy
			return true;
		}
		if( ci.decl != nullptr and ci.decl->layout == ClassLayout::Variant ) {
			ensure_members( ci );
			fail_if( not args.empty( ) or not type_args.empty( ),
			         std::format( "A variant is made by naming an alternative: "
			                      "{}.Name or {}.Name( value )",
			                      ci.decl->name,
			                      ci.decl->name ) );
			fail_if(
			  not ci.has_default_constructor,
			  std::format( "variant {} needs an alternative, as its first one, {}, "
				             "has no default value",
			               ci.decl->name,
			               ci.alternatives.front( )->identifier->identifier_name ) );
			return false;
		}
		if( ci.constructors.empty( ) ) {
			if( memberwise and not args.empty( ) and type_args.empty( ) and
			    not ci.is_lambda and not ci.is_dispatch_table and not ci.maybe and
			    not ci.is_boxed and ci.decl != nullptr and
			    ci.decl->layout != ClassLayout::Union and not ci.members.empty( ) and
			    args.size( ) == ci.members.size( ) and
			    std::all_of( ci.members.begin( ),
			                 ci.members.end( ),
			                 []( ASTNodeStatementVar const *m ) {
				                 return m->access != Access::Private;
			                 } ) ) {
				for( std::size_t n = 0; n < ci.members.size( ); ++n ) {
					auto const mt = ci.members[n]->checked_type;
					auto const given = check_expr( *args[n], mt );
					if( not implicitly_convertible( given, mt ) and
					    not views_as( given, mt ) and
					    not can_user_implicitly_convert( given, mt ) ) {
						require_convertible(
						  given,
						  mt,
						  std::format( "Argument {} ({}) of {}()",
						               n + 1,
						               ci.members[n]->identifier->identifier_name,
						               ci.decl->name ) );
					}
				}
				*memberwise = true;
				return false;
			}
			fail_if(
			  not args.empty( ) or not type_args.empty( ),
			  std::format( "class {} declares no constructors, so it is made with "
				             "no arguments",
			               ci.decl->name ) );
			return false;
		}
		auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
		auto not_deduced = std::string( );
		for( auto *f : ci.constructors ) {
			if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
				candidates.push_back( c );
			}
		}
		auto const count = args.size( ) + type_args.size( );
		if( candidates.empty( ) ) {
			explain_type_arguments(
			  ci.decl->name, ci.constructors, count, type_args );
			fail_if( not not_deduced.empty( ), not_deduced );
		}
		fail_if( candidates.empty( ),
		         std::format( "class {} has no constructor taking {} argument{}",
		                      ci.decl->name,
		                      count,
		                      count == 1 ? "" : "s" ) );
		auto *constructor =
		  resolve_among( ci.decl->name, "constructor", candidates, args, nullptr );
		check_access( constructor->access,
		              ci,
		              std::format( "This constructor of {}", ci.decl->name ) );
		target = specialize( *constructor, args );
		return false;
	}
	/// A call of a member function, on an object or on self
	ASTNodeStatementFunctionUser *
	checker::resolve_method( class_info &ci, std::string const &name,
	                         std::vector<ASTNodeExpression *> const &args,
	                         daw::vector<ast::TypeArgument> const &type_args ) {
		auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
		auto named = std::vector<ASTNodeStatementFunctionUser *>( );
		auto not_deduced = std::string( );
		for( auto *f : ci.methods ) {
			if( f->name != name ) {
				continue;
			}
			named.push_back( f );
			if( auto *c = candidate( *f, args, type_args, not_deduced ); c ) {
				candidates.push_back( c );
			}
		}
		auto const count = args.size( ) + type_args.size( );
		fail_if( find_member( ci, name ) != nullptr,
		         std::format( "{} is a member variable of class {}, not a function",
		                      name,
		                      ci.decl->name ) );
		if( candidates.empty( ) ) {
			explain_type_arguments(
			  ci.decl->name + "." + name, named, count, type_args );
			fail_if( not not_deduced.empty( ), not_deduced );
		}
		fail_if( candidates.empty( ),
		         std::format( "There is no function {}.{} taking {} argument{}",
		                      ci.decl->name,
		                      name,
		                      count,
		                      count == 1 ? "" : "s" ) );
		auto *target = resolve_among(
		  ci.decl->name + "." + name, "function", candidates, args, nullptr );
		check_access( target->access,
		              ci,
		              std::format( "function {}.{}", ci.decl->name, name ) );
		return specialize( *target, args );
	}
} // namespace daw::basically::check::detail
