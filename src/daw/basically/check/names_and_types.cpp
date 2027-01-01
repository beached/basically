// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

namespace daw::basically::check::detail {
	// ************************************************************
	// Names and types
	// ************************************************************
	void checker::declare( std::string const &name, ASTNode const *decl ) {
		// _ ignores a value: it declares nothing, so there can be several
		if( name == "_" ) {
			return;
		}
		auto &s = ctx ? ctx->scopes.back( ) : globals;
		fail_if( s.find_name( name ) != nullptr or s.has_alias( name ) or
		           ( not ctx and generic_aliases.contains( name ) ),
		         std::format( "{} is already declared in this scope", name ) );
		s.names.emplace_back( name, decl );
	}
	/// A variable or parameter of the current function
	ASTNode const *checker::find_local( std::string_view name ) const {
		if( ctx ) {
			for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( ); ++it ) {
				if( auto const *d = it->find_name( name ); d ) {
					return d;
				}
			}
		}
		return nullptr;
	}
	/// Whether the prelude's code is being checked.  It does not see the
	/// functions and CONSTs of the program, whose names can be the same as
	/// those the prelude uses.  It does see its operators, such as the < of
	/// what is sorted
	bool checker::in_prelude( ) {
		return impl::error_location.in_prelude( );
	}
	bool checker::in_prelude_file( ASTNode const &n ) {
		return ast::is_system( n.file );
	}
	/// A line, with its file's name when that is not the program's first
	std::string checker::line_name( std::uint32_t line,
	                                ast::SourceFile file ) const {
		if( file == ast::SourceFile::Program ) {
			return std::format( "line {}", line );
		}
		auto const &path = options->files->file( file ).path;
		return std::format(
		  "line {} of {}", line, path.substr( path.find_last_of( '/' ) + 1U ) );
	}
	/// Whether a function or CONST cannot be used by what is being checked.
	/// The prelude's code sees only the prelude's, and a library's not the
	/// program's, whose names are not in the library's namespace.  Libraries
	/// can only name each other's when they import them, as the parser checks
	bool checker::is_hidden( ASTNode const &decl ) const {
		if( in_prelude( ) ) {
			return not ast::is_system( decl.file );
		}
		return options->files->is_library( impl::error_location.file ) and
		       options->files->is_program( decl.file );
	}
	/// Signatures and ALIASes can use CONSTs, so one that they ask for is
	/// checked and declared then, before the others
	void checker::declare_early( std::string_view name ) {
		check_instance_constant( name );
		if( constants_declared or globals.find_name( name ) ) {
			return;
		}
		for( std::size_t n = 0; n < early_limit; ++n ) {
			auto *c = top_constants[n];
			if( c->name != name or constants_checked_early.contains( c ) ) {
				continue;
			}
			constants_checked_early.insert( c );
			auto const here = impl::location_scope( c->line, c->file );
			auto *saved_ctx = std::exchange( ctx, nullptr );
			auto saved_owner = std::exchange( const_owner, std::string( ) );
			auto const *saved_bindings = std::exchange( outer_bindings, nullptr );
			auto const *saved_class = std::exchange( outer_class, nullptr );
			auto const saved_limit = std::exchange( early_limit, n );
			auto const saved_defer = std::exchange( defer_evaluation, true );
			auto const *saved_constant = std::exchange( early_constant, c );
			check_stmt( *c );
			early_constant = saved_constant;
			defer_evaluation = saved_defer;
			early_limit = saved_limit;
			outer_class = saved_class;
			outer_bindings = saved_bindings;
			const_owner = std::move( saved_owner );
			ctx = saved_ctx;
			return;
		}
	}
	std::string_view checker::without_global( std::string_view name ) {
		if( name.starts_with( "global." ) ) {
			name.remove_prefix( 7 );
		}
		return name;
	}
	bool checker::sees_member( class_info const &ci, std::string_view name ) {
		// A lambda sees what the class it is written in does
		auto const *decl = ci.is_lambda ? class_around( ) : ci.decl;
		bool const hidden =
		  decl and ctx and ctx->function->from_point and class_around( ) == decl and
		  std::find( decl->block_only.begin( ), decl->block_only.end( ), name ) !=
		    decl->block_only.end( );
		if( not hidden ) {
			return true;
		}
		if( find_global( name ) or
		    is_function_name( function_alias( std::string( name ) ) ) or
		    find_type( name, 0 ) ) {
			return false;
		}
		check_default_can_see( ci, name );
		return true;
	}
	/// A local, then what the class has, then what is outside it.  The namespaces
	/// around the name were applied by the parser
	checker::found_name checker::lookup( std::string const &name, NameUse use ) {
		using Kind = found_name::Kind;
		auto result = found_name{ };
		auto *ci = current_class( );
		if( use == NameUse::Call ) {
			// Locals and CONSTs that are called are looked for as values first
			if( ci and has_method( *ci, name ) and sees_member( *ci, name ) ) {
				result.kind = Kind::Method;
				result.cls = ci;
			} else if( ci and ci->is_lambda ) {
				if( auto *sc = self_class( );
				    sc and has_method( *sc, name ) and sees_member( *sc, name ) ) {
					result.kind = Kind::CapturedMethod;
					result.cls = sc;
				}
			}
			return result;
		}
		if( auto const *decl = find_local( name ); decl ) {
			result.kind = Kind::Local;
			result.decl = decl;
			return result;
		}
		if( ci and find_member( *ci, name ) and sees_member( *ci, name ) ) {
			result.kind = Kind::Member;
			result.cls = ci;
			result.decl = find_member( *ci, name );
			return result;
		}
		if( auto const *number = number_named( name ); number ) {
			result.kind = Kind::Number;
			result.decl = number;
			return result;
		}
		// In a class, or a CONST or member variable of one, its CONSTs by name.
		// A lambda has those of the class it is written in
		result.owner = ci ? constants_of( *class_around( ) ) : const_owner;
		result.decl = find_global( name );
		if( not result.owner.empty( ) ) {
			// A library's copy of its point can have a CONST of the program's block
			bool const own =
			  ci and instance_constants.contains( result.owner + "." + name );
			if( not own or sees_member( *ci, name ) ) {
				if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>(
				      own ? find_const_of( result.owner, name )
							    : find_global( result.owner + "." + name ) );
				    c ) {
					result.decl = c;
				}
			}
		}
		if( result.decl ) {
			result.kind = Kind::Constant;
		} else if( auto target = function_alias( name );
		           is_function_name( target ) ) {
			result.kind = Kind::Function;
			result.function = std::string( target );
		}
		return result;
	}
	/// A top level CONST
	ASTNode const *checker::find_global( std::string_view name ) {
		declare_early( name );
		name = without_global( name );
		auto const *result = globals.find_name( name );
		if( result and is_hidden( *result ) ) {
			return nullptr;
		}
		if( result ) {
			looked_up.insert( result );
		}
		return result;
	}
	/// One of a class that T stands for.  A library that was given the class
	/// can use it, though it cannot see the program's names
	ASTNode const *checker::find_const_of( std::string const &owner,
	                                       std::string const &name ) {
		declare_early( owner + "." + name );
		auto const *result = globals.find_name( owner + "." + name );
		if( result ) {
			looked_up.insert( result );
		}
		return result;
	}
	/// What a name in ( of ... ) of the class or function being checked stands
	/// for, or null
	TypePtr checker::bound_type( std::string_view name ) const {
		if( auto const *bindings =
		      ctx ? &ctx->function->type_bindings : outer_bindings;
		    bindings ) {
			for( auto const &[n, t] : *bindings ) {
				if( n == name ) {
					return t;
				}
			}
		}
		return nullptr;
	}
	/// The class whose code or members are being checked, which for a lambda
	/// is the class it is in, or null
	ASTNodeStatementClass const *checker::class_around( ) const {
		auto const *result = ctx ? ctx->function->owner : outer_class;
		while( result and result->enclosing ) {
			result = result->enclosing;
		}
		return result;
	}
	/// Whether the code being checked is written in c, and so can use what is
	/// private to it.  A lambda has the access of where it is
	bool checker::written_in( ASTNodeStatementClass const *c ) const {
		return ctx and ( ctx->function->owner == c or class_around( ) == c );
	}
	/// What an ALIAS in a class stands for, or null when it has none called
	/// name.  It is worked out when it is first used, as it can use names that
	/// are declared after it
	TypePtr checker::class_alias( ASTNodeStatementClass const &c,
	                              std::string_view name ) {
		if( not class_alias_names.contains( std::string( name ) ) ) {
			return nullptr;
		}
		// A copy of a CUSTOMIZABLE CLASS has its own, as a block can replace them
		auto const &aliases = c.generic and not c.generic->is_customizable
		                        ? c.generic->aliases
		                        : c.aliases;
		auto const found =
		  std::find_if( aliases.begin( ), aliases.end( ), [&]( auto const &a ) {
			  return a->identifier->identifier == name;
		  } );
		if( found == aliases.end( ) ) {
			return nullptr;
		}
		auto const &alias = **found;
		if( alias.access == Access::Private ) {
			auto const *user = class_around( );
			auto const &from = user ? constants_of( *user ) : const_owner;
			fail_if( from != constants_of( c ),
			         std::format(
			           "alias {} is private to class {}", name, constants_of( c ) ) );
		}
		auto const key = std::pair( &c, &alias );
		if( auto const it = class_aliases.find( key );
		    it != class_aliases.end( ) ) {
			return it->second;
		}
		auto const here = impl::location_scope( alias.line, alias.file );
		struct state_scope {
			checker &self;
			decltype( key ) const &which;
			function_context *context;
			std::vector<std::pair<std::string, TypePtr>> const *bindings;
			ASTNodeStatementClass const *in_class;
			std::string owner;
			bool any;

			~state_scope( ) {
				self.aliases_in_progress.erase( which );
				self.ctx = context;
				self.outer_bindings = bindings;
				self.outer_class = in_class;
				self.const_owner = std::move( owner );
				self.allow_any = any;
			}
		};
		fail_if( not aliases_in_progress.insert( key ).second,
		         std::format( "alias {} of class {} stands for itself",
		                      name,
		                      constants_of( c ) ) );
		auto const saved = state_scope{
		  *this, key, ctx, outer_bindings, outer_class, const_owner, allow_any };
		ctx = nullptr;
		outer_bindings = &c.type_bindings;
		outer_class = &c;
		const_owner = constants_of( c );
		allow_any = false;
		alias_nodes.push_back( clone_node( alias.aliased_to ) );
		auto const result = resolve_type( *alias_nodes.back( ) );
		if( attempts == 0 ) {
			// What std.refl.is_valid asks about can be forgotten, with what it uses
			class_aliases.emplace( key, result );
		}
		return result;
	}
	/// t.name, what the class that t is was given for its name in ( of ... ),
	/// or an ALIAS it has, or null
	TypePtr checker::type_member( TypePtr t, std::string_view name ) {
		auto const *ci = t and not is_array( t ) and not is_fixed_array( t )
		                   ? class_of( t )
		                   : nullptr;
		if( not ci ) {
			return nullptr;
		}
		for( auto const &[n, bound] : ci->decl->type_bindings ) {
			if( n == name ) {
				return bound;
			}
		}
		return class_alias( *ci->decl, name );
	}
	/// An ALIAS that the class being checked has
	TypePtr checker::own_class_alias( std::string_view name ) {
		if( not class_alias_names.contains( std::string( name ) ) ) {
			return nullptr;
		}
		if( auto const *c = class_around( ); c ) {
			return class_alias( *c, name );
		}
		if( const_owner.empty( ) ) {
			return nullptr;
		}
		// In a CONST of a class
		if( auto const it = generic_classes.find( const_owner );
		    it != generic_classes.end( ) ) {
			auto const &aliases = it->second->aliases;
			fail_if( std::any_of( aliases.begin( ),
			                      aliases.end( ),
			                      [&]( auto const &a ) {
				                      return a->identifier->identifier == name;
			                      } ),
			         std::format( "A const of the generic class {} is the same for "
			                      "all of its types, so it "
			                      "cannot use {}",
			                      const_owner,
			                      name ) );
			return nullptr;
		}
		for( auto const &[t, ci] : prog.classes ) {
			if( t->identifier == const_owner ) {
				return class_alias( *ci.decl, name );
			}
		}
		return nullptr;
	}
	/// Class.Name or Class.Name.Other, for ALIASes in classes, or null
	TypePtr checker::dotted_class_alias( std::string_view name ) {
		auto const dot = name.rfind( '.' );
		if( dot == std::string_view::npos or
		    not class_alias_names.contains(
		      std::string( name.substr( dot + 1 ) ) ) ) {
			return nullptr;
		}
		auto const owner = name.substr( 0, dot );
		if( auto const it = generic_classes.find( std::string( owner ) );
		    it != generic_classes.end( ) ) {
			auto const &aliases = it->second->aliases;
			if( std::none_of( aliases.begin( ), aliases.end( ), [&]( auto const &a ) {
				    return a->identifier->identifier == name.substr( dot + 1 );
			    } ) ) {
				return nullptr;
			}
		}
		return type_member( find_type( owner, 0 ), name.substr( dot + 1 ) );
	}
	/// T.U, what the class that T is was given for its U, or an ALIAS it has,
	/// or null
	TypePtr checker::bound_argument( std::string_view name ) {
		auto dot = name.find( '.' );
		auto t = dot == std::string_view::npos
		           ? nullptr
		           : bound_type( name.substr( 0, dot ) );
		while( t and dot != std::string_view::npos ) {
			name.remove_prefix( dot + 1 );
			dot = name.find( '.' );
			t = type_member( t, name.substr( 0, dot ) );
		}
		return t;
	}
	TypePtr checker::find_alias( std::string_view name ) {
		if( ctx ) {
			for( auto it = ctx->scopes.rbegin( ); it != ctx->scopes.rend( ); ++it ) {
				if( auto t = it->find_alias( name ); t ) {
					return t;
				}
			}
		}
		if( auto const t = bound_argument( name ); t ) {
			return t;
		}
		// The types a copy of a function was made for
		if( auto const *bindings =
		      ctx ? &ctx->function->type_bindings : outer_bindings;
		    bindings ) {
			for( auto const &[n, t] : *bindings ) {
				if( n == name ) {
					return t;
				}
			}
		}
		if( auto const t = own_class_alias( name ); t ) {
			return t;
		}
		return globals.find_alias( name );
	}
	/// The highest, or lowest, value of an integer type
	ASTNodeStatementConst const *checker::integer_limit( TypePtr t,
	                                                     bool highest ) {
		auto &result = integer_limits[{ t, highest }];
		if( not result ) {
			auto const info = get_type_info( t );
			bool const is_signed = info.kind == TypeKind::SignedInteger;
			// 2^( bits - 1 ), which is the magnitude of the lowest signed value
			auto const top = daw::uint128_t{ 1 } << ( info.bits - 1U );
			auto const where = ASTNodeExpressionTypeName( t->identifier );
			auto literal = unsigned_literal(
			  highest     ? ( is_signed ? top - 1U : ( top - 1U ) + top )
			  : is_signed ? top
			              : daw::uint128_t{ 0 },
			  where );
			if( is_signed and not highest ) {
				literal = daw::make_unique<ASTNodeExpressionOperatorCall>(
				  "-", 0U, std::move( literal ) );
			}
			(void)check_expr( *literal, t );
			auto c = daw::make_unique<ASTNodeStatementConst>(
			  type_name( t ) + ( highest ? ".Max" : ".Min" ), std::move( literal ) );
			c->file = ast::SourceFile::Prelude;
			result = c.get( );
			prog.number_constants.push_back( std::move( c ) );
		}
		return result;
	}
	/// The CONST of a name in ( of ... ) that stands for a number, of T.N, or
	/// that T's class has, or null
	ASTNodeStatementConst const *
	checker::number_named( std::string const &name ) {
		if( auto const t = find_alias( name ); t ) {
			return t->number;
		}
		auto const dot = name.rfind( '.' );
		auto const owner_name =
		  dot == std::string::npos ? std::string( ) : name.substr( 0, dot );
		auto t = owner_name.empty( ) ? nullptr : bound_type( owner_name );
		if( not t and not owner_name.empty( ) ) {
			t = bound_argument( owner_name );
		}
		if( not t and not owner_name.empty( ) ) {
			t = own_class_alias( owner_name );
		}
		if( not t and not owner_name.empty( ) ) {
			t = dotted_class_alias( owner_name );
		}
		if( not t and not owner_name.empty( ) ) {
			// An ALIAS of a copy of a CUSTOMIZABLE CLASS
			if( auto const aliased = find_alias( owner_name );
			    aliased and not aliased->number ) {
				auto const *ci = class_of( aliased );
				if( ci and ci->decl->generic and ci->decl->generic->is_customizable ) {
					t = aliased;
				}
			}
		}
		auto const last =
		  dot == std::string::npos ? std::string( ) : name.substr( dot + 1 );
		bool const is_limit = last == "Max" or last == "Min";
		if( not t and is_limit ) {
			// Int32.Max, or that of an ALIAS of it
			t = find_type( owner_name, 0 );
			if( t and is_enum( t ) and t->identifier == owner_name ) {
				return nullptr;
			}
			if( auto const *ci = t ? class_of( t ) : nullptr;
			    ci and constants_of( *ci->decl ) == owner_name ) {
				return nullptr;
			}
		}
		if( not t ) {
			return nullptr;
		}
		if( is_limit and is_integer( t ) ) {
			return integer_limit( t, last == "Max" );
		}
		fail_if( is_enum( t ) and find_const_of( t->identifier, last ),
		         std::format( "{0} is another name for enum {1}, whose values are "
		                      "only named with its own: use "
		                      "{1}.{2}",
		                      owner_name,
		                      type_name( t ),
		                      last ) );
		if( auto *ci = class_of( t ); ci and not is_array( t ) ) {
			// T.name, a CONST of the class that T is
			auto const owner = constants_of( *ci->decl );
			if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>(
			      find_const_of( owner, name.substr( dot + 1 ) ) );
			    c ) {
				fail_if(
				  c->access == Access::Private and
				    ( not ctx or not class_around( ) or
						  constants_of( *class_around( ) ) != owner ),
				  std::format( "const {} is private to class {}", c->name, c->owner ) );
				return c;
			}
		}
		fail( std::format( "{} has no number, const or alias called {}",
		                   type_name( t ),
		                   name.substr( dot + 1 ) ) );
	}
	/// What to say of a name that is not found: that it is in std, when std has
	/// it, and otherwise what is given
	std::string checker::unknown_name( std::string_view name,
	                                   std::string otherwise ) {
		// A name the program has is not missing: it is used wrongly.  std.name
		// can also reach it, so this is asked first
		if( name.contains( '.' ) or name.starts_with( "__" ) or
		    generic_classes.contains( std::string( name ) ) or
		    is_function_name( name ) or find_type( name, 0 ) or
		    find_alias( name ) ) {
			return otherwise;
		}
		auto const in_std = std::format( "std.{}", name );
		// std.as_bytes is the compiler's, so there is no declaration of it
		if( in_std == "std.as_bytes" or generic_classes.contains( in_std ) or
		    is_function_name( in_std ) or find_type( in_std, 0 ) or
		    find_alias( in_std ) ) {
			return std::format( "{} is in std: write {}", name, in_std );
		}
		return otherwise;
	}
	/// The type a name refers to, or null when it is not a type
	TypePtr checker::find_type( std::string_view name, unsigned rank ) {
		if( name.ends_with( ']' ) ) {
			// The identifier of an array of arrays, which was checked before
			return prog.types.get( name, rank );
		}
		bool const is_global = name.starts_with( "global." );
		name = without_global( name );
		if( auto aliased =
		      is_global ? globals.find_alias( name ) : find_alias( name );
		    aliased ) {
			if( aliased->number ) {
				return nullptr;
			}
			if( rank == 0 ) {
				return aliased;
			}
			return prog.types.get( aliased->display_name( ), rank );
		}
		if( auto const it = alternatives.find( name ); it != alternatives.end( ) ) {
			// Its copy is made the first time it is named
			auto const t = instantiate_block( customizations[it->second] );
			if( rank == 0 ) {
				return t;
			}
		}
		auto info = type_info{ TypeKind::Boolean, 0 };
		if( builtin_type_info( name, info ) ) {
			return prog.types.get( name, rank );
		}
		for( auto const &[t, ci] : prog.classes ) {
			if( t->identifier == name ) {
				return rank == 0 ? t : prog.types.get( name, rank );
			}
		}
		for( auto const t : prog.enums ) {
			if( t->identifier == name ) {
				return rank == 0 ? t : prog.types.get( name, rank );
			}
		}
		if( auto const t = dotted_class_alias( name ); t ) {
			if( t->number ) {
				return nullptr;
			}
			return rank == 0 ? t : prog.types.get( t->display_name( ), rank );
		}
		if( auto it = ctx or outer_bindings ? generic_classes.end( )
		                                    : generic_classes.find( const_owner );
		    it != generic_classes.end( ) ) {
			auto const &params = it->second->type_params;
			fail_if( std::find( params.begin( ), params.end( ), name ) !=
			           params.end( ),
			         std::format( "A const of the generic class {} is the same for "
			                      "all of its types, so it "
			                      "cannot use {}",
			                      const_owner,
			                      name ) );
		}
		auto const needs_types = [&]( std::string_view kind,
		                              std::vector<std::string> const &names ) {
			auto params = std::string( );
			for( auto const &p : names ) {
				params += ( params.empty( ) ? "" : ", " ) + p;
			}
			fail( std::format(
			  "{0} is a generic {1}, so it needs its types: {0}( of {2} )",
			  name,
			  kind,
			  params ) );
		};
		if( auto it = generic_classes.find( name ); it != generic_classes.end( ) ) {
			needs_types( "class", it->second->type_params );
		}
		if( auto it = generic_aliases.find( name ); it != generic_aliases.end( ) ) {
			needs_types( "alias", it->second->type_params );
		}
		return nullptr;
	}
	TypePtr checker::resolve_type( ASTNodeExpressionTypeId &t ) {
		if( auto *type_of = ast::dyn_cast<ASTNodeStatementTypeOf>( &t ); type_of ) {
			auto result = check_expr( *type_of->expression, nullptr );
			fail_if( not result, "TYPEOF needs an expression with a value" );
			return result;
		}
		auto *name = ast::dyn_cast<ASTNodeExpressionTypeName>( &t );
		fail_if( not name, "Unexpected type expression" );
		if( name->known ) {
			return name->known;
		}
		if( not name->extent_exprs.empty( ) or not name->extents.empty( ) ) {
			return resolve_fixed_type( *name );
		}
		if( name->is_signature ) {
			return signature_type( *name );
		}
		if( name->element ) {
			return prog.types.array_of( resolve_type( *name->element ) );
		}
		if( name->outer ) {
			auto const member = outer_member( *name );
			return name->rank == 0
			         ? member
			         : prog.types.get( member->display_name( ), name->rank );
		}
		if( not name->type_args.empty( ) ) {
			auto const made = generic_type( *name );
			// An ALIAS can stand for an array
			return name->rank == 0
			         ? made
			         : prog.types.get( made->display_name( ), name->rank );
		}
		if( auto *r =
		      ast::dyn_cast<ASTNodeExpressionReflection>( name->computed.get( ) );
		    r ) {
			return computed_type( *r, name->rank );
		}
		auto result = find_type( name->identifier, name->rank );
		if( auto const alias = result ? nullptr : find_alias( name->identifier );
		    alias and alias->number ) {
			fail( std::format( "{} is a number, not a type", name->identifier ) );
		}
		if( not result ) {
			fail( unknown_name(
			  std::string_view( name->identifier ),
			  std::format( "Unknown type {}", name->display_name( ) ) ) );
		}
		fail_if(
		  is_any( result ) and ( result->rank > 0 or not allow_any ),
		  "Any can only be the type of a catch variable: catch( e as Any ), or "
		  "catch( e )" );
		return result;
	}
	/// Type.Name, without the array dimensions after it
	TypePtr checker::outer_member( ASTNodeExpressionTypeName &name ) {
		auto const t = resolve_type( *name.outer );
		auto const result = type_member( t, name.identifier );
		fail_if( not result,
		         std::format(
		           "{} has no alias called {}", type_name( t ), name.identifier ) );
		fail_if(
		  result->number,
		  std::format( "{} is a number, not a type", name.display_name( ) ) );
		return result;
	}
	/// What an expression would be as a type, when it can be one: a name,
	/// or Type.Name, or null
	ASTNodeExpressionTypeNamePtr
	checker::written_type( ASTNodeExpression const &e ) {
		auto result = ASTNodeExpressionTypeNamePtr( );
		if( auto const *tn = ast::dyn_cast<ASTNodeExpressionTypeName>( &e ); tn ) {
			result = daw::make_unique<ASTNodeExpressionTypeName>( "" );
			result->element = ASTNodeExpressionTypeNamePtr(
			  static_cast<ASTNodeExpressionTypeName *>( tn->clone( ).release( ) ) );
			if( tn->rank == 0 and tn->extent_exprs.empty( ) and
			    tn->extents.empty( ) ) {
				result = std::move( result->element );
			} else {
				return nullptr;
			}
		} else if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e ); id ) {
			if( is_me( id->identifier_name ) or
			    names_a_value( id->identifier_name ) or
			    not find_type( id->identifier_name, 0 ) ) {
				return nullptr;
			}
			result =
			  daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
		} else if( auto const *m =
		             ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e );
		           m ) {
			if( not class_alias_names.contains( m->member ) ) {
				return nullptr;
			}
			auto outer = written_type( *m->object );
			if( not outer or not type_member( resolve_type( *outer ), m->member ) ) {
				return nullptr;
			}
			result = daw::make_unique<ASTNodeExpressionTypeName>( m->member );
			result->outer = std::move( outer );
		} else {
			return nullptr;
		}
		result->line = e.line;
		result->file = e.file;
		return result;
	}
	/// Whether name is written as a CUSTOMIZABLE CLASS for types that no block
	/// is for.  The copy for them is not made, as that fails when the point has
	/// members that a block must have
	bool checker::lacks_customization( ASTNodeExpressionTypeName &name ) {
		if( name.type_args.empty( ) or name.element or name.outer or
		    name.is_signature or name.rank != 0 or not name.extent_exprs.empty( ) or
		    not name.extents.empty( ) ) {
			return false;
		}
		auto const found = generic_classes.find( name.identifier );
		if( found == generic_classes.end( ) or not found->second->is_customizable or
		    name.type_args.size( ) != found->second->type_params.size( ) ) {
			return false;
		}
		return find_customization( *found->second, generic_arguments( name ) ) ==
		       nullptr;
	}

	/// The types and numbers written in Name( of ... )
	std::vector<TypePtr>
	checker::generic_arguments( ASTNodeExpressionTypeName &name ) {
		auto types = std::vector<TypePtr>( );
		auto const found = generic_classes.find( name.identifier );
		for( std::size_t n = 0; n < name.type_args.size( ); ++n ) {
			auto &a = *name.type_args[n];
			if( found != generic_classes.end( ) and
			    n < found->second->type_params.size( ) and
			    is_number_param( found->second->number_params,
			                     found->second->type_params[n] ) ) {
				types.push_back(
				  number_argument( a,
					                 std::format( "{} of class {}",
					                              found->second->type_params[n],
				                                name.identifier ) ) );
				continue;
			}
			if( a.value ) {
				fail( found == generic_classes.end( )
				        ? unknown_name(
				            std::string_view( name.identifier ),
				            std::format(
				              "{} is not a generic class, so it takes no ( of ... )",
				              name.identifier ) )
								: std::format( "class {} takes a type there, not a number",
								               name.identifier ) );
			}
			types.push_back( resolve_type( a ) );
		}
		return types;
	}

	/// Name( of Type, ... ), without the array dimensions after it
	TypePtr checker::generic_type( ASTNodeExpressionTypeName &name ) {
		// A generic class or ALIAS is only at the top level or in a NAMESPACE
		name.identifier = without_global( name.identifier );
		if( auto const it = generic_aliases.find( name.identifier );
		    it != generic_aliases.end( ) ) {
			return generic_alias_type( *it->second, name );
		}
		auto const types = generic_arguments( name );
		if( name.identifier == "std.Function" ) {
			fail_if( types.size( ) != 1 or not signatures.contains( types[0] ),
			         "std.Function takes a signature: std.Function( of function( "
			         "Int64 ) as Int64 )" );
		} else {
			for( auto const t : types ) {
				fail_if( signatures.contains( t ),
				         std::format( "Only std.Function takes a signature such as {}",
				                      type_name( t ) ) );
			}
		}
		return instantiate_class( name.identifier, types );
	}
	void checker::register_generic_alias( ASTNodeStatementAlias const &a ) {
		auto const here = impl::location_scope( a.line, a.file );
		auto const &name = a.identifier->identifier;
		fail_if( generic_aliases.contains( name ) or
		           generic_classes.contains( name ) or
		           find_type( name, 0 ) != nullptr,
		         std::format( "alias {}: {} is already a type", name, name ) );
		check_type_names( std::format( "alias {}", name ), a.type_params );
		generic_aliases.emplace( name, &a );
	}
	void checker::check_alias_order(
	  std::vector<ASTNodeStatementAlias const *> const &declared ) const {
		auto plain = std::map<std::string_view, ASTNodeStatementAlias const *>( );
		for( auto const *a : declared ) {
			if( a->type_params.empty( ) ) {
				plain.emplace( a->identifier->identifier, a );
			}
		}
		auto const unit_of = [&]( ASTNode const &node ) {
			return options->files->file( node.file ).unit;
		};
		for( auto const *a : declared ) {
			auto const here = impl::location_scope( a->line, a->file );
			auto const &name = a->identifier->identifier;
			if( not a->type_params.empty( ) ) {
				// Looked through where they are used, so order does not matter
				continue;
			}
			auto const use = [&]( std::string_view used ) {
				auto const found = plain.find( used );
				if( found == plain.end( ) ) {
					return;
				}
				auto const &other = *found->second;
				if( unit_of( other ) != unit_of( *a ) ) {
					return;
				}
				if( other.file != a->file ) {
					auto const &path = options->files->file( other.file ).path;
					fail(
					  std::format( "alias {}: {} is an alias in {}.  An alias can only "
						             "name one from its own file, "
					               "or from an imported library",
					               name,
					               used,
					               path.substr( path.find_last_of( '/' ) + 1U ) ) );
				}
				fail_if( &other == a,
				         std::format( "alias {} stands for itself", name ) );
				fail_if(
				  other.line > a->line,
				  std::format( "alias {}: {} is an alias declared after it, on line {}",
					             name,
				               used,
				               other.line ) );
			};
			auto const walk = [&]( this auto const &self,
			                       ASTNodeExpressionTypeName const *type ) -> void {
				if( not type ) {
					return;
				}
				if( type->outer ) {
					self( type->outer.get( ) );
				} else if( type->element ) {
					self( type->element.get( ) );
				} else if( not type->computed and not type->is_signature ) {
					// B, or B.Name
					auto const full = std::string_view( type->identifier );
					for( auto dot = full.find( '.' ); dot != std::string_view::npos;
					     dot = full.find( '.', dot + 1U ) ) {
						use( full.substr( 0, dot ) );
					}
					use( full );
				}
				for( auto const &arg : type->type_args ) {
					self( arg.get( ) );
				}
				for( auto const &param : type->signature_params ) {
					self( param.get( ) );
				}
				self( type->signature_result.get( ) );
			};
			walk( ast::dyn_cast<ASTNodeExpressionTypeName>( a->aliased_to.get( ) ) );
		}
	}
	/// Name( of Type, ... ) for a generic ALIAS.  The types are those of where it
	/// is used, and the rest of what it stands for is that of where it is
	/// declared
	TypePtr checker::generic_alias_type( ASTNodeStatementAlias const &a,
	                                     ASTNodeExpressionTypeName &name ) {
		auto const &alias_name = a.identifier->identifier;
		fail_if( name.type_args.size( ) != a.type_params.size( ),
		         std::format( "alias {} takes {} type{}, not {}",
		                      alias_name,
		                      a.type_params.size( ),
		                      a.type_params.size( ) == 1 ? "" : "s",
		                      name.type_args.size( ) ) );
		auto bindings = std::vector<std::pair<std::string, TypePtr>>( );
		auto types = std::vector<TypePtr>( );
		for( std::size_t n = 0; n < name.type_args.size( ); ++n ) {
			auto &arg = *name.type_args[n];
			auto const &param = a.type_params[n];
			auto t = TypePtr( );
			if( is_number_param( a.number_params, param ) ) {
				t = number_argument(
				  arg, std::format( "{} of alias {}", param, alias_name ) );
			} else {
				fail_if( static_cast<bool>( arg.value ),
				         std::format( "alias {} takes a type there, not a number",
				                      alias_name ) );
				t = resolve_type( arg );
			}
			bindings.emplace_back( param, t );
			types.push_back( t );
		}
		auto const key = alias_key( &a, std::move( types ) );
		if( auto const it = generic_alias_types.find( key );
		    it != generic_alias_types.end( ) ) {
			return it->second;
		}
		auto const here = impl::location_scope( a.line, a.file );
		fail_if( generic_aliases_in_progress.contains( key ),
		         std::format( "alias {} stands for itself", alias_name ) );
		fail_if(
		  generic_aliases_in_progress.size( ) >= 16U,
		  std::format( "alias {} uses itself with ever more types", alias_name ) );
		struct state_scope {
			checker &self;
			alias_key const &which;
			function_context *context;
			std::vector<std::pair<std::string, TypePtr>> const *bindings;
			ASTNodeStatementClass const *in_class;
			std::string owner;
			bool any;

			~state_scope( ) {
				self.generic_aliases_in_progress.erase( which );
				self.ctx = context;
				self.outer_bindings = bindings;
				self.outer_class = in_class;
				self.const_owner = std::move( owner );
				self.allow_any = any;
			}
		};
		generic_aliases_in_progress.insert( key );
		auto const saved = state_scope{
		  *this, key, ctx, outer_bindings, outer_class, const_owner, allow_any };
		ctx = nullptr;
		outer_bindings = &bindings;
		outer_class = nullptr;
		const_owner.clear( );
		allow_any = false;
		alias_nodes.push_back( clone_node( a.aliased_to ) );
		auto const result = resolve_type( *alias_nodes.back( ) );
		if( attempts == 0 ) {
			// What std.refl.is_valid asks about can be forgotten, with what it uses
			generic_alias_types.emplace( key, result );
		}
		return result;
	}
	ASTNodeExpressionTypeNamePtr
	checker::substitute_alias( ASTNodeExpressionTypeName const &body,
	                           std::vector<std::string> const &params,
	                           ASTNodeExpressionTypeName const &use ) {
		auto const copy_of = []( ASTNodeExpressionTypeName const &type ) {
			return ASTNodeExpressionTypeNamePtr(
			  static_cast<ASTNodeExpressionTypeName *>( type.clone( ).release( ) ) );
		};
		auto result = copy_of( body );
		auto const replace = [&]( this auto const &self,
		                          ASTNodeExpressionTypeNamePtr &type ) -> void {
			if( not type or type->computed ) {
				return;
			}
			for( auto &p : type->signature_params ) {
				self( p );
			}
			self( type->signature_result );
			if( type->is_signature ) {
				return;
			}
			if( type->outer ) {
				self( type->outer );
			} else if( type->element ) {
				self( type->element );
			} else if( not type->type_args.empty( ) ) {
				for( auto &arg : type->type_args ) {
					self( arg );
				}
			} else if( auto const it = std::find(
			             params.begin( ), params.end( ), type->identifier );
			           it != params.end( ) ) {
				auto given = copy_of(
				  *use.type_args[static_cast<std::size_t>( it - params.begin( ) )] );
				if( type->rank == 0 and type->extents.empty( ) and
				    type->extent_exprs.empty( ) ) {
					type = std::move( given );
				} else {
					// T[] or T[const 3]: an array of what was given
					type->identifier.clear( );
					type->element = std::move( given );
				}
			}
		};
		replace( result );
		return result;
	}
	/// The type a node in an expression names when it is not a value, such
	/// as the element type in Type[count], or null
	TypePtr checker::named_type( ASTNodeExpression &e ) {
		if( auto *tn = ast::dyn_cast<ASTNodeExpressionTypeName>( &e ); tn ) {
			return resolve_type( *tn );
		}
		if( auto const *m = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e );
		    m ) {
			auto const written = written_type( *m );
			return written ? resolve_type( *written ) : nullptr;
		}
		auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e );
		return id and not names_a_value( id->identifier_name )
		         ? find_type( id->identifier_name, 0 )
		         : nullptr;
	}
	/// Type[const 3, 4]: the element type, and each size, which has to be a
	/// positive constant the compiler can work out
	TypePtr checker::resolve_fixed_type( ASTNodeExpressionTypeName &name ) {
		auto element = TypePtr( );
		if( auto *r =
		      ast::dyn_cast<ASTNodeExpressionReflection>( name.computed.get( ) );
		    r ) {
			element = computed_type( *r, 0 );
		} else if( name.element ) {
			element = resolve_type( *name.element );
		} else if( name.outer ) {
			element = outer_member( name );
		} else if( not name.type_args.empty( ) ) {
			element = generic_type( name );
		} else {
			element = find_type( name.identifier, 0 );
			if( not element ) {
				fail(
				  unknown_name( std::string_view( name.identifier ),
					              std::format( "Unknown type {}", name.identifier ) ) );
			}
		}
		fail_if(
		  is_fixed_array( element ),
		  std::format(
		    "The elements of a fixed array cannot be fixed arrays, as {} is; use "
		    "more sizes, e.g. Int32[const 3, 4]",
		    type_name( element ) ) );
		fail_if( is_any( element ),
		         "Any can only be the type of a catch variable" );
		auto extents = name.extents;
		if( extents.empty( ) ) {
			auto const int64 = prog.types.get( "Int64" );
			for( auto &e : name.extent_exprs ) {
				require_convertible(
				  check_expr( *e, int64 ), int64, "The size of a fixed array" );
				auto const size = constant_extent( *e );
				fail_if( not size,
				         "The size of a fixed array must be a constant the compiler "
				         "can work out: "
				         "an integer literal, a const, or +, -, *, / and % of them" );
				fail_if(
				  *size < 1,
				  std::format( "The size of a fixed array must be at least 1, not {}",
				               static_cast<long long>( *size ) ) );
				extents.push_back( static_cast<std::int64_t>( *size ) );
			}
		}
		auto total = __int128{ 1 };
		for( auto const e : extents ) {
			total *= e;
			fail_if( total > ( __int128{ 1 } << 40 ),
			         "A fixed array cannot have more than 2^40 elements" );
		}
		return prog.types.get_fixed( element->display_name( ), extents );
	}
	/// The value of a fixed array's size: an integer constant, or +, -, *, /
	/// and % of them
	std::optional<__int128>
	checker::constant_extent( ASTNodeExpression const &e ) {
		auto const limit = __int128{ 1 } << 62;
		if( auto const c = constant_value( e ); c ) {
			if( auto const *v = std::get_if<__int128>( &*c );
			    v and *v > -limit and *v < limit ) {
				return *v;
			}
			return std::nullopt;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return constant_extent( *b->expression );
		}
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			if( auto const *c =
			      ast::dyn_cast<ASTNodeStatementConst>( i->declaration );
			    c ) {
				return constant_extent( value_of( c ) );
			}
			return std::nullopt;
		}
		if( auto const *call = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    call and call->target and ast::is_system( call->target->file ) and
		    call->params.size( ) == 2 and
		    is_one_of( call->target->name,
		               { "std.math.gcd", "std.math.lcm", "__SecondParts" } ) ) {
			// These are known here, as the ratios of std.time need them a lot
			auto const a = constant_extent( *call->params[0] );
			auto const b = constant_extent( *call->params[1] );
			if( not a or not b or *a <= 0 or *b <= 0 ) {
				return std::nullopt;
			}
			auto const divisor = std::gcd( static_cast<std::int64_t>( *a ),
			                               static_cast<std::int64_t>( *b ) );
			if( call->target->name == "std.math.gcd" ) {
				return divisor;
			}
			if( call->target->name == "std.math.lcm" ) {
				auto const result = *a / divisor * *b;
				return result < limit ? std::optional( result ) : std::nullopt;
			}
			// The power of 10 that a / b is a whole number of parts of, up to
			// 10 ** 18, or 10 ** 6 when there is none
			auto result = __int128{ 1 };
			for( auto n = 0; n <= 18; ++n ) {
				if( result % ( *b / divisor ) == 0 ) {
					return result;
				}
				result *= 10;
			}
			return 1'000'000;
		}
		if( auto const *mc = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e );
		    mc and mc->object_call ) {
			return constant_extent( *mc->object_call );
		}
		auto const calculate =
		  [&]( std::string_view name,
		       ASTNodeExpression const &left,
		       ASTNodeExpression const &right ) -> std::optional<__int128> {
			auto const l = constant_extent( left );
			auto const r = constant_extent( right );
			if( not l or not r ) {
				return std::nullopt;
			}
			auto result = __int128{ 0 };
			if( name == "+" ) {
				result = *l + *r;
			} else if( name == "-" ) {
				result = *l - *r;
			} else if( name == "*" ) {
				result = *l * *r;
			} else if( ( name == "/" or name == "%" ) and *r != 0 ) {
				result = name == "/" ? *l / *r : *l % *r;
			} else {
				return std::nullopt;
			}
			if( result <= -limit or result >= limit ) {
				return std::nullopt;
			}
			return result;
		};
		if( auto const *call = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e );
		    call and call->target and ast::is_system( call->target->file ) and
		    call->params.size( ) == 2 and call->checked_type and
		    is_integer( call->checked_type ) ) {
			// n.add_wrapped( m ) and so on are like the operators when the result
			// fits.  Others have to run
			constexpr std::pair<std::string_view, std::string_view> members[] = {
			  { "__integer_add_", "+" },
			  { "__integer_sub_", "-" },
			  { "__integer_mul_", "*" },
			  { "__integer_div_", "/" },
			  { "__integer_rem_", "%" } };
			for( auto const &[prefix, name] : members ) {
				auto const &called = call->target->name;
				if( called.starts_with( prefix ) and
				    is_one_of( std::string_view( called ).substr( prefix.size( ) ),
				               { "checked", "wrapped", "saturated" } ) ) {
					auto const result =
					  calculate( name, *call->params[0], *call->params[1] );
					return result and integer_fits( *result, call->checked_type )
					         ? result
					         : std::nullopt;
				}
			}
		}
		auto const *op = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e );
		if( not op or not op->left or not op->right ) {
			return std::nullopt;
		}
		return calculate( op->identifier, *op->left, *op->right );
	}
	/// std.refl.typeof( x ) and std.refl.elementtype( T ), with rank array
	/// dimensions after them
	TypePtr checker::computed_type( ASTNodeExpressionReflection &r,
	                                unsigned rank ) {
		auto result = TypePtr( );
		if( r.query == "typeof" ) {
			auto const asked = unevaluated_scope( *this );
			result = check_expr( *r.params[0], nullptr );
			fail_if( not result, "std.refl.typeof needs an expression with a value" );
		} else if( r.query == "result_type" ) {
			auto &f = reflected_function( r );
			result = reflected_result( f );
			fail_if( not result,
			         std::format( "std.refl.result_type: {} has no result; test with "
			                      "std.refl.has_result",
			                      function_label( f ) ) );
		} else if( r.query == "customized_type" ) {
			// The first type that the CUSTOMIZE block, or the point's copy, is for
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto const *ci =
			  is_array( t ) or is_fixed_array( t ) ? nullptr : class_of( t );
			bool const is_point = ci and ci->decl and ci->decl->generic and
			                      ci->decl->generic->is_customizable;
			fail_if( not is_point or ci->decl->type_bindings.front( ).second->number,
			         std::format( "std.refl.customized_type needs a customizable "
			                      "class of a type, not {}",
			                      type_name( t ) ) );
			result = ci->decl->type_bindings.front( ).second;
		} else if( r.query == "underlying_type" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			fail_if( not is_enum( t ) or is_array( t ) or is_fixed_array( t ),
			         std::format( "std.refl.underlying_type needs an enum, not {}",
			                      type_name( t ) ) );
			result = prog.types.get( t->enum_decl->underlying );
		} else {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			fail_if( not is_array( t ) and not is_fixed_array( t ),
			         std::format( "std.refl.elementtype needs an array type, not {}",
			                      type_name( t ) ) );
			result = prog.types.element_of( t );
		}
		fail_if( is_any( result ), "Any can only be the type of a catch variable" );
		if( rank > 0 ) {
			result = prog.types.get( result->display_name( ), rank );
		}
		return result;
	}
	/// The type a reflection query is about: its argument's type, or the
	/// argument when it names a type
	TypePtr checker::reflected_type( ASTNodeExpression &arg,
	                                 std::string_view query ) {
		if( auto const named = type_argument( arg ); named ) {
			return named;
		}
		auto const asked = unevaluated_scope( *this );
		auto t = check_expr( arg, nullptr );
		fail_if( not t,
		         std::format( "std.refl.{} needs a value or a type", query ) );
		return t;
	}
	std::uint64_t checker::type_alignment( TypePtr t ) {
		if( auto *ci = class_of( prog.types.in_place( t ) ) ) {
			ensure_members( *ci );
		}
		fail_if( not options->abi_alignment,
		         "The target's ABI alignment is unavailable" );
		return options->abi_alignment( prog, t );
	}
	std::uint64_t checker::type_size( TypePtr t ) {
		if( auto *ci = class_of( prog.types.in_place( t ) ) ) {
			ensure_members( *ci );
		}
		fail_if( not options->abi_size, "The target's ABI size is unavailable" );
		return options->abi_size( prog, t );
	}
	/// Whether a type has a member variable or member function, or an
	/// array a method, of that name that can be used here
	bool checker::has_reflected_member( TypePtr t, std::string_view name ) {
		if( is_array( t ) and is_prelude_array_method( name ) ) {
			return t->rank == 1 or name == "contains";
		}
		if( is_array( t ) ) {
			return std::any_of( std::begin( array_methods ),
			                    std::end( array_methods ),
			                    [&]( auto const &m ) {
				                    return m.name == name and
				                           ( t->rank == 1 or
				                             not one_dimensional( m.method ) );
			                    } );
		}
		if( has_integer_method( t, name ) ) {
			return true;
		}
		auto *ci = class_of( t );
		if( not ci ) {
			return false;
		}
		bool const inside = written_in( ci->decl );
		for( auto const *m : ci->members ) {
			if( m->identifier->identifier_name == name ) {
				return inside or m->access != Access::Private;
			}
		}
		for( auto const *f : ci->methods ) {
			if( f->name == name and ( inside or f->access != Access::Private ) ) {
				return true;
			}
		}
		return false;
	}
	/// Whether an expression checks, for std.refl.is_valid: whether checking
	/// it, and the typed copies of generic functions it needs, finds no
	/// error.  After an error, what checking it changed is undone: copies
	/// that did not finish are put aside, and the states of the functions
	/// and classes it was in are restored
	bool checker::checks( ASTNodeExpression &e ) {
		auto const asked = unevaluated_scope( *this );
		return attempt( [&] {
			(void)check_expr( e, nullptr );
		} );
	}
	/// A reflection query that gives a value: its answer is a literal,
	/// which is checked and generated in its place
	TypePtr checker::check_reflection( ASTNodeExpressionReflection &r ) {
		auto const &q = r.query;
		if( q == "value" ) {
			fail_if( not is_unevaluated or unevaluated_in != ctx,
			         "std.refl.value stands for a value of a type without making "
			         "one, so it can only "
			  "be used in what std.refl.is_valid or std.refl.typeof asks about" );
			return resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
		}
		if( q == "typeof" or q == "elementtype" or q == "underlying_type" or
		    q == "result_type" or q == "customized_type" ) {
			fail( std::format(
			  "std.refl.{} gives a type, so it is used where a type is written, "
			  "e.g. var x as std.refl.typeof( y )",
			  q ) );
		}
		if( q == "members" or q == "all_members" or q == "member_functions" or
		    q == "all_member_functions" or q == "enumerators" or
		    q == "alternatives" or q == "annotations" or q == "constructors" or
		    q == "all_constructors" or q == "overloads" or q == "parameters" or
		    q == "member_lines" or q == "block_items" ) {
			fail( std::format(
			  "std.refl.{0} can only be what a foreach loops over: foreach x in "
			  "std.refl.{0}( ... )",
			  q ) );
		}
		if( q == "is_member_line" ) {
			fail(
			  "std.refl.is_member_line requires an item from a foreach over "
			  "std.refl.block_items" );
		}
		if( q == "is_alternative" or q == "payload" or q == "make_alternative" ) {
			fail(
			  std::format( "std.refl.{} requires an alternative from a foreach over "
				             "std.refl.alternatives",
			               q ) );
		}
		if( q == "parameter_count" or q == "is_mutable" or q == "has_default" or
		    q == "has_type" ) {
			fail( std::format(
			  "std.refl.{} requires {} from a foreach over std.refl.{}",
			  q,
			  q == "parameter_count" ? "a function" : "a parameter",
			  q == "parameter_count" ? "constructors or std.refl.overloads"
			                         : "parameters" ) );
		}
		if( q == "member" ) {
			fail(
			  "std.refl.member( value, m ) needs m to be the variable of a foreach "
			  "over "
			  "std.refl.members" );
		}
		if( q == "evaluate" ) {
			// The value, worked out now
			auto const t = check_expr( *r.params[0], nullptr );
			fail_if( not t, "std.refl.evaluate needs an expression with a value" );
			if( plain_constant( *r.params[0] ) or
			    ( t == prog.string_type and constant_text( *r.params[0] ) ) ) {
				r.value = clone_node( r.params[0] );
			} else {
				r.value = std::move( *evaluate_value(
				  *r.params[0], t, "std.refl.evaluate's expression", false ) );
			}
			r.value->line = r.line;
			r.value->file = r.file;
			return check_expr( *r.value, t );
		}
		if( q == "can_evaluate" ) {
			// Whether the value can be worked out now: it uses no variables, and
			// does nothing that cannot be done while compiling
			auto const t = check_expr( *r.params[0], nullptr );
			fail_if( not t,
			         "std.refl.can_evaluate needs an expression with a value" );
			bool const can =
			  plain_constant( *r.params[0] ) or
			  ( t == prog.string_type and constant_text( *r.params[0] ) ) or
			  evaluate_value(
			    *r.params[0], t, "std.refl.can_evaluate's expression", true );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( can );
		} else if( q == "is_valid" ) {
			bool const ok = checks( *r.params[0] );
			r.why = ok ? std::string( ) : invalid_because;
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( ok );
		} else if( q == "is_copyable" ) {
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  type_copyable( resolve_type(
			    dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) ) ) );
		} else if( q == "is_sendable" ) {
			auto seen = std::set<TypePtr>( );
			r.why =
			  not_sendable( resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>(
			                  *r.params[0] ) ),
			                seen );
			r.value =
			  daw::make_unique<ASTNodeExpressionValueBoolean>( r.why.empty( ) );
		} else if( q == "name" ) {
			// m.name in a FOREACH over std.refl.members
			r.value = daw::make_unique<ASTNodeExpressionValueString>(
			  dynamic_cast<ASTNodeExpressionValueString const &>( *r.params[0] )
			    .value );
		} else if( q == "index" ) {
			// m.index in a FOREACH over std.refl.members, member_functions or
			// enumerators
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  dynamic_cast<ASTNodeExpressionValueInt64 const &>( *r.params[0] )
			    .value );
		} else if( q == "typename" ) {
			r.value = daw::make_unique<ASTNodeExpressionValueString>(
			  type_name( reflected_type( *r.params[0], q ) ) );
		} else if( q == "has_member" ) {
			auto const t = reflected_type( *r.params[0], q );
			auto const *name =
			  ast::dyn_cast<ASTNodeExpressionValueString>( r.params[1].get( ) );
			fail_if( not name,
			         "std.refl.has_member needs the member's name as text, e.g. "
			         "std.refl.has_member( x, \"Length\" )" );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  has_reflected_member( t, name->value ) );
		} else if( q == "has_result" ) {
			auto &f = reflected_function( r );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  f.result_type or reflected_result( f ) );
		} else if( q == "flag" ) {
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  dynamic_cast<ASTNodeExpressionValueBoolean const &>( *r.params[0] )
			    .value );
		} else if( q == "has_payload" ) {
			// std.refl.has_payload( alt ) in a FOREACH over std.refl.alternatives
			auto const *b =
			  ast::dyn_cast<ASTNodeExpressionValueBoolean>( r.params[0].get( ) );
			fail_if( not b,
			         "std.refl.has_payload requires an alternative from a foreach "
			         "over std.refl.alternatives" );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( b->value );
		} else if( q == "is_class" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			bool const is_union_or_variant =
			  ci != nullptr and ci->decl != nullptr and
			  ( ci->decl->layout == ast::ClassLayout::Union or
			    ci->decl->layout == ast::ClassLayout::Variant );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  ci != nullptr and not is_array( t ) and not is_fixed_array( t ) and
			  not is_union_or_variant );
		} else if( q == "is_customized" ) {
			// Whether it is a copy of a point that a CUSTOMIZE block is for
			auto &asked = dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] );
			if( lacks_customization( asked ) ) {
				r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( false );
			} else {
				auto const t = resolve_type( asked );
				auto const *ci = class_of( t );
				r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
				  ci != nullptr and not is_array( t ) and not is_fixed_array( t ) and
				  ci->decl != nullptr and ci->decl->block != nullptr );
			}
		} else if( q == "is_union" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			bool const is_union = ci != nullptr and ci->decl != nullptr and
			                      ci->decl->layout == ast::ClassLayout::Union;
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  is_union and not is_array( t ) and not is_fixed_array( t ) );
		} else if( q == "has_invariant" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto const *ci = class_of( t );
			bool const has = ci != nullptr and ci->decl != nullptr and
			                 ci->decl->invariant_fn and
			                 not ci->decl->invariant_fn->contracts.empty( );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  has and not is_array( t ) and not is_fixed_array( t ) );
		} else if( q == "is_variant" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			bool const is_var = ci != nullptr and ci->decl != nullptr and
			                    ci->decl->layout == ast::ClassLayout::Variant;
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  is_var and not is_array( t ) and not is_fixed_array( t ) );
		} else if( q == "alternative_count" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			fail_if(
			  not ci or is_array( t ) or is_fixed_array( t ) or not ci->decl or
			    ci->decl->layout != ast::ClassLayout::Variant,
			  std::format( "std.refl.alternative_count needs a variant, not {}",
				             type_name( t ) ) );
			ensure_members( *ci );
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  static_cast<std::int64_t>( ci->alternatives.size( ) ) );
		} else if( q == "is_fixed_array" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			r.value =
			  daw::make_unique<ASTNodeExpressionValueBoolean>( is_fixed_array( t ) );
		} else if( q == "is_instantiation_of" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto const &gname =
			  dynamic_cast<ASTNodeExpressionTypeName const &>( *r.params[1] )
			    .identifier;
			auto const found = generic_classes.find( gname );
			fail_if(
			  found == generic_classes.end( ),
			  std::format( "std.refl.is_instantiation_of: {} is not a generic class",
				             gname ) );
			auto *ci = class_of( t );
			bool const match = ci != nullptr and not is_array( t ) and
			                   not is_fixed_array( t ) and ci->decl != nullptr and
			                   ci->decl->generic == found->second;
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( match );
		} else if( q == "member_count" or q == "all_member_count" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			fail_if(
			  not ci or is_array( t ) or is_fixed_array( t ),
			  std::format( "std.refl.{} needs a class, not {}", q, type_name( t ) ) );
			fail_if( ci->decl and ci->decl->layout == ast::ClassLayout::Variant,
			         std::format( "std.refl.{} needs a class, not variant {}; use "
			                      "std.refl.alternative_count",
			                      q,
			                      type_name( t ) ) );
			ensure_members( *ci );
			bool const include_private =
			  q == "all_member_count" or written_in( ci->decl );
			std::int64_t count = 0;
			for( auto const *m : ci->members ) {
				if( include_private or m->access != Access::Private ) {
					++count;
				}
			}
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>( count );
		} else if( q == "member_line_count" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			fail_if(
			  not ci or is_array( t ) or is_fixed_array( t ),
			  std::format( "std.refl.{} needs a class, not {}", q, type_name( t ) ) );
			ensure_members( *ci );
			resolve_member_lines( *ci );
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  ci->decl ? static_cast<std::int64_t>( ci->decl->member_lines.size( ) )
				         : std::int64_t{ 0 } );
		} else if( q == "is_private" ) {
			fail_if( not r.target.bound or not r.target.var_decl,
			  "std.refl.is_private needs a member variable from a foreach over "
			  "std.refl.members or std.refl.all_members" );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  r.target.var_decl->access == Access::Private );
		} else if( q == "is_enum" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
			  is_enum( t ) and not is_array( t ) );
		} else if( q == "is_readonly" ) {
			if( r.target.bound and r.target.var_decl ) {
				r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
				  r.target.var_decl->is_readonly );
			} else {
				auto const asked = unevaluated_scope( *this );
				auto const t = check_expr( *r.params[0], nullptr );
				fail_if(
				  not t,
				  "std.refl.is_readonly needs an expression or reflected member" );
				auto is_readonly_expr = [&]( auto &self,
				                             ASTNodeExpression const *expr ) -> bool {
					expr = strip_brackets( expr );
					if( not expr ) {
						return true;
					}
					if( auto const *m =
					      ast::dyn_cast<ASTNodeExpressionMemberAccess>( expr );
					    m ) {
						if( m->declaration and m->declaration->is_cache ) {
							return false;
						}
						if( m->declaration and m->declaration->is_readonly ) {
							return true;
						}
						return self( self, m->object.get( ) );
					}
					if( auto const *ix = ast::dyn_cast<ASTNodeExpressionIndex>( expr );
					    ix and not ix->created_element ) {
						if( ix->getter and not ix->setter ) {
							return true;
						}
						return self( self, ix->target.get( ) );
					}
					if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( expr ); id ) {
						if( ast::dyn_cast<ASTNodeStatementConst>( id->declaration ) ) {
							return true;
						}
						if( auto const *v =
						      ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
						    v ) {
							return v->is_readonly;
						}
						if( auto const *p = ast::dyn_cast<ASTNodeStatementFunctionParam>(
						      id->declaration );
						    p ) {
							if( p->is_readonly or
							    ( prog.main and not prog.main->params.empty( ) and
							      p == prog.main->params[0].get( ) ) ) {
								return true;
							}
							find_capture_sources( );
							if( auto const it = capture_sources.find( id->declaration );
							    it != capture_sources.end( ) ) {
								return self( self, it->second );
							}
							return false;
						}
						if( auto const *fe =
						      ast::dyn_cast<ASTNodeStatementLoopForEach>( id->declaration );
						    fe ) {
							if( fe->is_readonly ) {
								return true;
							}
							if( fe->getter and ( fe->has_function or not fe->setter ) ) {
								return true;
							}
							if( view_call( fe->group.get( ) ) ) {
								return true;
							}
							return fe->group_is_variable ? self( self, fe->group.get( ) )
							                             : true;
						}
						return false;
					}
					return true;
				};
				r.value = daw::make_unique<ASTNodeExpressionValueBoolean>(
				  is_readonly_expr( is_readonly_expr, r.params[0].get( ) ) );
			}
		} else if( q == "has_annotation" ) {
			auto const list = annotations_of( r );
			auto &wanted = dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[1] );
			// A generic class named without its types stands for every one made
			// from it
			auto const generic = wanted.type_args.empty( ) and wanted.rank == 0
			                       ? generic_classes.find( wanted.identifier )
			                       : generic_classes.end( );
			auto const ann_type =
			  generic == generic_classes.end( ) ? resolve_type( wanted ) : nullptr;
			bool const found =
			  std::any_of( list.begin( ), list.end( ), [&]( auto const &a ) {
				  if( ann_type ) {
					  return a.type == ann_type;
				  }
				  auto const *ci = class_of( a.type );
				  return ci and not is_array( a.type ) and
					       not is_fixed_array( a.type ) and ci->decl and
					       ci->decl->generic == generic->second;
			  } );
			r.value = daw::make_unique<ASTNodeExpressionValueBoolean>( found );
		} else if( q == "annotation" ) {
			auto list = annotations_of( r );
			auto const ann_type = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[1] ) );
			std::vector<std::size_t> matches{ };
			for( std::size_t i = 0; i < list.size( ); ++i ) {
				if( list[i].type == ann_type ) {
					matches.push_back( i );
				}
			}
			fail_if( matches.empty( ),
			         std::format( "std.refl.annotation: no @{} annotation found",
			                      type_name( ann_type ) ) );
			fail_if(
			  matches.size( ) > 1,
			  std::format( "std.refl.annotation: more than one @{} annotation found; "
			               "use foreach a in "
			               "std.refl.annotations( ..., {} ) to inspect them all",
			               type_name( ann_type ),
			               type_name( ann_type ) ) );
			r.value = std::move( list[matches[0]].value );
		} else if( q == "alignof" ) {
			auto &arg = *r.params[0];
			auto const named = type_argument( arg );
			auto const t = named ? named : reflected_type( arg, q );
			if( not named and is_array( t ) ) {
				auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
				  "std.refl.__buffer_alignment" );
				call->add_param( clone_node( r.params[0] ) );
				r.value = std::move( call );
			} else {
				auto alignment =
				  type_alignment( is_array( t ) ? prog.types.element_of( t ) : t );
				if( not named ) {
					auto const *inner = strip_brackets( &arg );
					if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( inner ); id ) {
						if( auto const *var =
						      ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
						    var ) {
							alignment = std::max( alignment, var->requested_alignment );
						} else if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>(
						             id->declaration );
						           c ) {
							alignment = std::max( alignment, c->requested_alignment );
						}
					} else if( auto const *ma =
					             ast::dyn_cast<ASTNodeExpressionMemberAccess>( inner );
					           ma ) {
						if( ma->declaration ) {
							alignment =
							  std::max( alignment, ma->declaration->requested_alignment );
						}
					}
				}
				r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
				  static_cast<std::int64_t>( alignment ) );
			}
		} else if( q == "sizeof" ) {
			auto const t = reflected_type( *r.params[0], q );
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  static_cast<std::int64_t>( type_size( t ) ) );
		} else if( q == "extent" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			fail_if( not is_fixed_array( t ),
			         std::format( "std.refl.extent needs a fixed array type, not {}",
			                      type_name( t ) ) );
			std::int64_t dim = 0;
			if( r.params.size( ) == 2 ) {
				auto const dt = check_expr( *r.params[1], prog.types.get( "Int64" ) );
				fail_if( not is_integer( dt ),
				         "std.refl.extent's dimension must be an integer constant" );
				auto const v = constant_extent( *r.params[1] );
				fail_if( not v,
				         "std.refl.extent's dimension must be an integer constant" );
				dim = static_cast<std::int64_t>( *v );
			}
			fail_if(
			  dim < 0 or static_cast<std::size_t>( dim ) >= t->extents.size( ),
			  std::format(
			    "std.refl.extent: dimension {} is out of range for {} (rank {})",
			    dim,
			    type_name( t ),
			    t->extents.size( ) ) );
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  t->extents[static_cast<std::size_t>( dim )] );
		} else if( q == "bits" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto const bits = is_vector( t ) ? 0U : get_type_info( t ).bits;
			fail_if(
			  bits == 0,
			  std::format(
			    "std.refl.bits needs a number, Byte, Char8 or CodePoint type, not {}",
			    type_name( t ) ) );
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  static_cast<std::int64_t>( bits ) );
		} else {
			// rank
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			fail_if( not is_array( t ) and not is_fixed_array( t ),
			         std::format( "std.refl.rank needs an array type, not {}",
			                      type_name( t ) ) );
			auto const rank = is_fixed_array( t ) ? t->extents.size( ) : t->rank;
			r.value = daw::make_unique<ASTNodeExpressionValueInt64>(
			  static_cast<std::int64_t>( rank ) );
		}
		r.value->line = r.line;
		r.value->file = r.file;
		return check_expr( *r.value, nullptr );
	}
	/// A FOREACH over std.refl.members( T ), std.refl.member_functions( T ),
	/// std.refl.enumerators( E ) or std.refl.annotations( ... ),
	/// as a copy of its body for each item that can be used here
	ASTNodePtr checker::unroll_reflection( ASTNodeStatementLoopForEach const &fe,
	                                       ASTNodeExpressionReflection &r ) {
		if( r.query == "annotations" ) {
			auto list = annotations_of( r );
			TypePtr filter = nullptr;
			if( r.params.size( ) == 2 ) {
				filter = resolve_type(
				  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[1] ) );
			}
			auto values = std::vector<ASTNodeExpression const *>( );
			for( auto const &a : list ) {
				if( not filter or a.type == filter ) {
					values.push_back( a.value.get( ) );
				}
			}
			try {
				return ast::unroll_annotations( fe, values );
			} catch( impl::compile_error const &e ) { fail( e.message ); }
		}
		if( r.query == "constructors" or r.query == "all_constructors" or
		    r.query == "overloads" or r.query == "parameters" ) {
			return unroll_functions( fe, r );
		}
		if( r.query == "enumerators" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			fail_if( not is_enum( t ) or is_array( t ),
			         std::format( "std.refl.enumerators needs an enum, not {}",
			                      type_name( t ) ) );
			number_enum( *t->enum_decl );
			auto list = std::vector<ast::reflected_member>( );
			for( std::size_t i = 0; i < t->enum_decl->values.size( ); ++i ) {
				auto item = ast::reflected_member{ t->enum_decl->values[i].name };
				item.enum_name = t->identifier;
				item.enum_index = i;
				item.index = i;
				item.target.enum_decl = t->enum_decl;
				item.target.enum_index = i;
				item.target.bound = true;
				list.push_back( std::move( item ) );
			}
			try {
				return ast::unroll_members(
				  fe, list, ast::member_loop_kind::enumerators );
			} catch( impl::compile_error const &e ) { fail( e.message ); }
		}
		if( r.query == "alternatives" ) {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			fail_if( not ci or is_array( t ) or is_fixed_array( t ) or not ci->decl or
			           ci->decl->layout != ast::ClassLayout::Variant,
			         std::format( "std.refl.alternatives needs a variant, not {}",
			                      type_name( t ) ) );
			ensure_members( *ci );
			auto list = std::vector<ast::reflected_member>( );
			for( std::size_t i = 0; i < ci->alternatives.size( ); ++i ) {
				auto const *alt = ci->alternatives[i];
				auto item =
				  alt->is_unit_alternative
				    ? ast::reflected_member{ alt->identifier->identifier_name }
				    : ast::reflected_member{ alt->identifier->identifier_name,
				                             alt->checked_type->identifier,
				                             alt->checked_type->rank,
				                             alt->checked_type->extents };
				item.enum_name = t->identifier;
				item.index = i;
				if( not alt->is_unit_alternative ) {
					item.known_type = alt->checked_type;
				}
				item.is_unit_alternative = alt->is_unit_alternative;
				item.target.owner_class = ci->decl;
				item.target.var_decl = alt;
				item.target.bound = true;
				list.push_back( std::move( item ) );
			}
			try {
				return ast::unroll_members(
				  fe, list, ast::member_loop_kind::alternatives );
			} catch( impl::compile_error const &e ) { fail( e.message ); }
		}
		auto const t =
		  resolve_type( dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
		auto *ci = class_of( t );
		fail_if( not ci or is_array( t ),
		         std::format(
		           "std.refl.{} needs a class, not {}", r.query, type_name( t ) ) );
		auto const line_item = [&]( ASTNodeStatementVar const &line,
		                            std::size_t index ) {
			auto const *type = line.refers_to->checked_type;
			auto item = ast::reflected_member{ line.identifier->identifier_name,
			                                   type->identifier,
			                                   type->rank,
			                                   type->extents };
			item.known_type = type;
			item.index = index;
			item.allow_private = true;
			item.target.owner_class = ci->decl;
			item.target.var_decl = &line;
			item.target.bound = true;
			return item;
		};
		if( r.query == "member_lines" ) {
			ensure_members( *ci );
			resolve_member_lines( *ci );
			auto list = std::vector<ast::reflected_member>( );
			for( auto const &line : ci->decl->member_lines ) {
				list.push_back( line_item( *line, list.size( ) ) );
			}
			try {
				return ast::unroll_members(
				  fe, list, ast::member_loop_kind::variables );
			} catch( impl::compile_error const &e ) { fail( e.message ); }
		}
		if( r.query == "block_items" ) {
			// With no filter, every kind of item
			bool want_lines = r.params.size( ) == 1;
			bool want_functions = r.params.size( ) == 1;
			auto items_name = ASTNodeExpressionTypeName( "std.refl.Items", 0U );
			auto const items_type =
			  r.params.size( ) > 1 ? resolve_type( items_name ) : nullptr;
			for( std::size_t n = 1; n < r.params.size( ); ++n ) {
				auto &param = *r.params[n];
				auto const given = check_expr( param, items_type );
				fail_if( given != items_type,
				         std::format( "A std.refl.block_items filter is a "
				                      "std.refl.Items, not {}",
				                      type_name( given ) ) );
				auto const *value = ast::dyn_cast<ASTNodeExpressionValueEnum>( &param );
				auto worked_out = std::optional<ASTNodeExpressionPtr>( );
				if( not value ) {
					worked_out = evaluate_value(
					  param, items_type, "A std.refl.block_items filter", false );
					value =
					  ast::dyn_cast<ASTNodeExpressionValueEnum>( worked_out->get( ) );
				}
				fail_if( not value,
				         "A std.refl.block_items filter must be worked out while "
				         "compiling" );
				// In the order std.refl.Items declares them
				( value->index == 0 ? want_lines : want_functions ) = true;
			}
			ensure_members( *ci );
			resolve_member_lines( *ci );
			auto list = std::vector<ast::reflected_member>( );
			auto const *block = ci->decl ? ci->decl->block : nullptr;
			if( block ) {
				bool const inside = written_in( ci->decl );
				auto const add_line = [&]( std::size_t n ) {
					auto item = line_item( *ci->decl->member_lines[n], list.size( ) );
					item.item_kind = ast::member_loop_kind::variables;
					list.push_back( std::move( item ) );
				};
				// A function of the block, with its overloads, where it is first
				// written.  The point's defaults are not the block's
				auto const add_function = [&]( std::string const &name ) {
					if( std::ranges::any_of( list, [&]( auto const &m ) {
						    return m.item_kind == ast::member_loop_kind::functions and
								       m.name == name;
					    } ) ) {
						return;
					}
					auto item = ast::reflected_member{ name };
					item.index = list.size( );
					item.item_kind = ast::member_loop_kind::functions;
					item.target.owner_class = ci->decl;
					item.target.bound = true;
					for( auto const *f : ci->methods ) {
						if( f->name == name and
						    ( inside or f->access != Access::Private ) ) {
							item.target.func_decls.push_back( f );
						}
					}
					if( not item.target.func_decls.empty( ) ) {
						list.push_back( std::move( item ) );
					}
				};
				std::size_t line = 0;
				for( std::size_t f = 0; f <= block->functions.size( ); ++f ) {
					while( line < block->member_line_function_at.size( ) and
					       block->member_line_function_at[line] == f ) {
						if( want_lines ) {
							add_line( line );
						}
						++line;
					}
					if( want_functions and f < block->functions.size( ) ) {
						auto const &name = block->functions[f]->name;
						if( not name.empty( ) and
						    ( std::isalpha( static_cast<unsigned char>( name[0] ) ) or
						      name[0] == '_' ) and
						    not name.starts_with( "__" ) ) {
							add_function( name );
						}
					}
				}
			}
			try {
				return ast::unroll_members(
				  fe, list, ast::member_loop_kind::variables );
			} catch( impl::compile_error const &e ) { fail( e.message ); }
		}
		bool const all =
		  r.query == "all_members" or r.query == "all_member_functions";
		bool const inside = all or written_in( ci->decl );
		auto list = std::vector<ast::reflected_member>( );
		bool const functions =
		  r.query == "member_functions" or r.query == "all_member_functions";
		fail_if(
		  not functions and ci->decl and
		    ci->decl->layout == ast::ClassLayout::Variant,
		  std::format(
		    "std.refl.{} needs a class, not variant {}; use std.refl.alternatives",
		    r.query,
		    type_name( t ) ) );
		if( not functions ) {
			ensure_members( *ci );
			for( auto const *m : ci->members ) {
				if( inside or m->access != Access::Private ) {
					auto item = ast::reflected_member{ m->identifier->identifier_name,
					                                   m->checked_type->identifier,
					                                   m->checked_type->rank,
					                                   m->checked_type->extents };
					item.known_type = m->checked_type;
					item.index = list.size( );
					item.allow_private = all;
					item.target.owner_class = ci->decl;
					item.target.var_decl = m;
					item.target.bound = true;
					list.push_back( std::move( item ) );
				}
			}
		} else {
			for( auto const *f : ci->methods ) {
				bool const named =
				  not f->name.empty( ) and
				  ( std::isalpha( static_cast<unsigned char>( f->name[0] ) ) or
				    f->name[0] == '_' ) and
				  not f->name.starts_with( "__" );
				if( not named or ( not inside and f->access == Access::Private ) ) {
					continue;
				}
				auto it =
				  std::find_if( list.begin( ), list.end( ), [&]( auto const &m ) {
					  return m.name == f->name;
				  } );
				if( it != list.end( ) ) {
					it->target.func_decls.push_back( f );
				} else {
					auto item = ast::reflected_member{ f->name };
					item.index = list.size( );
					item.target.owner_class = ci->decl;
					item.target.func_decls.push_back( f );
					item.target.bound = true;
					list.push_back( std::move( item ) );
				}
			}
		}
		try {
			return ast::unroll_members( fe,
			                            list,
			                            functions
			                              ? ast::member_loop_kind::functions
			                              : ast::member_loop_kind::variables );
		} catch( impl::compile_error const &e ) {
			// Copying the body found the mistake; say which function it is in
			fail( e.message );
		}
	}
	/// The function a std.refl query about one is for
	ASTNodeStatementFunctionUser &
	checker::reflected_function( ASTNodeExpressionReflection const &r ) const {
		fail_if( not r.target.bound or r.target.func_decls.size( ) != 1,
		         std::format( "std.refl.{} requires a function from a foreach over "
		                      "std.refl.constructors or "
		                      "std.refl.overloads",
		                      r.query ) );
		return const_cast<ASTNodeStatementFunctionUser &>(
		  *r.target.func_decls.front( ) );
	}
	/// A reflected function's result type, or null when it has none
	TypePtr checker::reflected_result( ASTNodeStatementFunctionUser &f ) {
		if( f.is_constructor ) {
			return nullptr;
		}
		if( not f.checked_result_type ) {
			fail_if(
			  f.is_generic( ),
			  std::format(
			    "The result type of the generic function {} depends on the call",
			    function_label( f ) ) );
			// One without AS takes it from what it returns
			fail_if( states[&f] == CheckState::InProgress,
			         std::format( "The result type of {} is asked for while checking "
			                      "it; give it one with as",
			                      function_label( f ) ) );
			ensure_checked( f );
		}
		return f.checked_result_type;
	}
	/// The type that std.refl.overloads is given, as its name or as
	/// std.refl.typeof( x )
	TypePtr checker::callable_type( ASTNodeExpression const &e ) {
		constexpr auto needs =
		  "std.refl.overloads needs the name of a function, a callable type, such "
		  "as std.refl.typeof( f ), or an item from std.refl.member_functions";
		if( auto const *r = ast::dyn_cast<ASTNodeExpressionReflection>( &e ); r ) {
			fail_if( r->query != "typeof", needs );
			return computed_type( const_cast<ASTNodeExpressionReflection &>( *r ),
			                      0 );
		}
		auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e );
		fail_if( not id, needs );
		auto name = ASTNodeExpressionTypeName( id->identifier_name, 0 );
		name.line = e.line;
		name.file = e.file;
		return resolve_type( name );
	}
	/// A FOREACH over std.refl.constructors( T ), std.refl.overloads( f ) or
	/// std.refl.parameters( c )
	ASTNodePtr checker::unroll_functions( ASTNodeStatementLoopForEach const &fe,
	                                      ASTNodeExpressionReflection &r ) {
		auto list = std::vector<ast::reflected_member>( );
		auto kind = ast::member_loop_kind::signatures;
		auto add_function = [&]( ASTNodeStatementFunctionUser const *f,
		                         std::string const &name,
		                         ASTNodeStatementClass const *owner ) {
			auto item = ast::reflected_member{ name };
			item.index = list.size( );
			item.target.owner_class = owner;
			item.target.func_decls.push_back( f );
			item.target.bound = true;
			list.push_back( std::move( item ) );
		};
		if( r.query == "parameters" ) {
			kind = ast::member_loop_kind::parameters;
			auto &f = reflected_function( r );
			for( auto const &p : f.params ) {
				auto const *t = p->checked_type;
				auto item = t ? ast::reflected_member{ p->name,
				                                       t->identifier,
				                                       t->rank,
				                                       t->extents }
				              : ast::reflected_member{ p->name };
				item.index = list.size( );
				item.has_type = t != nullptr;
				item.known_type = t;
				item.is_mutable = p->is_mutable;
				item.is_readonly = p->is_readonly;
				item.has_default = static_cast<bool>( p->default_value );
				list.push_back( std::move( item ) );
			}
		} else if( r.query == "overloads" ) {
			if( r.target.bound ) {
				// The name is one of a class's member functions
				for( auto const *f : r.target.func_decls ) {
					if( not is_excluded( *f ) ) {
						add_function( f, f->name, r.target.owner_class );
					}
				}
			} else {
				auto const add_named = [&]( std::string const &name ) {
					for( auto const &c : callables ) {
						if( c.name == name and not c.is_operator and
						    not is_hidden( *c.function ) and
						    not is_instance( *c.function ) and
						    not is_excluded( *c.function ) ) {
							add_function( c.function, c.name, nullptr );
						}
					}
				};
				auto const *id = ast::dyn_cast<ASTNodeIdentifier>( r.params[0].get( ) );
				auto const name =
				  id ? function_alias( id->identifier_name ) : std::string( );
				if( id ) {
					add_named( name );
				}
				if( list.empty( ) ) {
					// Otherwise it is a callable type, whose operator () they are
					auto const t = callable_type( *r.params[0] );
					auto *ci = class_of( t );
					// A function's name used as a value calls whichever has the name
					for( auto const &[function, type] : function_objects ) {
						if( type == t ) {
							add_named( function );
						}
					}
					if( list.empty( ) and ci ) {
						ensure_members( *ci );
						bool const inside = written_in( ci->decl );
						for( auto const *f : class_functions( *ci ) ) {
							if( f->name == "()" and
							    ( inside or f->access != Access::Private ) and
							    not is_excluded( *f ) ) {
								add_function( f, f->name, ci->decl );
							}
						}
					}
					fail_if( list.empty( ),
					         std::format( "std.refl.overloads: {} has no operator ()",
					                      type_name( t ) ) );
				}
			}
		} else {
			auto const t = resolve_type(
			  dynamic_cast<ASTNodeExpressionTypeName &>( *r.params[0] ) );
			auto *ci = class_of( t );
			fail_if( not ci or is_array( t ) or is_fixed_array( t ),
			         std::format( "std.refl.{} needs a class, not {}",
			                      r.query,
			                      type_name( t ) ) );
			ensure_members( *ci );
			bool const inside =
			  r.query == "all_constructors" or written_in( ci->decl );
			for( auto const *f : ci->constructors ) {
				if( ( inside or f->access != Access::Private ) and
				    not is_excluded( *f ) ) {
					add_function( f, ci->decl->name, ci->decl );
				}
			}
		}
		try {
			return ast::unroll_members( fe, list, kind );
		} catch( impl::compile_error const &e ) { fail( e.message ); }
	}
	bool checker::is_any( TypePtr t ) {
		return t and get_type_info( t ).kind == TypeKind::Any;
	}
	/// The CATCH an Any expression names
	ASTNode const *checker::any_variable( ASTNodeExpression const &e ) {
		auto const *id = ast::dyn_cast<ASTNodeIdentifier>( &e );
		return id ? id->declaration : nullptr;
	}
	TypePtr checker::decl_type( ASTNode const *decl ) {
		if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( decl ); v ) {
			return v->checked_type;
		}
		if( auto const *p = ast::dyn_cast<ASTNodeStatementFunctionParam>( decl );
		    p ) {
			return p->checked_type;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>( decl ); c ) {
			if( c->value->checked_type and is_array( c->value->checked_type ) ) {
				// Worked out now, as its type is a fixed array of its size
				(void)value_of( c );
			}
			return c->value->checked_type;
		}
		if( auto const *d = ast::dyn_cast<ASTNodeStatementDeclare>( decl ); d ) {
			return d->checked_type;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeCatch>( decl ); c ) {
			return c->variable_type;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeSwitchCase>( decl ); c ) {
			return c->binding_type ? c->binding_type : c->narrowed;
		}
		if( auto const *c = ast::dyn_cast<ASTNodeStatementIfElseEndIf>( decl );
		    c ) {
			return c->narrowed;
		}
		if( auto const *fe = ast::dyn_cast<ASTNodeStatementLoopForEach>( decl );
		    fe ) {
			return fe->element_type;
		}
		return nullptr;
	}
	/// Whether a read-only parameter of type to can be given a from: a
	/// fixed array is seen as an array of its elements
	bool checker::views_as( TypePtr from, TypePtr to ) {
		return from and to and is_fixed_array( from ) and is_array( to ) and
		       prog.types.dynamic_of( from ) == to;
	}
	void checker::require_convertible( TypePtr from, TypePtr to,
	                                   std::string_view what ) const {
		fail_if( not from, std::format( "{} needs a value", what ) );
		fail_if( not implicitly_convertible( from, to ),
		         std::format( "{} needs {} but has {}.  Only widening "
		                      "conversions are implicit; use as",
		                      what,
		                      type_name( to ),
		                      type_name( from ) ) );
	}
} // namespace daw::basically::check::detail
