// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "parser/parser_internal.h"

namespace daw::basically::parser::detail {
	/// Operators in the prelude are registered with their definitions
	/// Finds every namespace before parsing, so that a name can be used
	/// before its namespace, and so that a dotted name that starts with one
	/// is known to be a single name
	void collect_namespaces( lexer_range lex_parts, parser_state &state ) {
		auto stack = std::vector<std::string>( );
		// The class being read, and whether in one of its functions, for its
		// CONSTs
		auto in_class = std::string( );
		bool in_function = false;
		// In a CUSTOMIZABLE CLASS, whose functions need not have an ENDFUNCTION
		bool in_point = false;
		for( std::size_t n = 0; n < lex_parts.size( ); ++n ) {
			auto const type = lex_parts[n].type;
			if( ( type == LexTypes::Class or type == LexTypes::Variant ) and
			    n + 1 < lex_parts.size( ) and
			    lex_parts[n + 1].type == LexTypes::Identifier ) {
				in_point = n > 0 and is_word( lex_parts[n - 1], "customizable" );
				in_class = ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
				           std::string( lex_parts[n + 1].part );
				for( auto const &alias : names_of_class_aliases( lex_parts, n + 2 ) ) {
					state.class_aliases.insert( in_class + "." + alias );
				}
				continue;
			}
			if( type == LexTypes::EndClass or type == LexTypes::EndVariant ) {
				in_class.clear( );
				in_function = false;
				continue;
			}
			if( type == LexTypes::Enum and n + 1 < lex_parts.size( ) and
			    lex_parts[n + 1].type == LexTypes::Identifier ) {
				// The values of an ENUM are CONSTs too, each at the start of a line
				// (possibly preceded by inline @annotations)
				auto const in_enum =
				  ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
				  std::string( lex_parts[n + 1].part ) + ".";
				for( ++n; n + 1 < lex_parts.size( ) and
				          lex_parts[n].type != LexTypes::EndEnum;
				     ++n ) {
					if( lex_parts[n].type == LexTypes::EndOfLine ) {
						auto k = n + 1;
						while( k < lex_parts.size( ) and
						       lex_parts[k].type == LexTypes::At ) {
							++k;
							auto depth = 0;
							while( k < lex_parts.size( ) and
							       lex_parts[k].type != LexTypes::EndOfLine and
							       lex_parts[k].type != LexTypes::EndEnum ) {
								auto const t = lex_parts[k].type;
								if( depth == 0 and t == LexTypes::At ) {
									break;
								}
								if( t == LexTypes::LeftBracket or
								    t == LexTypes::LeftSquareBracket or
								    t == LexTypes::LeftCurlyBracket ) {
									++depth;
								} else if( t == LexTypes::RightBracket or
								           t == LexTypes::RightSquareBracket or
								           t == LexTypes::RightCurlyBracket ) {
									if( depth > 0 ) {
										--depth;
									}
								} else if( depth == 0 and t == LexTypes::Identifier and
								           k + 1 < lex_parts.size( ) and
								           ( lex_parts[k + 1].type == LexTypes::EndOfLine or
								             lex_parts[k + 1].type == LexTypes::Equal ) and
								           lex_parts[k - 1].type != LexTypes::At and
								           lex_parts[k - 1].type != LexTypes::Dot ) {
									break;
								}
								++k;
							}
						}
						if( k < lex_parts.size( ) and
						    lex_parts[k].type == LexTypes::Identifier ) {
							state.class_constants.insert( in_enum +
							                              std::string( lex_parts[k].part ) );
						}
					}
				}
				continue;
			}
			if( is_word( lex_parts[n], "customize" ) and n + 1 < lex_parts.size( ) ) {
				// A block's own CONSTs are read through an ALIAS or an alternative too
				for( auto k = n + 1; k + 1 < lex_parts.size( ) and
				                     not is_word( lex_parts[k], "endcustomize" );
				     ++k ) {
					if( lex_parts[k].type == LexTypes::Const and
					    lex_parts[k + 1].type == LexTypes::Identifier ) {
						state.class_constants.insert(
						  "." + std::string( lex_parts[k + 1].part ) );
					}
				}
				// An alternative's CONSTs are read by its name
				for( auto k = n + 1; k + 1 < lex_parts.size( ) and
				                     lex_parts[k].type != LexTypes::EndOfLine;
				     ++k ) {
					if( lex_parts[k].type == LexTypes::RightBracket and
					    lex_parts[k + 1].type == LexTypes::As and
					    k + 2 < lex_parts.size( ) ) {
						state.class_constants.insert(
						  "as:" +
						  ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
						  std::string( lex_parts[k + 2].part ) );
					}
				}
			}
			if( not in_class.empty( ) ) {
				if( type == LexTypes::Function or type == LexTypes::Operator ) {
					in_function = true;
				} else if( type == LexTypes::EndFunction or
				           type == LexTypes::EndOperator ) {
					in_function = false;
				} else if( type == LexTypes::Const and
				           ( in_point or not in_function ) and
				           n + 1 < lex_parts.size( ) and
				           lex_parts[n + 1].type == LexTypes::Identifier ) {
					state.class_constants.insert( in_class + "." +
					                              std::string( lex_parts[n + 1].part ) );
					if( in_point ) {
						// Read through an ALIAS of one of its copies, as M.name
						state.class_constants.insert(
						  "." + std::string( lex_parts[n + 1].part ) );
					}
				}
				continue;
			}
			if( lex_parts[n].type == LexTypes::EndNamespace and not stack.empty( ) ) {
				stack.pop_back( );
				continue;
			}
			if( lex_parts[n].type != LexTypes::Namespace or
			    n + 1 >= lex_parts.size( ) or
			    lex_parts[n + 1].type != LexTypes::Identifier ) {
				continue;
			}
			auto full = stack.empty( ) ? std::string( ) : stack.back( ) + ".";
			++n;
			full += std::string( lex_parts[n].part );
			state.namespaces.insert( full );
			while( n + 2 < lex_parts.size( ) and
			       lex_parts[n + 1].type == LexTypes::Dot and
			       lex_parts[n + 2].type == LexTypes::Identifier ) {
				n += 2;
				full += "." + std::string( lex_parts[n].part );
				state.namespaces.insert( full );
			}
			stack.push_back( full );
		}
	}
	/// The place after a FUNCTION's body, which starts at n, after the word
	/// FUNCTION.  A lambda in it has an ENDFUNCTION of its own when its
	/// parameters and result type are all of its line
	[[nodiscard]] std::size_t after_function( lexer_range lex_parts,
	                                          std::size_t n ) {
		auto after_brackets = [&]( std::size_t at ) {
			auto depth = 0;
			for( ; at < lex_parts.size( ); ++at ) {
				auto const type = lex_parts[at].type;
				depth += type == LexTypes::LeftBracket    ? 1
				         : type == LexTypes::RightBracket ? -1
				                                          : 0;
				if( depth == 0 ) {
					return at + 1;
				}
			}
			return at;
		};
		auto depth = 1;
		while( n < lex_parts.size( ) and depth > 0 ) {
			auto const type = lex_parts[n].type;
			++n;
			if( type == LexTypes::EndFunction ) {
				--depth;
			} else if( type == LexTypes::Function and n < lex_parts.size( ) and
			           lex_parts[n].type == LexTypes::LeftBracket ) {
				auto at = after_brackets( n );
				if( at < lex_parts.size( ) and lex_parts[at].type == LexTypes::As ) {
					// AS Type
					++at;
					while( at + 1 < lex_parts.size( ) and
					       lex_parts[at].type == LexTypes::Identifier and
					       lex_parts[at + 1].type == LexTypes::Dot ) {
						at += 2;
					}
					++at;
					if( at + 1 < lex_parts.size( ) and
					    lex_parts[at].type == LexTypes::LeftBracket ) {
						auto of_at = at + 1;
						while( of_at < lex_parts.size( ) and
						       lex_parts[of_at].type == LexTypes::EndOfLine ) {
							++of_at;
						}
						if( of_at < lex_parts.size( ) and
						    is_word( lex_parts[of_at], "of" ) ) {
							at = after_brackets( at );
						}
					}
					while( at < lex_parts.size( ) and
					       lex_parts[at].type == LexTypes::LeftSquareBracket ) {
						while( at < lex_parts.size( ) and
						       lex_parts[at].type != LexTypes::RightSquareBracket ) {
							++at;
						}
						++at;
					}
				}
				if( at < lex_parts.size( ) and
				    lex_parts[at].type == LexTypes::EndOfLine ) {
					++depth;
				}
			}
		}
		return n;
	}
	/// The operator that OPERATOR, at n, declares, when it is one that changes
	/// how an expression is parsed.  Mistakes are left for the parser to find
	std::optional<operator_declaration>
	find_operator( lexer_range const &lex_parts, std::size_t n ) {
		auto const size = lex_parts.size( );
		auto const type_at = [&]( std::size_t at ) {
			return at < size ? lex_parts[at].type : LexTypes::EndOfFile;
		};
		// OPERATOR [], () and AS are not between operands
		if( type_at( n + 1 ) != LexTypes::Identifier and
		    type_at( n + 1 ) != LexTypes::Equal ) {
			return std::nullopt;
		}
		auto name =
		  type_at( n + 1 ) == LexTypes::Equal
		    ? std::string( "=" )
		              : std::string( lex_parts[n + 1].part );
		auto at = n + 2;
		// Gives how many there are between the brackets at at, and moves past them
		auto const count_parts = [&] {
			auto depth = 0;
			auto commas = 0;
			auto const first = at;
			for( ; at < size and lex_parts[at].type != LexTypes::EndOfFile; ++at ) {
				auto const t = lex_parts[at].type;
				if( t == LexTypes::LeftBracket or t == LexTypes::LeftSquareBracket or
				    t == LexTypes::LeftCurlyBracket ) {
					++depth;
				} else if( t == LexTypes::RightBracket or
				           t == LexTypes::RightSquareBracket or
				           t == LexTypes::RightCurlyBracket ) {
					if( --depth <= 0 ) {
						++at;
						break;
					}
				} else if( t == LexTypes::Comma and depth == 1 ) {
					++commas;
				}
			}
			return at - first > 2 ? commas + 1 : 0;
		};
		if( type_at( at ) != LexTypes::LeftBracket ) {
			return std::nullopt;
		}
		// ( of T ) comes before the parameters
		if( at + 1 < size and is_word( lex_parts[at + 1], "of" ) ) {
			(void)count_parts( );
			if( type_at( at ) != LexTypes::LeftBracket ) {
				return std::nullopt;
			}
		}
		auto const params = count_parts( );
		if( params != 1 and params != 2 ) {
			return std::nullopt;
		}
		auto precedence = std::optional<unsigned>( );
		if( type_at( at ) == LexTypes::OperatorPrecedence and
		    type_at( at + 1 ) == LexTypes::Integer ) {
			auto const digits = std::string_view( lex_parts[at + 1].part );
			auto value = 0U;
			if( std::from_chars(
			      digits.data( ), digits.data( ) + digits.size( ), value )
			      .ec == std::errc( ) ) {
				precedence = value;
			}
		}
		return operator_declaration{ std::move( name ),
		                             params == 1 ? operator_type::Prefix
		                                         : operator_type::Infix,
		                             precedence };
	}

	/// ALIAS A( of P... ) = B( of P... ) at n, which makes A another name for B.
	/// and ALIAS A = B does when B is a class
	static void collect_type_forward( lexer_range lex_parts, std::size_t n,
	                                  std::string const &space,
	                                  file_names &result ) {
		auto const size = lex_parts.size( );
		auto const is = [&]( LexTypes type ) {
			return n < size and lex_parts[n].type == type;
		};
		// ( of P... ), giving the P, or nothing when it is not just names
		auto const parameters = [&]( bool declaring ) {
			auto names = std::vector<std::string>( );
			if( not is( LexTypes::LeftBracket ) or n + 1 >= size or
			    not is_word( lex_parts[n + 1], "of" ) ) {
				return names;
			}
			for( n += 2; is( LexTypes::Identifier ); ) {
				names.emplace_back( lex_parts[n++].part );
				// N AS Int64 CONST, where the ALIAS declares its names
				if( declaring and is( LexTypes::As ) ) {
					while( n < size and not is( LexTypes::Const ) and
					       not is( LexTypes::EndOfLine ) ) {
						++n;
					}
					++n;
				}
				if( not is( LexTypes::Comma ) ) {
					break;
				}
				++n;
			}
			if( not is( LexTypes::RightBracket ) ) {
				names.clear( );
			}
			++n;
			return names;
		};
		if( not is( LexTypes::Identifier ) ) {
			return;
		}
		auto const name = std::string( lex_parts[n++].part );
		auto const declared = parameters( true );
		bool const plain = declared.empty( );
		if( not is( LexTypes::Equal ) ) {
			return;
		}
		++n;
		if( not is( LexTypes::Identifier ) ) {
			return;
		}
		auto target = std::string( lex_parts[n++].part );
		while( is( LexTypes::Dot ) and n + 1 < size and
		       lex_parts[n + 1].type == LexTypes::Identifier ) {
			target += "." + std::string( lex_parts[n + 1].part );
			n += 2;
		}
		if( parameters( false ) != declared or
		    ( n < size and not is( LexTypes::EndOfLine ) ) ) {
			return;
		}
		auto full = space.empty( ) ? name : space + "." + name;
		if( full != target ) {
			auto &forwards = plain ? result.plain_forwards : result.type_forwards;
			forwards[std::move( full )] = { std::move( target ), space };
		}
	}

	/// Finds the names a file declares before it is parsed, so that they can
	/// be used first and in the other files compiled with it.  Mistakes are
	/// left for the parser to find
	void collect_names( lexer_range lex_parts, file_names &result ) {
		auto stack = std::vector<std::string>( );
		auto const size = lex_parts.size( );
		auto skip_to = [&]( std::size_t n, LexTypes end ) {
			while( n < size and lex_parts[n].type != end ) {
				++n;
			}
			return n;
		};
		auto at_start = true;
		for( std::size_t n = 0; n < size; ++n ) {
			auto type = lex_parts[n].type;
			if( type == LexTypes::StartOfFile or type == LexTypes::EndOfLine ) {
				at_start = true;
				continue;
			}
			if( not std::exchange( at_start, false ) ) {
				continue;
			}
			if( is_word( lex_parts[n], "customize" ) and n + 2 < size and
			    ( lex_parts[n + 1].type != LexTypes::LeftBracket or
			      is_word( lex_parts[n + 2], "of" ) ) ) {
				// A block declares no names, but for one with AS Name
				auto depth = 0;
				for( auto k = n + 1;
				     k + 1 < size and lex_parts[k].type != LexTypes::EndOfLine;
				     ++k ) {
					auto const t = lex_parts[k].type;
					if( t == LexTypes::LeftBracket ) {
						++depth;
					} else if( t == LexTypes::RightBracket ) {
						--depth;
					} else if( t == LexTypes::As and depth == 0 and
					           lex_parts[k + 1].type == LexTypes::Identifier ) {
						result.declared.insert(
						  ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
						  std::string( lex_parts[k + 1].part ) );
					}
				}
				while( n < size and not is_word( lex_parts[n], "endcustomize" ) ) {
					++n;
				}
				continue;
			}
			bool is_private = false;
			while( n + 1 < size and
			       ( type == LexTypes::Private or type == LexTypes::Public or
			         type == LexTypes::Unsafe or type == LexTypes::At or
			         is_word( lex_parts[n], "noinline" ) or
			         is_word( lex_parts[n], "export" ) or
			         is_word( lex_parts[n], "customizable" ) ) ) {
				if( type == LexTypes::At ) {
					++n;
					auto depth = 0;
					while( n < size and lex_parts[n].type != LexTypes::EndOfLine ) {
						auto const t = lex_parts[n].type;
						if( depth == 0 and
						    ( t == LexTypes::At or t == LexTypes::Private or
						      t == LexTypes::Public or t == LexTypes::Class or
						      t == LexTypes::Enum or t == LexTypes::Function or
						      t == LexTypes::Const or t == LexTypes::Alias or
						      t == LexTypes::Declare or t == LexTypes::Unsafe or
						      t == LexTypes::Operator or
						      is_word( lex_parts[n], "export" ) ) ) {
							break;
						}
						if( t == LexTypes::LeftBracket or
						    t == LexTypes::LeftSquareBracket or
						    t == LexTypes::LeftCurlyBracket ) {
							++depth;
						} else if( t == LexTypes::RightBracket or
						           t == LexTypes::RightSquareBracket or
						           t == LexTypes::RightCurlyBracket ) {
							if( depth > 0 ) {
								--depth;
							}
						}
						++n;
					}
					if( n < size and lex_parts[n].type == LexTypes::EndOfLine ) {
						while( n < size and lex_parts[n].type == LexTypes::EndOfLine ) {
							++n;
						}
					}
					if( n >= size ) {
						break;
					}
					type = lex_parts[n].type;
					continue;
				}
				is_private = is_private or type == LexTypes::Private;
				type = lex_parts[++n].type;
			}
			if( type == LexTypes::EndNamespace ) {
				if( not stack.empty( ) ) {
					stack.pop_back( );
				}
				continue;
			}
			if( type == LexTypes::Namespace ) {
				auto full = stack.empty( ) ? std::string( ) : stack.back( ) + ".";
				for( ++n; n < size and lex_parts[n].type != LexTypes::EndOfLine; ++n ) {
					full += lex_parts[n].type == LexTypes::Dot ? std::string( "." )
					                                           : lex_parts[n].part;
				}
				stack.push_back( std::move( full ) );
				at_start = true;
				continue;
			}
			if( type == LexTypes::Operator ) {
				if( auto op = find_operator( lex_parts, n ); op ) {
					result.operators.push_back( std::move( *op ) );
				}
				n = skip_to( n, LexTypes::EndOperator );
				continue;
			}
			bool const is_declare = type == LexTypes::Declare;
			if( is_declare and n + 1 < size ) {
				++n;
			}
			if( not is_declare and type != LexTypes::Function and
			    type != LexTypes::Class and type != LexTypes::Variant and
			    type != LexTypes::Const and type != LexTypes::Alias and
			    type != LexTypes::Enum ) {
				continue;
			}
			if( n + 1 >= size or lex_parts[n + 1].type != LexTypes::Identifier ) {
				continue;
			}
			auto name = ( stack.empty( ) ? std::string( ) : stack.back( ) + "." ) +
			            lex_parts[n + 1].part;
			if( is_private != result.private_names.contains( name ) and
			    result.declared.contains( name ) ) {
				impl::error_location.line = lex_parts[n].line;
				impl::do_error( name + " is declared both with and without private" );
			}
			if( is_private ) {
				result.private_names.insert( name );
			}
			if( type == LexTypes::Class ) {
				result.classes.insert( name );
			}
			result.declared.insert( std::move( name ) );
			if( type == LexTypes::Alias ) {
				collect_type_forward( lex_parts,
				                      n + 1,
				                      stack.empty( ) ? std::string( ) : stack.back( ),
				                      result );
			} else if( type == LexTypes::Function ) {
				n = after_function( lex_parts, n + 1 ) - 1;
			} else if( type == LexTypes::Class ) {
				n = skip_to( n, LexTypes::EndClass );
			} else if( type == LexTypes::Variant ) {
				n = skip_to( n, LexTypes::EndVariant );
			} else if( type == LexTypes::Enum ) {
				n = skip_to( n, LexTypes::EndEnum );
			}
		}
	}
	/// The names of a class's members, which hide those in its namespace.
	/// CLASS has been consumed
	void add_class_locals( lexer_range lex_parts, parser_state &state ) {
		auto const own = lex_parts[0].part;
		for( std::size_t n = 1; n + 1 < lex_parts.size( ) and
		                        lex_parts[n].type != LexTypes::EndClass and
		                        lex_parts[n].type != LexTypes::EndVariant and
		                        not is_word( lex_parts[n], "endcustomize" );
		     ++n ) {
			auto const type = lex_parts[n].type;
			if( ( type == LexTypes::Var or type == LexTypes::Function or
			      type == LexTypes::Const ) and
			    lex_parts[n + 1].type == LexTypes::Identifier and
			    lex_parts[n + 1].part != own ) {
				state.add_local( lex_parts[n + 1].part );
			}
		}
		for( auto const &alias : names_of_class_aliases( lex_parts, 1 ) ) {
			state.add_local( alias );
			state.type_names.insert( alias );
		}
	}
	/// A name declared in a namespace has its name as a prefix.  A class's
	/// constructors are named after it, so they are too
	void add_prefix( ast::ASTNode &node, parser_state const &state ) {
		auto const prefix = state.prefix( );
		if( prefix.empty( ) ) {
			return;
		}
		if( auto *c = ast::dyn_cast<ast::ASTNodeStatementClass>( &node ); c ) {
			// Constructors, including those in a WHEN
			auto const name_members =
			  [&]( this auto const &self, ast::ASTNodeStatementClass &part ) -> void {
				for( auto &f : part.functions ) {
					if( f->name == c->name ) {
						f->name = prefix + f->name;
					}
				}
				for( auto &when : part.whens ) {
					self( *when.true_part );
					if( when.false_part ) {
						self( *when.false_part );
					}
				}
			};
			name_members( *c );
			c->name = prefix + c->name;
		} else if( auto *f = ast::dyn_cast<ast::ASTNodeStatementFunction>( &node );
		           f ) {
			f->name = prefix + f->name;
		} else if( auto *d = ast::dyn_cast<ast::ASTNodeStatementDeclare>( &node );
		           d ) {
			// The C function keeps its own name
			if( d->source == ast::DeclareSource::Lib and d->c_name.empty( ) ) {
				d->c_name = d->name;
			}
			d->name = prefix + d->name;
		} else if( auto *k = ast::dyn_cast<ast::ASTNodeStatementConst>( &node );
		           k ) {
			k->name = prefix + k->name;
			if( not k->owner.empty( ) ) {
				k->owner = prefix + k->owner;
			}
		} else if( auto *a = ast::dyn_cast<ast::ASTNodeStatementAlias>( &node );
		           a ) {
			a->identifier->identifier = prefix + a->identifier->identifier;
		} else if( auto *e = ast::dyn_cast<ast::ASTNodeStatementEnum>( &node );
		           e ) {
			e->name = prefix + e->name;
		}
	}
	/// ALIAS name = a namespace, which is not a statement: name then stands
	/// for the namespace in the rest of the source.  Gives whether it was one
	bool parse_namespace_alias( lexer_range &lex_parts, parser_state &state ) {
		if( lex_parts[0].type != LexTypes::Identifier or
		    lex_parts[1].type != LexTypes::Equal or
		    lex_parts[2].type != LexTypes::Identifier ) {
			return false;
		}
		auto target = std::string( lex_parts[2].part );
		if( auto it = state.namespace_aliases.find( target );
		    it != state.namespace_aliases.end( ) ) {
			target = it->second;
		}
		std::size_t n = 2;
		while( state.namespaces.contains( target ) and
		       lex_parts[n + 1].type == LexTypes::Dot and
		       lex_parts[n + 2].type == LexTypes::Identifier and
		       state.namespaces.contains( target + "." +
		                                  std::string( lex_parts[n + 2].part ) ) ) {
			n += 2;
			target += "." + std::string( lex_parts[n].part );
		}
		if( not state.namespaces.contains( target ) or
		    ( lex_parts[n + 1].type != LexTypes::EndOfLine and
		      lex_parts[n + 1].type != LexTypes::EndOfFile ) ) {
			return false;
		}
		auto name = std::string( lex_parts[0].part );
		daw_fail_if( state.namespaces.contains( name ),
		             name + " is already a namespace" );
		state.namespace_aliases[name] = target;
		for( std::size_t i = 0; i <= n; ++i ) {
			lex_parts.remove_prefix( );
		}
		return true;
	}
	namespace {
		[[nodiscard]] bool is_declaration_modifier( LexValue const &token ) {
			return token.type == LexTypes::Private or
			       token.type == LexTypes::Public or token.type == LexTypes::Unsafe or
			       is_word( token, "export" ) or is_word( token, "noinline" ) or
			       is_word( token, "customizable" );
		}
		[[nodiscard]] bool starts_declaration( LexValue const &token ) {
			return is_declaration_modifier( token ) or token.type == LexTypes::At or
			       token.type == LexTypes::Function or
			       token.type == LexTypes::Class or token.type == LexTypes::Variant or
			       token.type == LexTypes::Enum or token.type == LexTypes::Operator or
			       token.type == LexTypes::Const or token.type == LexTypes::Declare or
			       token.type == LexTypes::Alias or
			       token.type == LexTypes::Namespace or
			       token.type == LexTypes::EndNamespace or
			       is_word( token, "customize" ) or is_word( token, "import" );
		}
		/// Moves lex_parts, at a declaration with a syntax error, to where
		/// parsing can carry on.  A CLASS, VARIANT, ENUM or CUSTOMIZE ends at its
		/// own end, when that comes before another of them.  Otherwise, as the
		/// end of the declaration cannot be relied on, it is the next line that
		/// starts a declaration and is indented no further than this one, so that
		/// what is inside this one is passed over
		void skip_declaration( lexer_range &lex_parts ) {
			auto const size = lex_parts.size( );
			auto const type_at = [&]( std::size_t n ) {
				return n < size ? lex_parts[n].type : LexTypes::EndOfFile;
			};
			auto const next_line = [&]( std::size_t n ) {
				while( type_at( n ) != LexTypes::EndOfLine and
				       type_at( n ) != LexTypes::EndOfFile ) {
					++n;
				}
				while( type_at( n ) == LexTypes::EndOfLine ) {
					++n;
				}
				return n;
			};
			auto first = std::size_t{ 0 };
			while( type_at( first ) == LexTypes::StartOfFile or
			       type_at( first ) == LexTypes::EndOfLine ) {
				++first;
			}
			if( type_at( first ) == LexTypes::EndOfFile ) {
				lex_parts.remove_prefix( first );
				return;
			}
			auto const column = lex_parts[first].column;
			// Its annotations are part of it
			while( type_at( first ) == LexTypes::At and
			       type_at( next_line( first ) ) != LexTypes::EndOfFile ) {
				first = next_line( first );
			}
			auto word = first;
			while( word + 1 < size and is_declaration_modifier( lex_parts[word] ) ) {
				++word;
			}
			auto const kind = type_at( word );
			bool const is_customize =
			  word < size and is_word( lex_parts[word], "customize" );
			if( kind == LexTypes::Class or kind == LexTypes::Variant or
			    kind == LexTypes::Enum or is_customize ) {
				for( auto n = next_line( word ); type_at( n ) != LexTypes::EndOfFile;
				     n = next_line( n ) ) {
					auto const type = type_at( n );
					if( is_customize
					      ? is_word( lex_parts[n], "endcustomize" )
								: type == ( kind == LexTypes::Class ? LexTypes::EndClass
								            : kind == LexTypes::Variant
					                    ? LexTypes::EndVariant
															: LexTypes::EndEnum ) ) {
						lex_parts.remove_prefix( next_line( n ) );
						return;
					}
					if( type == LexTypes::Class or type == LexTypes::Variant or
					    type == LexTypes::Enum or type == LexTypes::Namespace or
					    type == LexTypes::EndNamespace ) {
						break;
					}
				}
			}
			auto n = next_line( word );
			for( ; type_at( n ) != LexTypes::EndOfFile; n = next_line( n ) ) {
				if( lex_parts[n].column > column ) {
					continue;
				}
				if( starts_declaration( lex_parts[n] ) ) {
					break;
				}
				if( ( kind == LexTypes::Function and
				      type_at( n ) == LexTypes::EndFunction ) or
				    ( kind == LexTypes::Operator and
				      type_at( n ) == LexTypes::EndOperator ) ) {
					n = next_line( n );
					break;
				}
			}
			lex_parts.remove_prefix( n );
		}
	} // namespace
	void parse_top_level( lexer_range &lex_parts, parser_state &state,
	                      ast::ASTNodeBlock &result, bool is_prelude,
	                      bool in_namespace ) {
		auto add_operator = [&]( bool is_unsafe, bool is_noinline = false ) {
			daw_fail_if(
			  in_namespace,
			  "An operator must be global or in a class, not in a namespace" );
			auto op = parse_statement_operator(
			  lex_parts, state, is_prelude, is_unsafe, false );
			op->m_func->is_noinline = is_noinline;
			if( is_prelude ) {
				// Prelude operators are registered here, user operators by
				// parse_statement_operator.  Both are kept, so that their
				// definitions can be checked and compiled
				state.register_operator_def( *op );
			}
			result.append( std::move( op ) );
		};
		auto line = std::uint32_t{ 0 };
		auto position = impl::source_location{ };
		auto add = [&]( auto node ) {
			if( node->line == 0 ) {
				locate( node, line, state );
			}
			if( node->line == position.line ) {
				mark( node, position );
			}
			add_prefix( *node, state );
			result.append( std::move( node ) );
		};
		auto check_place = [&] {
			daw_fail_if( not state.library.empty( ) and not in_namespace,
			             std::format( "Everything in library {} is in a namespace, "
			                          "except OPERATORs and an alias of a namespace",
			                          state.library ) );
		};
		while( lex_parts[0].type != LexTypes::EndOfFile ) {
			// What an error leaves unfinished is put back as it was here
			auto start = lex_parts;
			auto const namespaces = state.namespace_stack.size( );
			auto const blocks = state.open_blocks.size( );
			auto const warnings = state.warnings.size( );
			try {
				line = lex_parts[0].line;
				position = here( lex_parts, state );
				state.statement_line = line;
				state.locals.clear( );
				state.type_names.clear( );
				daw_fail_if( is_when_start( lex_parts ),
				             "when is only supported in a function or a class so far, "
				             "not at the top level or in a "
				             "namespace" );
				auto annotations = parse_annotations( lex_parts, state );
				bool is_private = false;
				if( lex_parts[0].type == LexTypes::Private or
				    lex_parts[0].type == LexTypes::Public ) {
					// What it applies to was found by collect_names
					is_private = lex_parts[0].type == LexTypes::Private;
					lex_parts.remove_prefix( );
					if( lex_parts[0].type == LexTypes::At ) {
						for( auto &a : parse_annotations( lex_parts, state ) ) {
							annotations.push_back( std::move( a ) );
						}
					}
					auto const next = lex_parts[0].type;
					daw_fail_if(
					  next != LexTypes::Class and next != LexTypes::Variant and
					    next != LexTypes::Const and next != LexTypes::Declare and
					    next != LexTypes::Function and next != LexTypes::Unsafe and
					    next != LexTypes::Alias and next != LexTypes::Enum and
					    not is_word( lex_parts[0], "noinline" ) and
					    not is_word( lex_parts[0], "export" ) and
					    not is_word( lex_parts[0], "customizable" ),
					  "private and public only apply to a class, variant, enum, "
					  "function, const, alias or declare here" );
				}
				bool is_exported = false;
				if( is_word( lex_parts[0], "export" ) ) {
					daw_fail_if( is_private,
					             "export and private cannot be used together" );
					lex_parts.remove_prefix( );
					is_exported = true;
					auto const next = lex_parts[0].type;
					daw_fail_if(
					  next != LexTypes::Class and next != LexTypes::Enum and
					    next != LexTypes::Function and next != LexTypes::Const and
					    next != LexTypes::Unsafe and
					    not is_word( lex_parts[0], "noinline" ),
					  "export only applies to a function, class, enum or const" );
				}
				daw_fail_if( not annotations.empty( ) and
				               lex_parts[0].type != LexTypes::Class and
				               not is_word( lex_parts[0], "customizable" ) and
				               not is_word( lex_parts[0], "customize" ) and
				               lex_parts[0].type != LexTypes::Variant and
				               lex_parts[0].type != LexTypes::Enum,
				             "@annotations at top level are only supported on class, "
				             "variant and enum declarations" );
				if( is_word( lex_parts[0], "import" ) ) {
					// What looks misplaced after an error may only follow from it
					daw_fail_if(
					  ( in_namespace or state.imports_ended ) and not state.has_errors,
					  "An import has to be before everything else in its file" );
					lex_parts.remove_prefix( );
					(void)expect_identifier( lex_parts,
					                         "Expected a library's name after import, "
					                         "which cannot be a keyword" );
					while( accept( lex_parts, LexTypes::Dot ) ) {
						(void)expect_identifier(
						  lex_parts,
						  "Expected a library's name after ., which cannot be a keyword" );
					}
					expect_end_of_statement( lex_parts );
					continue;
				}
				if( lex_parts[0].type != LexTypes::StartOfFile and
				    lex_parts[0].type != LexTypes::EndOfLine ) {
					state.imports_ended = true;
				}
				if( is_word( lex_parts[0], "noinline" ) ) {
					lex_parts.remove_prefix( );
					bool const is_unsafe = accept( lex_parts, LexTypes::Unsafe );
					if( accept( lex_parts, LexTypes::Operator ) ) {
						daw_fail_if( is_exported, "An operator cannot be EXPORTed" );
						add_operator( is_unsafe, true );
						continue;
					}
					check_place( );
					daw_fail_if(
					  lex_parts[0].type != LexTypes::Function,
					  "noinline is only for a function or an operator with a body" );
					daw_fail_if( is_macro_keyword( lex_parts.pop_front( ) ),
					             "A macro cannot be noinline, as it is always expanded" );
					auto f = parse_statement_function( lex_parts,
					                                   state,
					                                   ast::Access::Default,
					                                   is_unsafe,
					                                   false,
					                                   is_exported );
					f->is_noinline = true;
					add( std::move( f ) );
					continue;
				}
				if( is_word( lex_parts[0], "customizable" ) ) {
					lex_parts.remove_prefix( );
					daw_fail_if( lex_parts[0].type != LexTypes::Class,
					             "customizable is only for a class" );
					daw_fail_if( is_exported, "A customizable class cannot be EXPORTed" );
					lex_parts.remove_prefix( );
					check_place( );
					add_class_locals( lex_parts, state );
					daw_fail_if(
					  not annotations.empty( ),
					  "@annotations are for customize blocks, not a customizable class" );
					auto c = parse_statement_class( lex_parts, state, true );
					add( std::move( c ) );
					continue;
				}
				if( is_word( lex_parts[0], "customize" ) ) {
					lex_parts.remove_prefix( );
					check_place( );
					add_class_locals( lex_parts, state );
					auto c = parse_statement_customize(
					  lex_parts,
					  state,
					  std::format( "customize#{}", result.body.size( ) ) );
					c->annotations = std::move( annotations );
					add( std::move( c ) );
					continue;
				}
				auto const keyword = lex_parts.pop_front( );
				switch( keyword.type ) {
				case LexTypes::StartOfFile:
				case LexTypes::EndOfLine:
					break;
				case LexTypes::Namespace: {
					auto name = std::string(
					  expect_identifier( lex_parts, "Expected a namespace name" ) );
					while( accept( lex_parts, LexTypes::Dot ) ) {
						name += "." + std::string( expect_identifier(
						                lex_parts, "Expected a namespace name" ) );
					}
					if( not in_namespace and not is_prelude ) {
						auto const root = name.substr( 0, name.find( '.' ) );
						daw_fail_if( root == "std" and not state.allow_reserved,
						             "namespace std is the standard library's, so nothing "
						             "else can add names to it" );
					}
					expect( lex_parts,
					        LexTypes::EndOfLine,
					        "Expected end of line after namespace" );
					state.namespace_stack.push_back( state.prefix( ) + name );
					parse_top_level( lex_parts, state, result, is_prelude, true );
					state.namespace_stack.pop_back( );
					break;
				}
				case LexTypes::EndNamespace:
					// After an error, its namespace may be what was skipped
					daw_fail_if( not in_namespace and not state.has_errors,
					             "endnamespace without a namespace" );
					expect_end_of_statement( lex_parts );
					if( not in_namespace ) {
						continue;
					}
					return;
				case LexTypes::Alias:
					if( not parse_namespace_alias( lex_parts, state ) ) {
						check_place( );
						add( parse_statement_alias( lex_parts, state, true ) );
					}
					break;
				case LexTypes::Class:
				case LexTypes::Variant: {
					check_place( );
					add_class_locals( lex_parts, state );
					auto c = keyword.type == LexTypes::Variant
					           ? parse_statement_variant( lex_parts, state )
					           : parse_statement_class( lex_parts, state );
					c->is_exported = is_exported;
					c->annotations = std::move( annotations );
					auto constants = std::move( c->constants );
					auto const class_name = c->name;
					add( std::move( c ) );
					// A class's CONSTs are at the top level, named Class.name
					for( auto &k : constants ) {
						k->owner = class_name;
						k->name = class_name + "." + k->name;
						add( std::move( k ) );
					}
					break;
				}
				case LexTypes::Enum: {
					check_place( );
					auto e = parse_statement_enum( lex_parts, state );
					e->is_exported = is_exported;
					e->annotations = std::move( annotations );
					auto names = std::vector<std::pair<std::string, std::uint32_t>>( );
					for( auto const &v : e->values ) {
						names.emplace_back( v.name, v.line );
					}
					auto const enum_name = e->name;
					add( std::move( e ) );
					// Its values are CONSTs at the top level, named Enum.name
					for( std::size_t n = 0; n < names.size( ); ++n ) {
						auto value = daw::make_unique<ast::ASTNodeExpressionValueEnum>(
						  state.prefix( ) + enum_name, n );
						locate( value, names[n].second, state );
						auto k = daw::make_unique<ast::ASTNodeStatementConst>(
						  enum_name + "." + names[n].first, std::move( value ) );
						locate( k, names[n].second, state );
						add( std::move( k ) );
					}
					break;
				}
				case LexTypes::Const: {
					check_place( );
					auto k = parse_statement_const( lex_parts, state );
					k->is_exported = is_exported;
					add( std::move( k ) );
					break;
				}
				case LexTypes::Declare:
					check_place( );
					add( parse_statement_declare( lex_parts, state ) );
					break;
				case LexTypes::Function: {
					bool const is_macro = is_macro_keyword( keyword );
					daw_fail_if( is_exported and is_macro, "A macro cannot be EXPORTed" );
					check_place( );
					add( parse_statement_function( lex_parts,
					                               state,
					                               ast::Access::Default,
					                               false,
					                               is_macro,
					                               is_exported ) );
					break;
				}
				case LexTypes::Operator:
					add_operator( false );
					break;
				case LexTypes::Unsafe:
					if( lex_parts[0].type == LexTypes::Function ) {
						bool const is_macro = is_macro_keyword( lex_parts.pop_front( ) );
						daw_fail_if( is_exported and is_macro,
						             "A macro cannot be EXPORTed" );
						check_place( );
						add( parse_statement_function( lex_parts,
						                               state,
						                               ast::Access::Default,
						                               true,
						                               is_macro,
						                               is_exported ) );
					} else {
						daw_fail_if( is_exported, "An operator cannot be EXPORTed" );
						expect( lex_parts,
						        LexTypes::Operator,
						        "unsafe must be followed by function or operator" );
						add_operator( true );
					}
					break;
				case LexTypes::ReadOnly:
					impl::do_error(
					  "There are no global variables; readonly var is not allowed at the "
					  "top "
					  "level.  Use const for constants" );
				case LexTypes::Var:
					impl::do_error(
					  "There are no global variables; var is not allowed at the top "
					  "level.  Use const for constants" );
				case LexTypes::Let:
					impl::do_error( "let is reserved.  Use var to declare a variable" );
				case LexTypes::Cache:
					impl::do_error( "cache only applies to class members" );
				case LexTypes::Unknown:
				case LexTypes::As:
				case LexTypes::At:
				case LexTypes::Block:
				case LexTypes::Break:
				case LexTypes::Case:
				case LexTypes::Catch:
				case LexTypes::Comma:
				case LexTypes::Continue:
				case LexTypes::Default:
				case LexTypes::Dot:
				case LexTypes::Else:
				case LexTypes::ElseIf:
				case LexTypes::EndBlock:
				case LexTypes::EndClass:
				case LexTypes::EndVariant:
				case LexTypes::EndEnum:
				case LexTypes::EndFunction:
				case LexTypes::EndIf:
				case LexTypes::EndLoop:
				case LexTypes::EndOfFile:
				case LexTypes::EndOperator:
				case LexTypes::EndScope:
				case LexTypes::EndSwitch:
				case LexTypes::EndTry:
				case LexTypes::Equal:
				case LexTypes::False:
				case LexTypes::Finally:
				case LexTypes::For:
				case LexTypes::ForEach:
				case LexTypes::Identifier:
				case LexTypes::If:
				case LexTypes::In:
				case LexTypes::Inf:
				case LexTypes::Integer:
				case LexTypes::InterpolatedString:
				case LexTypes::InterpolationEnd:
				case LexTypes::InterpolationHole:
				case LexTypes::Intrinsic:
				case LexTypes::Is:
				case LexTypes::LeftBracket:
				case LexTypes::LeftCurlyBracket:
				case LexTypes::LeftSquareBracket:
				case LexTypes::Lib:
				case LexTypes::Loop:
				case LexTypes::Mutable:
				case LexTypes::NaN:
				case LexTypes::Next:
				case LexTypes::Number:
				case LexTypes::OperatorPrecedence:
				case LexTypes::Private:
				case LexTypes::Public:
				case LexTypes::Repeat:
				case LexTypes::Return:
				case LexTypes::RightBracket:
				case LexTypes::RightCurlyBracket:
				case LexTypes::RightSquareBracket:
				case LexTypes::Step:
				case LexTypes::String:
				case LexTypes::Switch:
				case LexTypes::TailReturn:
				case LexTypes::Then:
				case LexTypes::Throw:
				case LexTypes::To:
				case LexTypes::True:
				case LexTypes::Try:
				case LexTypes::Until:
				case LexTypes::WEnd:
				case LexTypes::While:
				default:
					impl::do_error(
					  "Only class, enum, function, operator, alias, const, declare and "
					  "namespace are allowed at the top level" );
				}
			} catch( impl::compile_error &e ) {
				if( not state.on_error ) {
					throw;
				}
				locate_at_token( e, lex_parts, state.file );
				state.on_error( e );
				state.has_errors = true;
				state.namespace_stack.resize( namespaces );
				state.open_blocks.resize( blocks );
				// A variable of an unfinished block may be used after the error
				state.warnings.erase( state.warnings.begin( ) +
				                        static_cast<std::ptrdiff_t>( warnings ),
				                      state.warnings.end( ) );
				state.loop_depth = 0;
				state.catch_depth = 0;
				state.bracket_depth = 0;
				state.in_point = false;
				state.in_block = false;
				state.current_class.clear( );
				// A namespace that is not ended has had all that is in it parsed
				auto first = start;
				while( first[0].type == LexTypes::StartOfFile or
				       first[0].type == LexTypes::EndOfLine ) {
					first.remove_prefix( );
				}
				if( first[0].type == LexTypes::Namespace and
				    lex_parts[0].type == LexTypes::EndOfFile ) {
					continue;
				}
				lex_parts = start;
				skip_declaration( lex_parts );
			}
		}
		daw_fail_if( in_namespace, "Expected endnamespace" );
	}
	void add_operators( parser_state &state,
	                    std::vector<operator_reg_item> const &operators ) {
		for( auto const &op : operators ) {
			state.register_operator_def( op.name, op.type, op.precedence );
		}
	}
	/// Parses the files of a unit.  parsed has the units before it, which
	/// include all that it imports
	void parse_unit( sources &all, std::size_t unit,
	                 std::map<std::size_t, unit_names> &parsed,
	                 parser_state &state, ast::ASTNodeBlock &result ) {
		auto const &files = all.units[unit].files;
		// The libraries that come with the compiler are as the prelude is, and only
		// differ in having to be imported
		bool const is_prelude = all.units[unit].is_system;
		auto &own = parsed[unit];
		auto tokens_of = [&]( ast::SourceFile f ) {
			auto &tokens = all.files[static_cast<std::size_t>( f )].tokens;
			return lexer_range( tokens.data( ), tokens.size( ) );
		};
		state.library = is_prelude ? std::string( ) : all.units[unit].name;
		state.namespaces.clear( );
		state.class_constants.clear( );
		state.class_aliases.clear( );
		for( auto const f : files ) {
			auto tokens = tokens_of( f );
			collect_namespaces( tokens, state );
			at_token( lexer_range( ), f, [&] {
				collect_names( tokens, own.names );
			} );
		}
		own.namespaces = state.namespaces;
		own.class_constants = state.class_constants;
		own.class_aliases = state.class_aliases;
		state.own_namespaces = own.namespaces;
		state.declared = own.names.declared;
		// Operators are known before any file is parsed, so that one can be used
		// above its declaration and in the other files.  Those that are imported
		// come first, as they have their precedence already
		if( unit != sources::prelude_unit ) {
			add_operators( state, parsed.at( sources::prelude_unit ).operators );
		}
		// A library, and the libraries that are in its directory
		auto const for_each_in =
		  [&]( auto &&self, std::size_t n, auto const &use ) -> void {
			use( n );
			for( auto const child : all.units[n].children ) {
				self( self, child, use );
			}
		};
		auto const for_own_imports = [&]( auto const &use ) {
			for( auto const child : all.units[unit].children ) {
				for_each_in( for_each_in, child, use );
			}
		};
		auto const use_operators = [&]( std::size_t n ) {
			add_operators( state, parsed.at( n ).operators );
		};
		for_own_imports( use_operators );
		for( auto const f : files ) {
			for( auto const &import : all.file( f ).imports ) {
				for_each_in( for_each_in, import.unit, use_operators );
			}
		}
		// A definition without a precedence takes that of another
		for( bool const with_precedence : { true, false } ) {
			for( auto const &op : own.names.operators ) {
				if( op.precedence.has_value( ) != with_precedence or
				    state.find_op( op.name, op.type ) ) {
					continue;
				}
				auto const otherwise = op.type == operator_type::Prefix
				                         ? prefix_precedence
				                         : default_infix_precedence;
				state.register_operator_def(
				  op.name, op.type, op.precedence.value_or( otherwise ) );
			}
		}
		for( auto const f : files ) {
			// Each file sees what it imports
			state.namespaces = own.namespaces;
			state.class_constants = own.class_constants;
			state.class_aliases = own.class_aliases;
			state.type_forwards = own.names.type_forwards;
			state.plain_forwards = own.names.plain_forwards;
			state.forward_targets = own.names.declared;
			state.forward_classes = own.names.classes;
			state.namespace_aliases.clear( );
			state.private_names = own.names.private_names;
			state.libraries.clear( );
			state.imports_ended = false;
			for( auto const &import : all.file( f ).imports ) {
				state.libraries[import.name] = true;
			}
			state.declared = own.names.declared;
			auto see = [&]( std::size_t n ) {
				auto const &other = parsed.at( n );
				state.namespaces.insert( other.namespaces.begin( ),
				                         other.namespaces.end( ) );
				state.class_constants.insert( other.class_constants.begin( ),
				                              other.class_constants.end( ) );
				state.class_aliases.insert( other.class_aliases.begin( ),
				                            other.class_aliases.end( ) );
				state.type_forwards.insert( other.names.type_forwards.begin( ),
				                            other.names.type_forwards.end( ) );
				state.plain_forwards.insert( other.names.plain_forwards.begin( ),
				                             other.names.plain_forwards.end( ) );
				state.forward_classes.insert( other.names.classes.begin( ),
				                              other.names.classes.end( ) );
				state.forward_targets.insert( other.names.declared.begin( ),
				                              other.names.declared.end( ) );
				state.private_names.insert( other.names.private_names.begin( ),
				                            other.names.private_names.end( ) );
				// A namespace can be in many libraries, each of which uses the
				// others' names in it as it does its own
				for( auto const &name : other.names.declared ) {
					if( name.find( '.' ) != std::string::npos ) {
						state.declared.insert( name );
					}
				}
				add_operators( state, other.operators );
			};
			if( unit != sources::prelude_unit ) {
				see( sources::prelude_unit );
			}
			auto seen = std::set<std::size_t>{ unit };
			auto const use = [&]( std::size_t n ) {
				if( seen.insert( n ).second ) {
					see( n );
				}
			};
			for_own_imports( use );
			for( auto const &import : all.file( f ).imports ) {
				for_each_in( for_each_in, import.unit, use );
			}
			// What the libraries that are not imported have, for the error when it
			// is used.  A namespace can be in them and in what is imported
			state.not_imported.clear( );
			state.not_imported_namespaces.clear( );
			for( auto const n : all.libraries ) {
				auto const found = parsed.find( n );
				if( all.units[n].is_system or seen.contains( n ) or
				    found == parsed.end( ) ) {
					continue;
				}
				for( auto const &name : found->second.names.declared ) {
					if( not state.declared.contains( name ) ) {
						state.not_imported.emplace( name, all.units[n].name );
					}
				}
				for( auto const &name : found->second.namespaces ) {
					if( not state.namespaces.contains( name ) ) {
						state.not_imported_namespaces.emplace( name, all.units[n].name );
					}
				}
			}
			state.file = f;
			auto lex_parts = tokens_of( f );
			at_token( lex_parts, f, [&] {
				parse_top_level( lex_parts, state, result, is_prelude );
			} );
		}
		for( auto const &op : state.operators ) {
			own.operators.push_back( op.reg_item );
		}
	}
	/// The operators provided by the compiler.  The rest are defined in the
	/// prelude
	void register_builtin_operators( parser_state &state ) {
		state.register_operator_def( "!", operator_type::Prefix, 2 );
		state.register_operator_def( "*", operator_type::Infix, 3 );
		state.register_operator_def( "/", operator_type::Infix, 3 );
		state.register_operator_def( "%", operator_type::Infix, 3 );
		state.register_operator_def( "+", operator_type::Infix, 4 );
		state.register_operator_def( "-", operator_type::Infix, 4 );
		state.register_operator_def( "<<", operator_type::Infix, 5 );
		state.register_operator_def( ">>", operator_type::Infix, 5 );
		state.register_operator_def( "&", operator_type::Infix, 6 );
		state.register_operator_def( "^", operator_type::Infix, 7 );
		state.register_operator_def( "|", operator_type::Infix, 8 );
		state.register_operator_def( "=", operator_type::Infix, 10 );
		state.register_operator_def( "<>", operator_type::Infix, 10 );
		state.register_operator_def( "<", operator_type::Infix, 10 );
		state.register_operator_def( "<=", operator_type::Infix, 10 );
		state.register_operator_def( ">", operator_type::Infix, 10 );
		state.register_operator_def( ">=", operator_type::Infix, 10 );
		state.register_operator_def( "not", operator_type::Prefix, 11 );
		state.register_operator_def( "and", operator_type::Infix, 12 );
		state.register_operator_def( "and_nss", operator_type::Infix, 12 );
		state.register_operator_def( "xor", operator_type::Infix, 13 );
		state.register_operator_def( "or", operator_type::Infix, 14 );
		state.register_operator_def( "or_nss", operator_type::Infix, 14 );
	}
} // namespace daw::basically::parser::detail

namespace daw::basically::parser {
	ast::ASTNodeBlockPtr
	parse( sources &all, bool allow_reserved,
	       std::function<void( impl::compile_error const & )> on_error ) {
		if( not allow_reserved ) {
			// Names starting with __ are the prelude's, such as its utf8proc
			// intrinsics
			for( std::size_t n = 0; n < all.files.size( ); ++n ) {
				auto const file = static_cast<ast::SourceFile>( n );
				if( ast::is_system( file ) ) {
					continue;
				}
				auto given = std::set<std::string>( );
				for( auto const &part : all.file( file ).tokens ) {
					impl::error_location =
					  impl::source_location{ part.line, part.column, file };
					if( part.type != LexTypes::Identifier or
					    not part.part.starts_with( "__" ) or
					    not given.insert( std::string( part.part ) ).second ) {
						continue;
					}
					auto const message =
					  "Names starting with __ are reserved for the prelude: " + part.part;
					if( not on_error ) {
						impl::do_error( message );
					}
					on_error( impl::compile_error( message, impl::error_location ) );
				}
			}
			impl::error_location = { };
		}
		auto result = daw::make_unique<ast::ASTNodeBlock>( );
		auto parsed = std::map<std::size_t, detail::unit_names>( );
		auto generated = daw::vector<ast::ASTNodePtr>( );
		auto asm_count = std::size_t{ 0 };
		auto parse_one = [&]( std::size_t unit ) {
			// Its own state, so that it only sees what it imports
			auto state = parser::parser_state( );
			state.allow_reserved = allow_reserved;
			state.on_error = on_error;
			state.sources = &all;
			state.asm_count = asm_count;
			detail::register_builtin_operators( state );
			detail::parse_unit( all, unit, parsed, state, *result );
			all.warnings.insert(
			  all.warnings.end( ), state.warnings.begin( ), state.warnings.end( ) );
			asm_count = state.asm_count;
			for( auto &node : state.generated ) {
				generated.push_back( std::move( node ) );
			}
		};
		parse_one( sources::prelude_unit );
		for( auto const library : all.libraries ) {
			parse_one( library );
		}
		parse_one( sources::program_unit );
		for( auto &node : generated ) {
			result->append( std::move( node ) );
		}
		std::ranges::sort( all.warnings, { }, []( parse_warning const &w ) {
			return std::tuple( w.where.file, w.where.line, w.where.column );
		} );
		// A FOR loop parses its TO and STEP twice, which finds what is in them
		// twice
		auto const repeats = std::ranges::unique(
		  all.warnings, []( parse_warning const &l, parse_warning const &r ) {
			  return std::tuple( l.where.file, l.where.line, l.where.column ) ==
			           std::tuple( r.where.file, r.where.line, r.where.column ) and
			         l.message == r.message;
		  } );
		all.warnings.erase( repeats.begin( ), repeats.end( ) );
		return result;
	}
} // namespace daw::basically::parser
