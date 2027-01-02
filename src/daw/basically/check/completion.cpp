// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//
// What an editor can offer where something is being typed.  The text there is
// replaced with a marker name, and when checking reaches it, what could stand
// in its place is listed and checking ends

#include "checker.h"

#include <daw/basically/lexer.h>

namespace daw::basically::check::detail {
	namespace {
		/// Whether someone would type the name, and not one that is internal or
		/// made up by the compiler
		bool is_offered( std::string_view name ) {
			if( name.empty( ) or name.starts_with( "__" ) or name == "_" ) {
				return false;
			}
			auto const first = static_cast<unsigned char>( name.front( ) );
			return ( std::isalpha( first ) != 0 or first == '_' or
			         first >= 0x80U ) and
			       name.find_first_of( " (" ) == std::string_view::npos;
		}
	} // namespace

	void checker::offer( std::string_view name, std::string_view kind,
	                     std::string detail ) {
		if( not is_offered( name ) ) {
			return;
		}
		auto &items = options->completion->items;
		if( std::ranges::any_of( items, [&]( completion const &item ) {
			    return item.name == name;
		    } ) ) {
			return;
		}
		items.push_back(
		  completion{ std::string( name ), kind, std::move( detail ) } );
	}

	std::string checker::signature_of( ASTNodeStatementFunctionUser const &f ) {
		auto result = std::string( "(" );
		auto separator = std::string_view( " " );
		for( auto const &p : f.params ) {
			result += std::format( "{}{}", separator, p->name );
			if( p->checked_type ) {
				result += std::format( " as {}", type_name( p->checked_type ) );
			}
			separator = ", ";
		}
		result += f.params.empty( ) ? ")" : " )";
		if( f.checked_result_type ) {
			result += std::format( " as {}", type_name( f.checked_result_type ) );
		}
		return result;
	}

	/// One of the names of the top level, or when prefix is not empty, of what
	/// is in the namespace or type that it names
	void checker::offer_global( std::string_view name, std::string_view prefix,
	                            std::string_view kind,
	                            ASTNodeStatementFunctionUser const *f ) {
		if( not name.starts_with( prefix ) ) {
			return;
		}
		name.remove_prefix( prefix.size( ) );
		if( auto const dot = name.find( '.' ); dot != std::string_view::npos ) {
			offer( name.substr( 0, dot ), "module", { } );
			return;
		}
		offer( name, kind, f ? signature_of( *f ) : std::string( ) );
	}

	void checker::offer_globals( std::string_view prefix ) {
		for( auto const &c : callables ) {
			if( not c.is_operator ) {
				offer_global( c.name, prefix, "function", c.function );
			}
		}
		for( auto const &[name, decl] : globals.names ) {
			if( not is_hidden( *decl ) ) {
				offer_global( name, prefix, "constant", nullptr );
			}
		}
		for( auto const &[type, ci] : prog.classes ) {
			if( ci.decl and not ci.is_lambda ) {
				offer_global( ci.decl->name, prefix, "class", nullptr );
			}
		}
		for( auto const &entry : generic_classes ) {
			offer_global( entry.first, prefix, "class", nullptr );
		}
		for( auto const &entry : enum_by_name ) {
			offer_global( entry.first, prefix, "enum", nullptr );
		}
	}

	/// What is in a namespace of std and is not a declaration: what a library
	/// that is not imported has, and the vector types
	void checker::offer_std( std::string_view prefix ) {
		if( not prefix.starts_with( "std." ) ) {
			return;
		}
		for( auto const &library : options->files->system_libraries ) {
			if( library.name.ends_with( "_runtime" ) ) {
				continue;
			}
			for( auto const &provided : library.provides ) {
				auto rest = std::string_view( provided );
				if( not rest.starts_with( prefix ) ) {
					continue;
				}
				rest.remove_prefix( prefix.size( ) );
				offer( rest.substr( 0, rest.find( '.' ) ),
				       "module",
				       std::format( "import {}", library.name ) );
			}
		}
		if( prefix != "std.simd." ) {
			return;
		}
		for( auto const *lane : { "Boolean",
		                          "Float32",
		                          "Float64",
		                          "Int8",
		                          "Int16",
		                          "Int32",
		                          "Int64",
		                          "UInt8",
		                          "UInt16",
		                          "UInt32",
		                          "UInt64" } ) {
			for( unsigned lanes = 2; lanes <= 64; lanes *= 2 ) {
				auto const type = std::format( "{}x{}", lane, lanes );
				if( find_type( std::format( "std.simd.{}", type ), 0 ) ) {
					offer( type, "class", { } );
				}
			}
		}
	}

	void checker::complete_name( std::string_view name ) {
		auto const prefix =
		  name.substr( 0, name.size( ) - options->completion->marker.size( ) );
		options->completion->reached = true;
		if( not prefix.empty( ) ) {
			offer_globals( prefix );
			offer_std( prefix );
			throw completion_done{ };
		}
		options->completion->bare = true;
		if( ctx ) {
			for( auto scope = ctx->scopes.rbegin( ); scope != ctx->scopes.rend( );
			     ++scope ) {
				for( auto const &[n, decl] : scope->names ) {
					auto const t = decl_type( decl );
					offer( n, "variable", t ? type_name( t ) : std::string( ) );
				}
			}
		}
		if( auto *ci = current_class( ); ci and not ci->is_lambda ) {
			offer_members( *ci );
		}
		offer_globals( prefix );
		// The names of the namespaces that the code is in, without theirs
		if( ctx ) {
			auto const *ci = current_class( );
			auto within = std::string_view( ci and ci->decl ? ci->decl->name
			                                                : ctx->function->name );
			for( auto dot = within.rfind( '.' ); dot != std::string_view::npos;
			     dot = within.rfind( '.' ) ) {
				within = within.substr( 0, dot );
				offer_globals( std::format( "{}.", within ) );
			}
		}
		for( auto const *type : { "Boolean",
		                          "Byte",
		                          "Char8",
		                          "CodePoint",
		                          "Float32",
		                          "Float64",
		                          "Int8",
		                          "Int16",
		                          "Int32",
		                          "Int64",
		                          "Int128",
		                          "UInt8",
		                          "UInt16",
		                          "UInt32",
		                          "UInt64",
		                          "UInt128" } ) {
			offer( type, "class", { } );
		}
		for( auto const keyword : lexer::keyword_names( ) ) {
			offer(
			  std::string_view( keyword.data( ), keyword.size( ) ), "keyword", { } );
		}
		throw completion_done{ };
	}

	void checker::offer_members( class_info &ci ) {
		ensure_members( ci );
		bool const inside = current_class( ) == &ci;
		for( auto const *m : ci.members ) {
			if( inside or m->access != Access::Private ) {
				offer( m->identifier->identifier_name,
				       "field",
				       m->checked_type ? type_name( m->checked_type )
				                       : std::string( ) );
			}
		}
		for( auto const *f : ci.methods ) {
			if( inside or f->access != Access::Private ) {
				offer( f->name, "method", signature_of( *f ) );
			}
		}
	}

	void checker::complete_member( ASTNodeExpressionMemberAccess &access ) {
		// a.b.c, when a is not a variable, is a namespace or a type
		auto path = std::string( );
		auto const *object = access.object.get( );
		while( auto const *member =
		         ast::dyn_cast<ASTNodeExpressionMemberAccess>( object ) ) {
			path = std::format( "{}.{}", member->member, path );
			object = member->object.get( );
		}
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( object ); id ) {
			auto const &root = id->identifier_name;
			if( not is_me( root ) and not names_a_value( root ) ) {
				complete_name(
				  std::format( "{}.{}{}", root, path, options->completion->marker ) );
			}
		}
		auto const t = check_expr( *access.object, nullptr );
		options->completion->reached = true;
		if( t and ( is_array( t ) or is_fixed_array( t ) ) ) {
			bool const one = is_array( t ) ? t->rank == 1U : t->extents.size( ) == 1U;
			for( auto const &method : array_methods ) {
				bool const resizes = method.method != ArrayMethod::Size and
				                     method.method != ArrayMethod::IsEmpty and
				                     method.method != ArrayMethod::Rank and
				                     method.method != ArrayMethod::Fill and
				                     method.method != ArrayMethod::Reverse and
				                     method.method != ArrayMethod::Slice;
				if( ( resizes and is_fixed_array( t ) ) or
				    ( not one and one_dimensional( method.method ) ) ) {
					continue;
				}
				offer( method.name, "method", { } );
			}
			if( one ) {
				for( auto const &method : prelude_array_methods ) {
					offer( method, "method", { } );
				}
			}
			offer( "view", "method", { } );
			offer( "mutable_view", "method", { } );
		} else if( t and ( is_integer( t ) or
		                   ( is_vector( t ) and lane_is_integer( t ) ) ) ) {
			for( auto const &method : integer_method_names( ) ) {
				if( has_integer_method( t, method ) ) {
					offer( method, "method", { } );
				}
			}
		} else if( t and ( is_float( t ) or
		                   ( is_vector( t ) and lane_is_float( t ) ) ) ) {
			for( auto const *method : { "algebraic_add",
			                            "algebraic_subtract",
			                            "algebraic_multiply",
			                            "algebraic_divide" } ) {
				offer( method, "method", { } );
			}
		} else if( auto *ci = t ? class_of( t ) : nullptr; ci ) {
			offer_members( *ci );
		}
		throw completion_done{ };
	}
} // namespace daw::basically::check::detail
