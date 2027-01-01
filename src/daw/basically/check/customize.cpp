// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

#include "daw/basically/ast/pack_expansion.h"

/// Customization points: a CUSTOMIZABLE CLASS is a generic CLASS, and a
/// CUSTOMIZE block takes its place for some types.  The copy made for those
/// types has the block's members, and those of the point that the block does
/// not have
namespace daw::basically::check::detail {
	namespace {
		std::string const &var_name( ASTNodeStatementVar const &v ) {
			return v.identifier->identifier_name;
		}

		std::string const &alias_name( ASTNodeStatementAlias const &a ) {
			return a.identifier->identifier;
		}

		/// Whether the type as written names one of the block's ( of ... )
		bool names_param( ASTNodeStatementClass const &block,
		                  ASTNodeExpressionTypeName const &t ) {
			if( std::ranges::find( block.type_params, t.identifier ) !=
			    block.type_params.end( ) ) {
				return true;
			}
			if( t.element and names_param( block, *t.element ) ) {
				return true;
			}
			return std::ranges::any_of( t.type_args, [&]( auto const &a ) {
				return names_param( block, *a );
			} );
		}

		bool is_private( Access a ) {
			return a == Access::Private;
		}

		/// What the class calls name, or empty when nothing
		std::string_view kind_of( ASTNodeStatementClass const &c,
		                          std::string_view name ) {
			if( std::any_of(
			      c.variables.begin( ), c.variables.end( ), [&]( auto const &v ) {
				      return var_name( *v ) == name;
			      } ) ) {
				return "a variable";
			}
			if( std::any_of(
			      c.functions.begin( ), c.functions.end( ), [&]( auto const &f ) {
				      return f->name == name;
			      } ) ) {
				return "a function";
			}
			if( std::any_of(
			      c.aliases.begin( ), c.aliases.end( ), [&]( auto const &a ) {
				      return alias_name( *a ) == name;
			      } ) ) {
				return "an alias";
			}
			if( std::any_of(
			      c.constants.begin( ), c.constants.end( ), [&]( auto const &k ) {
				      return k->name == name;
			      } ) ) {
				return "a const";
			}
			return { };
		}

		ASTNodeStatementFunctionUser const &
		user_function( ASTNodeStatementFunction const &f ) {
			return dynamic_cast<ASTNodeStatementFunctionUser const &>( f );
		}

		/// A type as written, with some of its names replaced
		std::string
		renamed( std::string_view text,
		         std::map<std::string, std::string, std::less<>> const &names ) {
			auto result = std::string( );
			auto word = std::string( );
			auto const take = [&] {
				auto const it = names.find( word );
				result += it == names.end( ) ? word : it->second;
				word.clear( );
			};
			for( char const c : text ) {
				auto const u = static_cast<unsigned char>( c );
				if( std::isalnum( u ) or c == '_' or c == '.' or c == '\'' or
				    u >= 0x80U ) {
					word += c;
					continue;
				}
				take( );
				result += c;
			}
			take( );
			return result;
		}
	} // namespace

	/// Moves the CUSTOMIZE blocks out of the program, as each is only part of
	/// the copies of its point
	void checker::take_customizations( ASTNodeBlock &root ) {
		auto kept = daw::vector<ast::ASTNodePtr>( );
		for( auto &item : root.body ) {
			auto *c = ast::dyn_cast<ASTNodeStatementClass>( item.get( ) );
			if( not c or not c->customizes ) {
				kept.push_back( std::move( item ) );
				continue;
			}
			(void)item.release( );
			for( auto const &a : c->aliases ) {
				class_alias_names.insert( a->identifier->identifier );
			}
			auto block = customization{ };
			block.node = daw::unique_ptr<ASTNodeStatementClass>( c );
			customizations.push_back( std::move( block ) );
		}
		root.body = std::move( kept );
		// An alternative's name is a type's, so nothing else can have it
		for( std::size_t n = 0; n < customizations.size( ); ++n ) {
			auto const &c = *customizations[n].node;
			if( not c.is_alternative ) {
				continue;
			}
			auto const here = impl::location_scope( c.line, c.file );
			bool const taken = std::any_of(
			  root.body.begin( ), root.body.end( ), [&]( auto const &other ) {
				  if( auto const *k =
					      ast::dyn_cast<ASTNodeStatementClass>( other.get( ) );
					    k ) {
					  return k->name == c.name;
				  }
				  if( auto const *e =
					      ast::dyn_cast<ASTNodeStatementEnum>( other.get( ) );
					    e ) {
					  return e->name == c.name;
				  }
				  if( auto const *a =
					      ast::dyn_cast<ASTNodeStatementAlias>( other.get( ) );
					    a ) {
					  return alias_name( *a ) == c.name;
				  }
				  if( auto const *f =
					      ast::dyn_cast<ASTNodeStatementFunction>( other.get( ) );
					    f ) {
					  return f->name == c.name;
				  }
				  return false;
			  } );
			fail_if( taken or not alternatives.emplace( c.name, n ).second,
			         std::format( "{} is already declared", c.name ) );
		}
	}

	std::string checker::block_label( ASTNodeStatementClass const &block,
	                                  std::string_view with ) const {
		if( block.is_alternative ) {
			return std::format( "customized for {} at {}",
			                    block.customizes->display_name( ),
			                    line_name( block.line, block.file ) );
		}
		return std::format( "customized at {}{}{}",
		                    line_name( block.line, block.file ),
		                    with.empty( ) ? "" : " with ",
		                    with );
	}

	/// The types that a block is for, worked out when its point is first used
	void checker::resolve_customization( customization &block ) {
		if( block.resolved or block.resolving ) {
			return;
		}
		auto &target = *block.node->customizes;
		auto const here =
		  impl::location_scope( block.node->line, block.node->file );
		auto const found = generic_classes.find( target.identifier );
		fail_if( found == generic_classes.end( ) or
		           not found->second->is_customizable,
		         std::format( "customize {}: {} is not a customizable class",
		                      target.identifier,
		                      target.identifier ) );
		auto const &point = *found->second;
		fail_if( target.type_args.size( ) != point.type_params.size( ),
		         std::format( "customize {}: it takes {} type{}, not {}",
		                      point.name,
		                      point.type_params.size( ),
		                      point.type_params.size( ) == 1 ? "" : "s",
		                      target.type_args.size( ) ) );
		if( not block.node->type_params.empty( ) ) {
			// Its types are only known where it is matched
			block.resolving = true;
			auto used = std::set<std::string>( );
			for( auto const &a : target.type_args ) {
				check_type_pattern( *block.node, *a, used );
			}
			for( auto const &name : block.node->type_params ) {
				fail_if( not used.contains( name ),
				         std::format( "customize {}: {} is in ( of ... ) but not in "
				                      "the types that it is for",
				                      point.name,
				                      name ) );
			}
			block.resolving = false;
			block.resolved = true;
			return;
		}
		block.resolving = true;
		auto *saved = std::exchange( ctx, nullptr );
		auto const *saved_bindings = std::exchange( outer_bindings, nullptr );
		auto const *saved_class = std::exchange( outer_class, nullptr );
		auto saved_owner = std::exchange( const_owner, std::string( ) );
		auto types = std::vector<TypePtr>( );
		for( std::size_t n = 0; n < target.type_args.size( ); ++n ) {
			auto argument = clone_node( target.type_args[n] );
			if( is_number_param( point.number_params, point.type_params[n] ) ) {
				types.push_back( number_argument(
				  *argument,
				  std::format( "{} of {}", point.type_params[n], point.name ) ) );
			} else {
				types.push_back( resolve_type( *argument ) );
			}
			// What it refers to is kept, as types can point into it
			alias_nodes.push_back( std::move( argument ) );
		}
		ctx = saved;
		outer_bindings = saved_bindings;
		outer_class = saved_class;
		const_owner = std::move( saved_owner );
		block.types = std::move( types );
		block.resolving = false;
		block.resolved = true;
	}

	/// The block for a point and types, or null.  One for exactly those types
	/// is chosen over a generic one
	ASTNodeStatementClass const *
	checker::find_customization( ASTNodeStatementClass const &point,
	                             std::vector<TypePtr> const &types ) {
		ASTNodeStatementClass const *result = nullptr;
		auto generic = std::vector<ASTNodeStatementClass const *>( );
		auto const shown = [&] {
			auto text = std::string( );
			for( auto const t : types ) {
				text += ( text.empty( ) ? "" : ", " ) +
				        ( t->number ? t->identifier : type_name( t ) );
			}
			return std::format( "{}( of {} )", point.name, text );
		};
		for( auto &block : customizations ) {
			if( block.node->is_alternative or
			    block.node->customizes->identifier != point.name ) {
				continue;
			}
			resolve_customization( block );
			if( not block.resolved ) {
				continue;
			}
			if( not block.node->type_params.empty( ) ) {
				if( match_customization( *block.node, types ) ) {
					generic.push_back( block.node.get( ) );
				}
				continue;
			}
			if( block.types != types ) {
				continue;
			}
			if( result ) {
				auto const here =
				  impl::location_scope( block.node->line, block.node->file );
				fail( std::format( "{} is customized twice, here and at {}",
				                   shown( ),
				                   line_name( result->line, result->file ) ) );
			}
			result = block.node.get( );
		}
		if( result or generic.empty( ) ) {
			return result;
		}
		if( generic.size( ) > 1U ) {
			fail(
			  std::format( "{} is matched by two generic customize blocks, at {} and "
				             "at {}.  Customize it on its own",
			               shown( ),
			               line_name( generic[0]->line, generic[0]->file ),
			               line_name( generic[1]->line, generic[1]->file ) ) );
		}
		return generic.front( );
	}

	void checker::check_type_pattern( ASTNodeStatementClass const &block,
	                                  ASTNodeExpressionTypeName const &pattern,
	                                  std::set<std::string> &used ) {
		auto const here = impl::location_scope( block.line, block.file );
		if( std::ranges::find( block.type_params, pattern.identifier ) !=
		    block.type_params.end( ) ) {
			used.insert( pattern.identifier );
			return;
		}
		if( not names_param( block, pattern ) ) {
			// A type as it is, so a misspelled one is found
			if( not pattern.value ) {
				auto copy = daw::unique_ptr<ASTNodeExpressionTypeName>(
				  static_cast<ASTNodeExpressionTypeName *>(
				    pattern.clone( ).release( ) ) );
				auto *saved = std::exchange( ctx, nullptr );
				(void)resolve_type( *copy );
				ctx = saved;
				alias_nodes.push_back( std::move( copy ) );
			}
			return;
		}
		fail_if( not pattern.extent_exprs.empty( ) or pattern.computed or
		           pattern.outer or pattern.is_signature,
		         std::format( "A generic customize cannot match {} yet",
		                      pattern.display_name( ) ) );
		if( pattern.element ) {
			check_type_pattern( block, *pattern.element, used );
			return;
		}
		if( not pattern.type_args.empty( ) ) {
			if( not generic_classes.contains( pattern.identifier ) ) {
				fail( unknown_name(
				  std::string_view( pattern.identifier ),
				  std::format( "{} is not a generic class, so it takes no ( of ... )",
					             pattern.identifier ) ) );
			}
			for( auto const &a : pattern.type_args ) {
				check_type_pattern( block, *a, used );
			}
		}
	}

	bool
	checker::match_type( ASTNodeStatementClass const &block,
	                     ASTNodeExpressionTypeName const &pattern, TypePtr t,
	                     std::map<std::string, TypePtr, std::less<>> &found ) {
		auto const bind = [&]( std::string const &name, TypePtr to ) {
			bool const number = std::ranges::find( block.number_params, name ) !=
			                    block.number_params.end( );
			if( number != static_cast<bool>( to->number ) ) {
				return false;
			}
			return found.emplace( name, to ).first->second == to;
		};
		bool const is_param =
		  std::ranges::find( block.type_params, pattern.identifier ) !=
		  block.type_params.end( );
		if( not names_param( block, pattern ) ) {
			auto copy = daw::unique_ptr<ASTNodeExpressionTypeName>(
			  static_cast<ASTNodeExpressionTypeName *>(
			    pattern.clone( ).release( ) ) );
			auto *saved = std::exchange( ctx, nullptr );
			auto const wanted =
			  pattern.value
			    ? number_argument( *copy,
			                       std::format( "A number in customize {}",
			                                    block.customizes->identifier ) )
			    : resolve_type( *copy );
			ctx = saved;
			alias_nodes.push_back( std::move( copy ) );
			return wanted == t;
		}
		if( pattern.rank > 0 or pattern.element ) {
			if( t->number or not is_array( t ) or t->rank != pattern.rank ) {
				return false;
			}
			auto const element = prog.types.element_of( t );
			if( pattern.element ) {
				return match_type( block, *pattern.element, element, found );
			}
			return is_param and bind( pattern.identifier, element );
		}
		if( is_param ) {
			return bind( pattern.identifier, t );
		}
		if( t->number or is_array( t ) or is_fixed_array( t ) ) {
			return false;
		}
		auto const *ci = class_of( t );
		auto const it = generic_classes.find( pattern.identifier );
		if( not ci or not ci->decl or it == generic_classes.end( ) or
		    ci->decl->generic != it->second or
		    pattern.type_args.size( ) != it->second->type_params.size( ) ) {
			return false;
		}
		for( std::size_t n = 0; n < pattern.type_args.size( ); ++n ) {
			if( not match_type( block,
			                    *pattern.type_args[n],
			                    ci->decl->type_bindings[n].second,
			                    found ) ) {
				return false;
			}
		}
		return true;
	}

	std::optional<std::vector<std::pair<std::string, TypePtr>>>
	checker::match_customization( ASTNodeStatementClass const &block,
	                              std::vector<TypePtr> const &types ) {
		auto const &target = *block.customizes;
		if( target.type_args.size( ) != types.size( ) ) {
			return std::nullopt;
		}
		auto found = std::map<std::string, TypePtr, std::less<>>( );
		auto const here = impl::location_scope( block.line, block.file );
		for( std::size_t n = 0; n < types.size( ); ++n ) {
			if( not match_type( block, *target.type_args[n], types[n], found ) ) {
				return std::nullopt;
			}
		}
		auto result = std::vector<std::pair<std::string, TypePtr>>( );
		auto key =
		  std::format( "customize {}", static_cast<void const *>( &block ) );
		for( auto const &name : block.type_params ) {
			auto const it = found.find( name );
			if( it == found.end( ) ) {
				return std::nullopt;
			}
			result.emplace_back( name, it->second );
			key += std::format( "|{}", static_cast<void const *>( it->second ) );
		}
		if( block.where ) {
			auto f = daw::make_unique<ASTNodeStatementFunctionUser>( block.name );
			f->line = block.line;
			f->file = block.file;
			f->where = clone_node( block.where );
			f->type_bindings = result;
			if( not unmet_where( *f, { }, key ).empty( ) ) {
				return std::nullopt;
			}
		}
		return result;
	}

	/// Puts the members of a point, and of the block for the types, in copy.
	/// What can be compared as written is checked here, and types later
	void checker::merge_customization(
	  ASTNodeStatementClass const &point, ASTNodeStatementClass const *block,
	  ASTNodeStatementClass &copy, std::string const &full,
	  std::map<std::string, std::string, std::less<>> const &renames,
	  std::function<void( ASTNodeStatementFunction & )> const &prepare ) {
		auto const label =
		  block ? std::format(
		            "In {}, {}", full, block_label( *block, copy.block_with ) )
		        : std::format( "In {}", full );
		auto const fail_at = [&]( ast::ASTNode const &node,
		                          std::string const &message ) {
			auto const here = impl::location_scope( node.line, node.file );
			fail( std::format( "{}: {}", label, message ) );
		};
		auto const missing = [&]( std::string const &what ) {
			if( block ) {
				fail_at( *block, what + " is missing" );
			}
			fail( std::format(
			  "{} has no customize block, which it needs for {}", full, what ) );
		};
		fail_if( not point.whens.empty( ) or
		           ( block and not block->whens.empty( ) ),
		         std::format( "{}: when in a customizable class or customize block "
		                      "is not supported yet",
		                      label ) );
		// The point's members are cloned with its names that the block uses for
		// other types renamed
		auto const point_clone = [&]( auto const &node ) {
			auto const *saved = std::exchange( ast::renaming_types, &renames );
			auto result = clone_node( node );
			ast::renaming_types = saved;
			return result;
		};
		if( block ) {
			// A name stays what the point made it
			auto const same_kind = [&]( std::string const &name,
			                            std::string_view kind,
			                            ast::ASTNode const &node ) {
				auto const in_point = kind_of( point, name );
				if( not in_point.empty( ) and in_point != kind ) {
					fail_at(
					  node,
					  std::format(
					    "{} is {} in {}, not {}", name, in_point, point.name, kind ) );
				}
				if( in_point.empty( ) ) {
					copy.block_only.push_back( name );
				}
			};
			for( auto const &v : block->variables ) {
				same_kind( var_name( *v ), "a variable", *v );
			}
			for( auto const &f : block->functions ) {
				if( f->name.starts_with( '~' ) ) {
					fail_at( *f,
					         "a destructor in a customize block is not supported yet" );
				}
				// One named as the point is, with or without its namespace, or as the
				// alternative is, is meant to construct
				auto const dot = point.name.rfind( '.' );
				if( f->name == point.name or
				    ( dot != std::string::npos and
				      f->name == point.name.substr( dot + 1 ) ) or
				    ( block->is_alternative and f->name == block->name ) ) {
					fail_at( *f,
					         "a constructor in a customize block is not supported yet" );
				}
				same_kind( f->name, "a function", *f );
			}
			for( auto const &a : block->aliases ) {
				same_kind( alias_name( *a ), "an alias", *a );
			}
			for( auto const &k : block->constants ) {
				same_kind( k->name, "a const", *k );
			}
		}
		auto const same_access = [&]( std::string const &name,
		                              Access in_point,
		                              Access in_block,
		                              ast::ASTNode const &node ) {
			if( is_private( in_point ) != is_private( in_block ) ) {
				fail_at( node,
				         std::format( "{} is {} in {}",
				                      name,
				                      is_private( in_point ) ? "private" : "public",
				                      point.name ) );
			}
		};
		// Variables, in the point's order, then the block's own
		for( auto const &v : point.variables ) {
			auto const &name = var_name( *v );
			ASTNodeStatementVar const *replacement = nullptr;
			ASTNodeStatementVarPtr const *chosen = &v;
			if( block ) {
				for( auto const &b : block->variables ) {
					if( var_name( *b ) == name ) {
						replacement = b.get( );
						chosen = &b;
						break;
					}
				}
			}
			if( not replacement ) {
				if( not v->rhs ) {
					missing( "the variable " + name );
				}
				copy.append_variable( point_clone( v ) );
				continue;
			}
			same_access( name, v->access, replacement->access, *replacement );
			if( v->is_readonly != replacement->is_readonly ) {
				fail_at( *replacement,
				         std::format( "{} is {}readonly in {}",
				                      name,
				                      v->is_readonly ? "" : "not ",
				                      point.name ) );
			}
			if( v->is_cache != replacement->is_cache ) {
				fail_at( *replacement,
				         std::format( "{} is {}a cache var in {}",
				                      name,
				                      v->is_cache ? "" : "not ",
				                      point.name ) );
			}
			copy.append_variable( clone_node( *chosen ) );
			copy.replaced_variables.emplace_back( copy.variables.back( ).get( ),
			                                      point_clone( v ) );
		}
		if( block ) {
			for( auto const &b : block->variables ) {
				if( kind_of( point, var_name( *b ) ).empty( ) ) {
					copy.append_variable( clone_node( b ) );
				}
			}
		}
		// Functions: the point's defaults, and each of the block's
		auto taken = std::set<ASTNodeStatementFunction const *>( );
		for( auto const &f : point.functions ) {
			fail_if( f->name == point.name or f->name.starts_with( '~' ),
			         std::format( "{}: constructors and destructors in a "
			                      "customizable class are not supported yet",
			                      label ) );
			auto const &in_point = user_function( *f );
			ASTNodeStatementFunctionPtr const *replacement = nullptr;
			bool named = false;
			if( block ) {
				for( auto const &b : block->functions ) {
					if( b->name != f->name ) {
						continue;
					}
					named = true;
					if( not taken.contains( b.get( ) ) and
					    b->params.size( ) == f->params.size( ) ) {
						replacement = &b;
						break;
					}
				}
			}
			if( not replacement ) {
				if( named ) {
					fail_at( *block,
					         std::format( "{} does not take the parameters it does in {}",
					                      f->name,
					                      point.name ) );
				}
				if( in_point.is_required ) {
					missing( ( in_point.is_macro ? "the macro " : "the function " ) +
					         f->name );
				}
				copy.append_function( point_clone( f ) );
				prepare( *copy.functions.back( ) );
				dynamic_cast<ASTNodeStatementFunctionUser &>( *copy.functions.back( ) )
				  .from_point = true;
				continue;
			}
			auto const &b = *replacement;
			taken.insert( b.get( ) );
			same_access( f->name, f->access, b->access, *b );
			copy.append_function( clone_node( b ) );
			prepare( *copy.functions.back( ) );
			if( f->where ) {
				// The point's applies as if it were written on the block's
				if( b->where ) {
					fail_at(
					  *b,
					  std::format(
					    "{} has a where in {}, which applies to it here.  Leave it out",
					    f->name,
					    point.name ) );
				}
				auto &added = *copy.functions.back( );
				auto names = ast::name_collector( );
				{
					auto *saved = std::exchange( ast::collecting_names, &names );
					(void)f->where->clone( );
					ast::collecting_names = saved;
				}
				auto const keeps = [&]( std::string const &was,
				                        std::string const &now ) {
					if( was != now and
					    std::ranges::find( names.used, was ) != names.used.end( ) ) {
						fail_at( *b,
						         std::format( "{}: the where it has in {} names {}, so "
						                      "call it that here, not {}",
						                      f->name,
						                      point.name,
						                      was,
						                      now ) );
					}
				};
				for( std::size_t n = 0;
				     n < f->type_params.size( ) and n < added.type_params.size( );
				     ++n ) {
					keeps( f->type_params[n], added.type_params[n] );
				}
				for( std::size_t n = 0; n < f->params.size( ); ++n ) {
					keeps( f->params[n]->name, added.params[n]->name );
				}
				added.where = point_clone( f->where );
			}
			auto shadow = point_clone( f );
			prepare( *shadow );
			copy.replaced_functions.emplace_back( copy.functions.back( ).get( ),
			                                      std::move( shadow ) );
		}
		if( block ) {
			for( auto const &b : block->functions ) {
				if( taken.contains( b.get( ) ) ) {
					continue;
				}
				if( not kind_of( point, b->name ).empty( ) ) {
					fail_at( *b,
					         std::format( "{} does not match a declaration in {}, and "
					                      "cannot be an overload of it",
					                      b->name,
					                      point.name ) );
				}
				copy.append_function( clone_node( b ) );
				prepare( *copy.functions.back( ) );
			}
		}
		// Index operators are defaults, unless the block has one of the same name
		auto const append_operator = [&]( ASTNodeStatementOperatorPtr const &op,
		                                  bool from_point ) {
			auto o = daw::make_unique<ASTNodeStatementOperator>(
			  from_point ? point_clone( op->m_func ) : clone_node( op->m_func ),
			  op->m_precedence );
			o->line = op->line;
			o->file = op->file;
			prepare( *o->m_func );
			copy.append_operator( std::move( o ) );
		};
		for( auto const &op : point.operators ) {
			if( not block or std::none_of( block->operators.begin( ),
			                               block->operators.end( ),
			                               [&]( auto const &b ) {
				                               return b->m_func->name ==
				                                      op->m_func->name;
			                               } ) ) {
				append_operator( op, true );
			}
		}
		// ALIASes
		for( auto const &a : point.aliases ) {
			auto const &name = alias_name( *a );
			ASTNodeStatementAliasPtr const *chosen = &a;
			if( block ) {
				for( auto const &b : block->aliases ) {
					if( alias_name( *b ) == name ) {
						same_access( name, a->access, b->access, *b );
						chosen = &b;
						break;
					}
				}
			}
			if( not( *chosen )->aliased_to ) {
				missing( "the alias " + name );
			}
			copy.aliases.push_back( chosen == &a ? point_clone( a )
			                                     : clone_node( *chosen ) );
		}
		// CONSTs, which each copy has its own of
		auto const add_constant = [&]( ASTNodeStatementConstPtr const &from,
		                               bool from_point,
		                               ASTNodeStatementConst const *replaced ) {
			auto k = from_point ? point_clone( from ) : clone_node( from );
			auto const name = full + "." + k->name;
			k->owner = full;
			k->name = name;
			instance_constants[name] = instance_constant{ k.get( ), &copy, replaced };
			copy.constants.push_back( std::move( k ) );
		};
		for( auto const &k : point.constants ) {
			ASTNodeStatementConstPtr const *chosen = &k;
			if( block ) {
				for( auto const &b : block->constants ) {
					if( b->name == k->name ) {
						same_access( k->name, k->access, b->access, *b );
						chosen = &b;
						break;
					}
				}
			}
			if( not( *chosen )->value ) {
				missing( "the const " + k->name );
			}
			ASTNodeStatementConst const *replaced = nullptr;
			if( chosen != &k ) {
				renamed_constants.push_back( point_clone( k ) );
				replaced = renamed_constants.back( ).get( );
			}
			add_constant( *chosen, chosen == &k, replaced );
		}
		if( block ) {
			for( auto const &b : block->constants ) {
				if( kind_of( point, b->name ).empty( ) ) {
					add_constant( b, false, nullptr );
				}
			}
		}
		if( block ) {
			for( auto const &op : block->operators ) {
				append_operator( op, false );
			}
			for( auto const &b : block->aliases ) {
				if( kind_of( point, alias_name( *b ) ).empty( ) ) {
					copy.aliases.push_back( clone_node( b ) );
				}
			}
			for( auto const &a : block->annotations ) {
				copy.annotations.push_back( clone_node( a ) );
			}
			auto lines = std::set<std::string_view>( );
			for( auto const &line : block->member_lines ) {
				auto const &name = var_name( *line );
				if( auto const kind = kind_of( point, name ); not kind.empty( ) ) {
					fail_at(
					  *line,
					         std::format(
					           "{} is {} in {}, so member {} cannot name a member here",
					           name,
					               kind,
					               point.name,
					               name ) );
				}
				if( not kind_of( *block, name ).empty( ) or
				    not lines.insert( name ).second ) {
					fail_at( *line, std::format( "{} is in this block twice", name ) );
				}
				copy.member_lines.push_back( clone_node( line ) );
			}
			if( block->invariant_fn and point.invariant_fn ) {
				fail_at( *block,
				         std::format( "{} already has an invariant", point.name ) );
			}
		}
	}

	/// A block's function has to be declared as the point's is.  Both have
	/// their signatures by now
	void checker::check_replaced_functions( class_info &ci ) {
		auto const &c = *ci.decl;
		for( auto const &[function, shadow_ptr] : c.replaced_functions ) {
			auto &shadow =
			  dynamic_cast<ASTNodeStatementFunctionUser &>( *shadow_ptr );
			auto const &f = user_function( *function );
			auto const here = impl::location_scope( f.line, f.file );
			auto const differs = [&]( std::string const &what ) {
				fail(
				  std::format( "In {}, {}: {} does not match its declaration in {}: {}",
				               c.name,
				               block_label( *c.block, c.block_with ),
				               f.name,
				               c.generic->name,
				               what ) );
			};
			shadow.owner = &c;
			if( f.is_unsafe != shadow.is_unsafe ) {
				differs( "only one of them is unsafe" );
			}
			if( f.is_macro != shadow.is_macro ) {
				differs( "only one of them is a macro" );
			}
			// A generic function's types are only known where it is used, so
			// those are compared as they are written
			bool const generic = f.is_generic( ) or f.takes_types( ) or
			                     shadow.is_generic( ) or shadow.takes_types( );
			if( not generic ) {
				prepare_signature( shadow );
			}
			auto names = std::map<std::string, std::string, std::less<>>( );
			for( auto const &[name, t] : c.type_bindings ) {
				names[name] = type_name( t );
			}
			if( f.type_params.size( ) != shadow.type_params.size( ) ) {
				differs( "it does not have as many types of its own" );
			}
			for( std::size_t n = 0; n < f.type_params.size( ); ++n ) {
				names[shadow.type_params[n]] = f.type_params[n];
			}
			auto const written = [&]( auto const &type ) {
				return type ? renamed( type->display_name( ), names ) : std::string( );
			};
			for( std::size_t n = 0; n < f.params.size( ); ++n ) {
				auto const &a = *f.params[n];
				auto const &b = *shadow.params[n];
				auto const which = std::format( "parameter {} ({})", n + 1, a.name );
				if( a.is_mutable != b.is_mutable or a.by_value != b.by_value ) {
					differs( which + " is mutable in only one of them" );
				}
				if( a.is_readonly != b.is_readonly ) {
					differs( which + " is readonly in only one of them" );
				}
				bool const same =
				  a.is_type == b.is_type and
				  ( generic
				      ? written( a.type ) ==
				          ( b.type ? renamed( b.type->display_name( ), names ) : "" )
				      : a.checked_type == b.checked_type );
				if( not same ) {
					differs( std::format(
					  "{} is not {}",
					  which,
					  b.type ? renamed( b.type->display_name( ), names ) : "untyped" ) );
				}
			}
			// A WHERE the block adds, when all of the types are known, has to be
			// TRUE, or the function would be missing
			if( f.where and not shadow.where and not generic ) {
				auto const why = unmet_where( f, { } );
				fail_if( not why.empty( ),
				         std::format( "In {}, {}: {} {}",
				                      c.name,
				                      block_label( *c.block, c.block_with ),
				                      f.name,
				                      why ) );
			}
			bool const same_result =
			  generic ? written( f.result_type ) == written( shadow.result_type )
			          : static_cast<bool>( f.result_type ) ==
			                static_cast<bool>( shadow.result_type ) and
			              f.checked_result_type == shadow.checked_result_type;
			if( not same_result ) {
				differs( shadow.result_type
				           ? "the result is not " + written( shadow.result_type )
				           : "it has a result" );
			}
		}
	}

	/// A block's variable has the type of the point's
	void checker::check_replaced_variables( class_info &ci ) {
		auto const &c = *ci.decl;
		for( auto const &[variable, shadow] : c.replaced_variables ) {
			auto const here = impl::location_scope( variable->line, variable->file );
			TypePtr t = nullptr;
			if( shadow->type ) {
				t = resolve_type( *shadow->type );
			} else {
				t = check_expr( *shadow->rhs, nullptr );
			}
			fail_if( t != variable->checked_type,
			         std::format( "In {}, {}: {} is {} in {}, not {}",
			                      c.name,
			                      block_label( *c.block, c.block_with ),
			                      variable->identifier->identifier_name,
			                      type_name( t ),
			                      c.generic->name,
			                      type_name( variable->checked_type ) ) );
		}
	}

	/// Each line that names a member is for one of the point's first type
	void checker::resolve_member_lines( class_info &ci ) {
		auto const &c = *ci.decl;
		for( auto const &line : c.member_lines ) {
			if( line->refers_to ) {
				continue;
			}
			auto const here = impl::location_scope( line->line, line->file );
			auto const label = std::format(
			  "In {}, {}", c.name, block_label( *c.block, c.block_with ) );
			auto const t =
			  c.type_bindings.empty( ) ? nullptr : c.type_bindings.front( ).second;
			auto *target = t and not is_array( t ) and not is_fixed_array( t )
			                 ? class_of( t )
			                 : nullptr;
			fail_if(
			  not target or not target->decl or
			    target->decl->layout == ClassLayout::Variant,
			  std::format(
			    "{}: member {} names a member, so the first type has to be a class",
			    label,
			    var_name( *line ) ) );
			ensure_members( *target );
			auto const *member = find_member( *target, var_name( *line ) );
			fail_if( not member,
			         std::format( "{}: {} has no member {}",
			                      label,
			                      type_name( t ),
			                      var_name( *line ) ) );
			// It answers what the member would, but for the annotations
			line->access = member->access;
			line->is_readonly = member->is_readonly;
			line->checked_type = member->checked_type;
			line->refers_to = member;
		}
	}

	TypePtr checker::instantiate_block( customization &block ) {
		resolve_customization( block );
		auto const here =
		  impl::location_scope( block.node->line, block.node->file );
		fail_if( not block.resolved,
		         std::format( "customize {}: the types it is for use it",
		                      block.node->customizes->identifier ) );
		return instantiate_class( block.node->customizes->identifier,
		                          block.types,
		                          block.node->is_alternative ? block.node.get( )
		                                                     : nullptr );
	}

	/// Every block is for a point, and matches it, though nothing uses it
	void checker::instantiate_customizations( ) {
		for( auto &block : customizations ) {
			resolve_customization( block );
			if( not block.node->type_params.empty( ) ) {
				continue;
			}
			auto const here =
			  impl::location_scope( block.node->line, block.node->file );
			auto const t = instantiate_block( block );
			auto &ci = prog.classes.at( t );
			ensure_signed( ci );
			ensure_members( ci );
			resolve_member_lines( ci );
		}
	}

	/// A block's functions are checked though nothing calls them, as a class's
	/// are
	void checker::check_customization_functions( ) {
		for( auto &block : customizations ) {
			if( not block.node->type_params.empty( ) ) {
				continue;
			}
			auto const t = instantiate_block( block );
			auto &ci = prog.classes.at( t );
			for( auto *f : class_functions( ci ) ) {
				if( not f->from_point and not f->is_generic( ) and
				    not f->takes_types( ) and not is_excluded( *f ) and
				    not options->files->is_library( f->file ) ) {
					ensure_checked( *f );
				}
			}
		}
	}

	/// Checks and declares one of a copy's CONSTs, the first time it is asked
	/// for.  Its names are those of its copy, so T is the copy's T
	void checker::check_instance_constant( std::string_view name ) {
		auto const it = instance_constants.find( name );
		if( it == instance_constants.end( ) or globals.find_name( name ) ) {
			return;
		}
		auto &entry = it->second;
		auto &c = *entry.constant;
		auto const here = impl::location_scope( c.line, c.file );
		fail_if( entry.checking,
		         std::format( "const {} stands for itself", c.name ) );
		entry.checking = true;
		auto *saved_ctx = std::exchange( ctx, nullptr );
		auto saved_owner = std::exchange( const_owner, c.owner );
		auto const *saved_bindings =
		  std::exchange( outer_bindings, &entry.owner->type_bindings );
		auto const *saved_class = std::exchange( outer_class, entry.owner );
		auto const saved_defer = std::exchange(
		  defer_evaluation, defer_evaluation or not constants_declared );
		if( auto const *replaced = entry.replaced; replaced ) {
			// The block's has the type of the point's
			TypePtr expected = nullptr;
			if( replaced->type ) {
				alias_nodes.push_back( clone_node( replaced->type ) );
				expected = resolve_type(
				  static_cast<ASTNodeExpressionTypeName &>( *alias_nodes.back( ) ) );
			} else {
				auto value = clone_node( replaced->value );
				expected = check_expr( *value, nullptr );
			}
			if( c.type ) {
				auto const declared = resolve_type( *c.type );
				fail_if( declared != expected,
				         std::format( "In {}: const {} is {} in {}, not {}",
				                      c.owner,
				                      c.name.substr( c.owner.size( ) + 1U ),
				                      type_name( expected ),
				                      entry.owner->generic->name,
				                      type_name( declared ) ) );
			}
			c.type = daw::make_unique<ASTNodeExpressionTypeName>(
			  expected->identifier, expected->rank );
			c.type->line = c.line;
			c.type->file = c.file;
		}
		check_stmt( c );
		defer_evaluation = saved_defer;
		outer_class = saved_class;
		outer_bindings = saved_bindings;
		const_owner = std::move( saved_owner );
		ctx = saved_ctx;
		entry.checking = false;
	}

	/// A default of a point is the same for every block, so it cannot use what
	/// only a block has
	void checker::check_default_can_see( class_info const &ci,
	                                     std::string_view name ) const {
		auto const *decl = ci.is_lambda ? class_around( ) : ci.decl;
		if( not decl or not ctx or not ctx->function->from_point or
		    class_around( ) != decl ) {
			return;
		}
		auto const &c = *decl;
		fail_if(
		  std::find( c.block_only.begin( ), c.block_only.end( ), name ) !=
		    c.block_only.end( ),
		  std::format( "{} does not declare {}, so its functions cannot use it",
		               c.generic->name,
		               name ) );
	}
} // namespace daw::basically::check::detail
