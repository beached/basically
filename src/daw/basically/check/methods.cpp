// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#include "checker.h"

namespace daw::basically::check::detail {
	/// Whether an array CONST of the type can be read-only data: numbers,
	/// Booleans, Char8s and Bytes
	bool checker::plain_element( TypePtr element ) {
		auto const kind = get_type_info( element ).kind;
		return is_numeric( element ) or kind == TypeKind::Boolean or
		       kind == TypeKind::Char8 or kind == TypeKind::Byte or
		       kind == TypeKind::Enum;
	}
	/// Whether an array literal's element is a constant: a literal, or a
	/// CONST of one
	bool checker::constant_element( ASTNodeExpression const &e ) {
		if( is_untyped_literal( e ) or
		    ast::dyn_cast<ASTNodeExpressionValueInteger>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionValueFloat>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionValueBoolean>( &e ) or
		    ast::dyn_cast<ASTNodeExpressionValueEnum>( &e ) ) {
			return true;
		}
		if( auto const *b = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); b ) {
			return constant_element( *b->expression );
		}
		if( auto const *cv = ast::dyn_cast<ASTNodeExpressionConvert>( &e );
		    cv and not cv->target and cv->checked_type and
		    not is_object( cv->checked_type ) and
		    not is_enum( cv->checked_type ) and
		    get_type_info( cv->checked_type ).kind != TypeKind::CodePoint and
		    cv->expression->checked_type ) {
			if( is_integer( cv->checked_type ) and
			    is_numeric( cv->expression->checked_type ) ) {
				auto const value = literal_value( *cv->expression );
				return value and integer_fits( *value, cv->checked_type );
			}
			if( implicitly_convertible( cv->expression->checked_type,
			                            cv->checked_type ) ) {
				return constant_element( *cv->expression );
			}
		}
		if( auto const *i = ast::dyn_cast<ASTNodeIdentifier>( &e ); i ) {
			auto const *c = ast::dyn_cast<ASTNodeStatementConst>( i->declaration );
			return c and constant_element( value_of( c ) );
		}
		return false;
	}
	/// obj[indices] = value for a class calls its OPERATOR []=.  Null when
	/// the target is not an element of a class
	TypePtr checker::check_element_assignment(
	  ASTNodeExpressionOperatorBuiltinAssignment &a ) {
		auto *left = a.left.get( );
		while( auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( left ) ) {
			left = b->expression.get( );
		}
		auto *ix = ast::dyn_cast<ASTNodeExpressionIndex>( left );
		if( not ix ) {
			return nullptr;
		}
		if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( ix->target.get( ) );
		    id and not names_a_value( id->identifier_name ) and
		    find_type( id->identifier_name, 0 ) ) {
			// Type[count], which is not assignable
			return nullptr;
		}
		auto t = check_expr( *ix->target, nullptr );
		auto *ci = t ? class_of( t ) : nullptr;
		if( not ci ) {
			return nullptr;
		}
		auto args = std::vector<ASTNodeExpression *>( );
		for( auto &i : ix->indices ) {
			args.push_back( i.get( ) );
		}
		auto const element_index = pack_index( *ci, args );
		args.push_back( a.right.get( ) );
		auto candidates = std::vector<ASTNodeStatementFunctionUser *>( );
		for( auto *f : ci->setters ) {
			if( accepts_count( *f, args.size( ) ) and
			    ( not element_index or f->pack_index == *element_index ) ) {
				candidates.push_back( f );
			}
		}
		fail_if( candidates.empty( ),
		         std::format(
		           "class {} has no operator []= taking {} index{} and a value, "
		           "so its elements cannot be assigned",
		           ci->decl->name,
		           ix->indices.size( ),
		           ix->indices.size( ) == 1 ? "" : "es" ) );
		auto *setter = resolve_among(
		  ci->decl->name + ".[]=", "operator", candidates, args, nullptr );
		check_access( setter->access,
		              *ci,
		              std::format( "operator []= of {}", ci->decl->name ) );
		auto const *root = lvalue_root( *ix->target );
		fail_if( not root,
		         "Only a variable, or a member or element of one, can be "
		         "assigned to" );
		ix->setter = setter;
		ix->assigned = true;
		auto element = setter->params.back( )->checked_type;
		for( auto *l = a.left.get( ); l; ) {
			l->checked_type = element;
			auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( l );
			l = b ? b->expression.get( ) : nullptr;
		}
		return element;
	}
	/// Whether a constructor can be called with one argument of type from,
	/// for AS.  generic is set when its parameter has no type
	bool checker::converts_from( ASTNodeStatementFunctionUser const &f,
	                             TypePtr from, bool literal, bool generic ) {
		if( not accepts_count( f, 1 ) or f.params[0]->is_mutable or
		    missing_names.contains( &f ) ) {
			return false;
		}
		auto const &param = *f.params[0];
		if( not param.type ) {
			return generic;
		}
		return not generic and
		       ( implicitly_convertible( from, param.checked_type ) or
		         ( literal and is_numeric( param.checked_type ) ) );
	}
	bool checker::is_char8_view_source( TypePtr t ) {
		if( not t ) {
			return false;
		}
		auto const char8 = prog.types.get( "Char8" );
		if( t == prog.string_type ) {
			return true;
		}
		if( ( is_array( t ) and t->rank == 1 and
		      prog.types.element_of( t ) == char8 ) or
		    ( is_fixed_array( t ) and t->extents.size( ) == 1 and
		      prog.types.element_of( t ) == char8 ) ) {
			return true;
		}
		if( auto *ci = class_of( t ); ci ) {
			return ci->is_view and ci->is_contiguous_view and
			       ci->view_element_type == char8;
		}
		return false;
	}
	bool checker::can_user_implicitly_convert( TypePtr from, TypePtr to ) {
		if( not from or not to or from == to ) {
			return false;
		}
		if( is_function_conversion( from, to ) ) {
			return true;
		}
		if( auto *dst = class_of( to ); dst ) {
			if( dst->decl->name == "std.Char8View" and
			    ast::is_system( dst->decl->file ) and is_char8_view_source( from ) ) {
				return true;
			}
			if( dst->decl->name == "std.CStringView" and
			    ast::is_system( dst->decl->file ) and
			    ( from == prog.string_type or
			      from == find_type( "std.CString", 0 ) ) ) {
				return true;
			}
			ensure_signed( *dst );
			for( auto *f : dst->constructors ) {
				if( f->is_implicit and
				    ( f->access != Access::Private or written_in( dst->decl ) ) and
				    converts_from( *f, from, false, false ) ) {
					return true;
				}
			}
		}
		if( auto *src = class_of( from ); src ) {
			ensure_signed( *src );
			for( auto *f : src->conversions ) {
				if( f->is_implicit and f->checked_result_type == to and
				    ( f->access != Access::Private or written_in( src->decl ) ) ) {
					return true;
				}
			}
		}
		return false;
	}
	bool checker::apply_implicit_conversion( ASTNodeExpressionPtr &expr,
	                                         TypePtr to, bool allow_temp_view ) {
		if( not expr or not to ) {
			return false;
		}
		auto const from = expr->checked_type;
		if( not from or from == to or implicitly_convertible( from, to ) or
		    views_as( from, to ) ) {
			return false;
		}
		if( not can_user_implicitly_convert( from, to ) ) {
			return false;
		}
		if( is_function_conversion( from, to ) ) {
			make_function_value( expr, to );
			return true;
		}
		auto const line = expr->line;
		auto const file = expr->file;
		if( auto *dst = class_of( to );
		    dst and dst->decl->name == "std.Char8View" and
		    ast::is_system( dst->decl->file ) and is_char8_view_source( from ) ) {
			auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
			  std::move( expr ), "char8_view", daw::vector<ASTNodeExpressionPtr>( ) );
			mc->line = line;
			mc->file = file;
			mc->allow_temp_view = allow_temp_view;
			expr = std::move( mc );
			(void)check_expr( *expr, to );
			return true;
		}
		if( auto *dst = class_of( to );
		    dst and dst->decl->name == "std.CStringView" and
		    ast::is_system( dst->decl->file ) and
		    ( from == prog.string_type or
		      from == find_type( "std.CString", 0 ) ) ) {
			auto mc = daw::make_unique<ASTNodeExpressionMethodCall>(
			  std::move( expr ),
			  "c_string_view",
			  daw::vector<ASTNodeExpressionPtr>( ) );
			mc->line = line;
			mc->file = file;
			mc->allow_temp_view = allow_temp_view;
			expr = std::move( mc );
			(void)check_expr( *expr, to );
			return true;
		}
		auto type_node =
		  daw::make_unique<ASTNodeExpressionTypeName>( to->identifier, to->rank );
		type_node->line = line;
		type_node->file = file;
		auto cv = daw::make_unique<ASTNodeExpressionConvert>(
		  std::move( expr ), std::move( type_node ) );
		cv->line = line;
		cv->file = file;
		cv->checked_type = check_conversion( *cv, from, to );
		expr = std::move( cv );
		return true;
	}
	void checker::apply_implicit_conversions(
	  daw::vector<ASTNodeExpressionPtr> &params,
	  ASTNodeStatementFunctionUser const &target ) {
		for( std::size_t n = 0; n < params.size( ) and n < target.params.size( );
		     ++n ) {
			auto const &param = target.params[n];
			if( param->type and not param->is_mutable ) {
				(void)apply_implicit_conversion( params[n], param->checked_type, true );
			}
		}
	}
	/// value AS Type, for a conversion that is not built in: the value's
	/// OPERATOR AS Type, or else a constructor of Type that takes the
	/// value.  A constructor with an untyped parameter is used only when
	/// nothing else converts
	TypePtr checker::check_conversion( ASTNodeExpressionConvert &c, TypePtr from,
	                                   TypePtr to ) {
		auto const describe = std::format(
		  "conversion from {} to {}", type_name( from ), type_name( to ) );
		if( auto *source = class_of( from ); source ) {
			for( auto *f : source->conversions ) {
				if( f->checked_result_type == to ) {
					check_access( f->access,
					              *source,
					              std::format( "operator as {} of {}",
					                           type_name( to ),
					                           source->decl->name ) );
					ensure_checked( *f );
					c.target = f;
				}
			}
		}
		auto *target = class_of( to );
		bool const literal = is_untyped_literal( *c.expression );
		auto typed = std::vector<ASTNodeStatementFunctionUser *>( );
		auto generic = std::vector<ASTNodeStatementFunctionUser *>( );
		if( target ) {
			for( auto *f : target->constructors ) {
				if( not f->type_params.empty( ) ) {
					auto why = std::string( );
					auto *bound = candidate( *f,
					                         { c.expression.get( ) },
					                         daw::vector<ast::TypeArgument>( ),
					                         why );
					// One for any T that its WHERE does not allow this T for is not a
					// conversion from it.  When only a part of the type is worked out,
					// what the WHERE needs is the reason to give
					bool const other_types =
					  bound and bound->where and not bound->params.empty( ) and
					  bound->params[0]->deduced == ast::Deduced::Whole and
					  not unmet_where( *bound, { from } ).empty( );
					if( bound and not other_types and not bound->params[0]->is_mutable ) {
						generic.push_back( bound );
					}
				} else if( converts_from( *f, from, literal, false ) ) {
					typed.push_back( f );
				} else if( converts_from( *f, from, literal, true ) ) {
					generic.push_back( f );
				}
			}
		}
		fail_if(
		  c.target and not typed.empty( ),
		  std::format( "For the {}, class {} has operator as {} and class {} has a "
			             "constructor taking a {}.  Declare it once",
		               describe,
		               type_name( from ),
		               type_name( to ),
		               type_name( to ),
		               type_name( from ) ) );
		if( c.target ) {
			return to;
		}
		auto const &candidates = typed.empty( ) ? generic : typed;
		if( candidates.empty( ) ) {
			auto how = std::vector<std::string>( );
			if( class_of( from ) ) {
				how.push_back( std::format(
				  "operator as {} in class {}", type_name( to ), type_name( from ) ) );
			}
			if( target ) {
				how.push_back( std::format( "a constructor {}( value as {} )",
				                            type_name( to ),
				                            type_name( from ) ) );
			}
			fail_if(
			  how.empty( ),
			  std::format( "There is no {}.  Write a function for it", describe ) );
			fail(
			  std::format( "There is no {}.  Declare {}",
			               describe,
			               how.size( ) == 1 ? how[0] : how[0] + ", or " + how[1] ) );
		}
		ensure_members_for_construction( *target );
		c.constructor = resolve_among( target->decl->name,
		                               "constructor",
		                               candidates,
		                               { c.expression.get( ) },
		                               nullptr );
		check_access( c.constructor->access,
		              *target,
		              std::format( "This constructor of {}", target->decl->name ) );
		return to;
	}
	/// Whether only one dimensional arrays have the method
	bool checker::one_dimensional( ArrayMethod m ) {
		switch( m ) {
		case ArrayMethod::Append:
		case ArrayMethod::AppendAll:
		case ArrayMethod::Insert:
		case ArrayMethod::Remove:
		case ArrayMethod::Pop:
		case ArrayMethod::Reserve:
		case ArrayMethod::Reverse:
		case ArrayMethod::Slice:
			return true;
		case ArrayMethod::None:
		case ArrayMethod::Size:
		case ArrayMethod::IsEmpty:
		case ArrayMethod::Rank:
		case ArrayMethod::Resize:
		case ArrayMethod::Clear:
		case ArrayMethod::Fill:
			return false;
		}
		return false;
	}
	/// The methods a fixed array has: none that change its size
	void checker::check_fixed_method( ASTNodeExpressionMethodCall const &m,
	                                  TypePtr t ) {
		auto const dims = t->extents.size( );
		switch( m.array_method ) {
		case ArrayMethod::Size:
			if( m.params.size( ) == 1 ) {
				if( auto const k = constant_extent( *m.params[0] ); k ) {
					fail_if( *k < 0 or *k >= static_cast<__int128>( dims ),
					         std::format(
					           "size( {} ) is out of range: a {} has dimensions 0 to {}",
					           static_cast<long long>( *k ),
					           type_name( t ),
					           dims - 1 ) );
				}
			}
			return;
		case ArrayMethod::IsEmpty:
		case ArrayMethod::Rank:
		case ArrayMethod::Fill:
			return;
		case ArrayMethod::Reverse:
		case ArrayMethod::Slice:
			fail_if( dims != 1,
			         std::format( "{}( ) needs a one dimensional array, not a {}",
			                      m.method,
			                      type_name( t ) ) );
			return;
		case ArrayMethod::Append:
		case ArrayMethod::AppendAll:
		case ArrayMethod::Insert:
		case ArrayMethod::Remove:
		case ArrayMethod::Pop:
		case ArrayMethod::Resize:
		case ArrayMethod::Clear:
		case ArrayMethod::Reserve:
			fail( std::format(
			  "{}( ) changes the size of an array, and a {} has a fixed size; "
			  "use an array whose size can change, {}",
			  m.method,
			  type_name( t ),
			  type_name( prog.types.dynamic_of( t ) ) ) );
		case ArrayMethod::None:
			break;
		}
	}
	bool checker::is_prelude_array_method( std::string_view name ) {
		return std::find( std::begin( prelude_array_methods ),
		                  std::end( prelude_array_methods ),
		                  name ) != std::end( prelude_array_methods );
	}
	/// What a predicate of the prelude says about types
	bool checker::prelude_predicate( std::string_view name,
	                                 std::initializer_list<TypePtr> types ) {
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		for( auto const t : types ) {
			args.push_back(
			  daw::make_unique<ASTNodeExpressionTypeName>( t->display_name( ) ) );
		}
		auto call = ASTNodeExpressionFunctionCall( name, std::move( args ) );
		(void)check_expr( call, nullptr );
		daw_fail_if( not call.constant_result, "Expected a predicate about types" );
		return *call.constant_result;
	}
	TypePtr checker::check_prelude_array_method( ASTNodeExpressionMethodCall &m,
	                                             TypePtr t ) {
		bool const searches = m.method == "find" or m.method == "contains";
		bool const finds_any = m.method == "find_any";
		bool const matches = m.method == "matches_at";
		auto const n = m.params.size( );
		fail_if( n < ( matches                 ? 2U
		               : searches or finds_any ? 1U
		                                       : 0U ) or
		           n > ( m.method == "find" or finds_any or matches ? 2U : 1U ),
		         std::format( "{}() of an array does not take {} argument{}",
		                      m.method,
		                      n,
		                      n == 1 ? "" : "s" ) );
		fail_if( m.method != "contains" and
		           std::max<std::size_t>( t->rank, t->extents.size( ) ) != 1,
		         std::format( "{}( ) needs a one dimensional array, not a {}",
		                      m.method,
		                      type_name( t ) ) );
		auto const element = prog.types.element_of( t );
		auto name = "__array_" + m.method;
		// Text and bytes can be searched for the units of a String
		auto const kind = get_type_info( element ).kind;
		bool const has_text = kind == TypeKind::Char8 or kind == TypeKind::Byte;
		if( finds_any or matches ) {
			if( matches ) {
				check_int64( *m.params[0], "The index of matches_at()" );
			}
			auto &other = *m.params[matches ? 1 : 0];
			auto const given = check_expr( other, prog.types.dynamic_of( t ) );
			if( has_text and given == prog.string_type ) {
				name += "_text";
			} else {
				fail_if(
				  not given or not( is_array( given ) or is_fixed_array( given ) ) or
				    std::max<std::size_t>( given->rank, given->extents.size( ) ) != 1 or
				    prog.types.element_of( given ) != element,
				  std::format( "{}() of a {} needs a {}[]{}, not a {}",
				               m.method,
				               type_name( t ),
				               type_name( element ),
				               has_text ? " or a String" : "",
				               type_name( given ) ) );
				fail_if( not prelude_predicate( "__can_find", { element } ),
				         std::format( "{}( ) needs an operator = for {}",
				                      m.method,
				                      type_name( element ) ) );
			}
		} else if( searches ) {
			// A value to look for, or a function that tests an element
			auto const given = check_expr( *m.params[0], element );
			auto const *ci = given and given != element ? class_of( given ) : nullptr;
			if( ci and has_call_operator( *ci ) ) {
				name += "_if";
				fail_if(
				  not prelude_predicate( "__tests", { given, element } ),
				  std::format(
				    "The function given to {}( ) has to take a {} and give a Boolean",
				    m.method,
				    type_name( element ) ) );
			} else if( has_text and given == prog.string_type ) {
				fail_if( std::max<std::size_t>( t->rank, t->extents.size( ) ) != 1,
				         std::format(
				           "{}( ) of a String needs a one dimensional array, not a {}",
				           m.method,
				           type_name( t ) ) );
				name += "_text";
			} else {
				fail_if( not prelude_predicate( "__can_find", { element } ),
				         std::format( "{0}( ) needs an operator = for {1}, or a "
				                      "function that takes a {1} and gives "
				                      "a Boolean",
				                      m.method,
				                      type_name( element ) ) );
				require_convertible(
				  given, element, std::format( "The value of {}()", m.method ) );
				if( given != element or is_untyped_literal( *m.params[0] ) ) {
					auto const line = m.params[0]->line;
					auto const file = m.params[0]->file;
					m.params[0] = daw::make_unique<ASTNodeExpressionConvert>(
					  std::move( m.params[0] ),
					  daw::make_unique<ASTNodeExpressionTypeName>(
					    element->display_name( ) ) );
					m.params[0]->line = line;
					m.params[0]->file = file;
				}
			}
		} else {
			if( auto const *constant = constant_root( *m.object ); constant ) {
				fail(
				  std::format( "{}( ) changes the array, and a const cannot be "
					             "changed; change a copy, such "
					             "as var copy = {}",
					             m.method,
				               constant->name ) );
			}
			if( n == 0 ) {
				fail_if( not prelude_predicate( "__has_less", { element } ),
				         std::format( "{0}( ) needs an operator < for {1}, or a "
				                      "function that takes two of them and "
				                      "gives whether the first comes before the second",
				                      m.method,
				                      type_name( element ) ) );
			} else {
				name += "_by";
				auto const given = check_expr( *m.params[0], nullptr );
				auto const *ci = given ? class_of( given ) : nullptr;
				fail_if( not ci or not has_call_operator( *ci ) or
				           not prelude_predicate( "__orders", { given, element } ),
				         std::format( "{}( ) needs a function that takes two {} values "
				                      "and gives a Boolean: whether "
				                      "the first comes before the second",
				                      m.method,
				                      type_name( element ) ) );
			}
		}
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back( std::move( m.object ) );
		for( auto &p : m.params ) {
			args.push_back( std::move( p ) );
		}
		m.params = daw::vector<ASTNodeExpressionPtr>( );
		m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  name, std::move( args ) );
		m.object_call->line = m.line;
		m.object_call->file = m.file;
		return check_expr( *m.object_call, nullptr );
	}
	/// The member functions of integers: an operation, which can say what it
	/// does when its result does not fit

	std::span<checker::integer_operation const> checker::integer_operations( ) {
		using enum IntegerArgument;
		using enum IntegerSign;
		static constexpr integer_operation operations[] = {
		  { "add", Modes, SameType, Either },
		  { "sub", Modes, SameType, Either },
		  { "mul", Modes, SameType, Either },
		  { "div", Modes, SameType, Either },
		  { "rem", Modes, SameType, Either },
		  { "negate", Modes, None, Signed },
		  { "div_euclid", Plain | Modes, SameType, Either },
		  { "rem_euclid", Plain | Modes, SameType, Either },
		  { "pow", Plain | Modes, Count, Either },
		  { "abs", Plain | Modes, None, Signed },
		  { "shl", Checked | Wrapped | Overflowing | Try, Count, Either },
		  { "shr", Checked | Wrapped | Overflowing | Try, Count, Either },
		  { "unsigned_abs", Plain, None, Signed },
		  { "abs_diff", Plain, SameType, Either },
		  { "add_carrying", Plain, AndCarry, Unsigned, true },
		  { "sub_borrowing", Plain, AndCarry, Unsigned, true },
		  { "mul_carrying", Plain, ThreeOfSameType, Unsigned, true },
		  { "signum", Plain, None, Signed },
		  { "is_positive", Plain, None, Signed },
		  { "is_negative", Plain, None, Signed },
		  { "as_unsigned", Plain | Try, None, Signed },
		  { "as_exact_unsigned", Plain, None, Signed },
		  { "as_signed", Plain | Try, None, Unsigned },
		  { "as_exact_signed", Plain, None, Unsigned },
		  { "count_ones", Plain, None, Either },
		  { "count_zeros", Plain, None, Either },
		  { "count_leading_ones", Plain, None, Either },
		  { "count_leading_zeros", Plain, None, Either },
		  { "count_trailing_ones", Plain, None, Either },
		  { "count_trailing_zeros", Plain, None, Either },
		  { "rotate_left", Plain, Count, Either },
		  { "rotate_right", Plain, Count, Either },
		  { "reverse_bits", Plain, None, Either },
		  { "swap_bytes", Plain, None, Either },
		  { "to_bytes_le", Plain, None, Either, true },
		  { "to_bytes_be", Plain, None, Either, true },
		  { "ilog2", Plain | Try, None, Either },
		  { "is_power_of_two", Plain, None, Unsigned },
		  { "next_power_of_two", Plain | Try, None, Unsigned } };
		return operations;
	}

	std::vector<std::string> checker::integer_method_names( ) {
		auto result = std::vector<std::string>( );
		for( auto const &e : integer_operations( ) ) {
			auto const name = std::string( e.operation );
			if( ( e.forms & Plain ) != 0U ) {
				result.push_back( name );
			}
			for( auto const &[ending, form] : integer_endings ) {
				if( ( e.forms & form ) != 0U ) {
					result.push_back( name + std::string( ending ) );
				}
			}
			if( ( e.forms & Try ) != 0U ) {
				result.push_back( "try_" + name );
			}
		}
		return result;
	}

	std::optional<checker::integer_method_info>
	checker::integer_method( std::string_view name ) {
		auto known = [&]( std::string_view operation,
		                  unsigned form ) -> std::optional<integer_method_info> {
			for( auto const &e : integer_operations( ) ) {
				if( e.operation == operation and ( e.forms & form ) != 0U ) {
					return integer_method_info{ e.argument,
					                            e.sign,
					                            ( form & ( Try | Overflowing ) ) == 0U and
					                              not e.only_numbers };
				}
			}
			return std::nullopt;
		};
		if( name.starts_with( "try_" ) ) {
			return known( name.substr( 4 ), Try );
		}
		for( auto const &[ending, form] : integer_endings ) {
			if( name.ends_with( ending ) ) {
				return known( name.substr( 0, name.size( ) - ending.size( ) ), form );
			}
		}
		return known( name, Plain );
	}
	bool checker::has_sign( TypePtr t, IntegerSign sign ) {
		switch( sign ) {
		case IntegerSign::Either:
			return true;
		case IntegerSign::Signed:
			return lane_is_signed( t );
		case IntegerSign::Unsigned:
			return not lane_is_signed( t );
		}
		return false;
	}
	/// Whether a type has the member function of integers called name
	bool checker::has_integer_method( TypePtr t, std::string_view name ) {
		auto const info = integer_method( name );
		if( not info or not t or
		    not( is_integer( t ) or
		         ( is_vector( t ) and lane_is_integer( t ) ) ) ) {
			return false;
		}
		return ( info->of_vectors or not is_vector( t ) ) and
		       has_sign( t, info->sign );
	}
	/// Int32.try_from( n ), and so on: functions of an integer type, which are
	/// functions of the prelude given the type
	bool checker::is_integer_type_function( std::string_view name ) {
		return is_one_of( name,
		                  { "try_from",
		                    "from_checked",
		                    "from_wrapped",
		                    "from_saturated",
		                    "from_overflowing",
		                    "from_bytes_le",
		                    "from_bytes_be" } );
	}
	/// How many lanes a vector has, and 0 for a number
	std::size_t checker::lanes_of( TypePtr t ) {
		return is_vector( t ) ? static_cast<std::size_t>( get_type_info( t ).lanes )
		                      : 0U;
	}
	/// An integer, or a vector of integers
	bool checker::has_integer_functions( TypePtr t ) {
		return t and
		       ( is_integer( t ) or ( is_vector( t ) and lane_is_integer( t ) ) );
	}
	ASTNodeExpressionPtr
	checker::integer_type_call( TypePtr t, std::string_view name,
	                            daw::vector<ASTNodeExpressionPtr> &params,
	                            ASTNode const &where ) {
		bool const bytes = name.starts_with( "from_bytes_" );
		fail_if( is_vector( t ) and
		           ( bytes or name == "try_from" or name == "from_overflowing" ),
		         std::format( "{} is a function of integers, not of the vector {}",
		                      name,
		                      type_name( t ) ) );
		auto const n = params.size( );
		fail_if( n < 1U or n > ( bytes ? 2U : 1U ),
		         std::format( "{}.{}() takes {}, not {}",
		                      type_name( t ),
		                      name,
		                      bytes ? "bytes and where to start" : "1 argument",
		                      n ) );
		if( not bytes ) {
			auto const given = check_expr( *params[0], nullptr );
			fail_if( is_vector( t ) and ( not has_integer_functions( given ) or
			                              lanes_of( given ) != lanes_of( t ) ),
			         std::format( "{}.{}() needs a vector of {} integers, not a {}",
			                      type_name( t ),
			                      name,
			                      lanes_of( t ),
			                      type_name( given ) ) );
			fail_if( not is_vector( t ) and not is_integer( given ),
			         std::format( "{}.{}() needs an integer, not a {}",
			                      type_name( t ),
			                      name,
			                      type_name( given ) ) );
		}
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back(
		  daw::make_unique<ASTNodeExpressionTypeName>( t->display_name( ) ) );
		for( auto &p : params ) {
			args.push_back( std::move( p ) );
		}
		params = daw::vector<ASTNodeExpressionPtr>( );
		auto result = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  std::format( "__{}_{}",
		               is_vector( t ) and name == "from_saturated" ? "vector"
		                                                           : "integer",
		               name ),
		  std::move( args ) );
		result->line = where.line;
		result->file = where.file;
		return result;
	}
	ASTNodeExpressionPtr
	checker::enum_try_from_call( TypePtr t,
	                             daw::vector<ASTNodeExpressionPtr> &params,
	                             ASTNode const &where ) {
		fail_if( params.size( ) != 1U,
		         std::format( "{}.try_from() takes 1 argument, not {}",
		                      type_name( t ),
		                      params.size( ) ) );
		auto const given = check_expr( *params[0], nullptr );
		fail_if( not is_integer( given ),
		         std::format( "{}.try_from() needs an integer, not a {}",
		                      type_name( t ),
		                      type_name( given ) ) );
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back(
		  daw::make_unique<ASTNodeExpressionTypeName>( t->display_name( ) ) );
		args.push_back( std::move( params[0] ) );
		params = daw::vector<ASTNodeExpressionPtr>( );
		auto result = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  "__enum_try_from", std::move( args ) );
		result->line = where.line;
		result->file = where.file;
		return result;
	}
	/// x.algebraic_add( y ), and so on, of floating point numbers and vectors
	/// of them, which are functions of the prelude called with x and y
	TypePtr checker::check_float_method( ASTNodeExpressionMethodCall &m,
	                                     TypePtr t ) {
		fail_if( not is_one_of( m.method,
		                        { "algebraic_add",
		                          "algebraic_subtract",
		                          "algebraic_multiply",
		                          "algebraic_divide" } ),
		         std::format( "{} has no member function {}.  It has "
		                      "algebraic_add, algebraic_subtract, "
		                      "algebraic_multiply and algebraic_divide",
		                      type_name( t ),
		                      m.method ) );
		fail_if( m.params.size( ) != 1U,
		         std::format( "{}() of a {} takes 1 argument, not {}",
		                      m.method,
		                      type_name( t ),
		                      m.params.size( ) ) );
		auto &p = m.params[0];
		auto given = check_expr( *p, t );
		auto const what = std::format( "The value of {}()", m.method );
		// Either side can be a number that is used for every lane, or the
		// narrower of the two
		auto const common = [&] {
			if( is_vector( t ) or not given or
			    not( is_float( given ) or is_vector( given ) ) ) {
				return t;
			}
			if( is_vector( given ) or ( is_untyped_literal( *m.object ) and
			                            not is_untyped_literal( *p ) ) ) {
				return given;
			}
			bool const wider =
			  given == prog.types.get( "Float64" ) and not is_untyped_literal( *p );
			return wider ? given : t;
		}( );
		auto const convert = [&]( ASTNodeExpressionPtr &e, TypePtr from ) {
			auto const line = e->line;
			auto const file = e->file;
			if( is_vector( common ) and from and not is_vector( from ) ) {
				auto value = daw::vector<ASTNodeExpressionPtr>( );
				value.push_back( std::move( e ) );
				e = daw::make_unique<ASTNodeExpressionFunctionCall>(
				  common->display_name( ), std::move( value ) );
			} else {
				if( not is_untyped_literal( *e ) ) {
					require_convertible( from, common, what );
				}
				if( from == common and not is_untyped_literal( *e ) ) {
					return;
				}
				e = daw::make_unique<ASTNodeExpressionConvert>(
				  std::move( e ),
				  daw::make_unique<ASTNodeExpressionTypeName>(
				    common->display_name( ) ) );
			}
			e->line = line;
			e->file = file;
		};
		convert( p, given );
		if( common != t ) {
			convert( m.object, t );
		}
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back( std::move( m.object ) );
		args.push_back( std::move( p ) );
		m.params = daw::vector<ASTNodeExpressionPtr>( );
		m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  "__float_" + m.method, std::move( args ) );
		m.object_call->line = m.line;
		m.object_call->file = m.file;
		return check_expr( *m.object_call, nullptr );
	}
	/// n.add_wrapped( m ), and so on, which are functions of the prelude called
	/// with the number and the argument
	TypePtr checker::check_integer_method( ASTNodeExpressionMethodCall &m,
	                                       TypePtr t ) {
		fail_if( m.method.starts_with( "algebraic_" ),
		         std::format( "{} and alg_add alg_sub alg_mul alg_div are for "
		                      "floating point numbers, not {}",
		                      m.method,
		                      type_name( t ) ) );
		auto const info = integer_method( m.method );
		fail_if(
		  not info,
		  std::format(
		    "{} has no member function {}.  Those for arithmetic say what they do "
		    "when the "
		    "result does not fit, such as add_checked, add_wrapped, add_saturated, "
		    "add_overflowing and try_add",
		    type_name( t ),
		    m.method ) );
		fail_if( not has_sign( t, info->sign ),
		         std::format( "{} needs {} integer, not a {}",
		                      m.method,
		                      info->sign == IntegerSign::Signed ? "a signed"
		                                                        : "an unsigned",
		                      type_name( t ) ) );
		fail_if( is_vector( t ) and not info->of_vectors,
		         std::format( "{} needs a number, not the vector {}",
		                      m.method,
		                      type_name( t ) ) );
		auto const n = m.params.size( );
		fail_if( m.method == "mul_carrying" and t == prog.types.get( "UInt128" ),
		         "mul_carrying needs an integer of at most 64 bits, as there is "
		         "none twice as wide as UInt128" );
		if( info->argument == IntegerArgument::AndCarry or
		    info->argument == IntegerArgument::ThreeOfSameType ) {
			std::size_t const takes =
			  info->argument == IntegerArgument::AndCarry ? 2U : 3U;
			fail_if( n != takes,
			         std::format( "{}() of a {} takes {} arguments, not {}",
			                      m.method,
			                      type_name( t ),
			                      takes,
			                      n ) );
			auto both = daw::vector<ASTNodeExpressionPtr>( );
			both.push_back( std::move( m.object ) );
			for( std::size_t i = 0; i < takes; ++i ) {
				auto &p = m.params[i];
				auto const wanted =
				  i == 1U and info->argument == IntegerArgument::AndCarry
				    ? prog.types.get( "Boolean" )
				    : t;
				auto const given = check_expr( *p, wanted );
				require_convertible(
				  given,
				  wanted,
				  std::format( "Argument {} of {}()", i + 1U, m.method ) );
				if( given != wanted or is_untyped_literal( *p ) ) {
					auto const line = p->line;
					auto const file = p->file;
					p = daw::make_unique<ASTNodeExpressionConvert>(
					  std::move( p ),
					  daw::make_unique<ASTNodeExpressionTypeName>(
					    wanted->display_name( ) ) );
					p->line = line;
					p->file = file;
				}
				both.push_back( std::move( p ) );
			}
			m.params = daw::vector<ASTNodeExpressionPtr>( );
			m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>(
			  "__integer_" + m.method, std::move( both ) );
			m.object_call->line = m.line;
			m.object_call->file = m.file;
			return check_expr( *m.object_call, nullptr );
		}
		bool const takes_one = info->argument != IntegerArgument::None;
		fail_if( n != ( takes_one ? 1U : 0U ),
		         std::format( "{}() of a {} takes {}, not {}",
		                      m.method,
		                      type_name( t ),
		                      takes_one ? "1 argument" : "no arguments",
		                      n ) );
		auto args = daw::vector<ASTNodeExpressionPtr>( );
		args.push_back( std::move( m.object ) );
		if( takes_one ) {
			auto &p = m.params[0];
			// How far to shift or rotate, or a power, can be any integer
			bool is_count = info->argument == IntegerArgument::Count;
			auto wanted = is_count ? prog.types.get( "Int64" ) : t;
			auto const given = check_expr( *p, wanted );
			if( is_count and is_vector( t ) and given == t and
			    not m.method.starts_with( "pow" ) ) {
				// Each lane is moved by its own count
				is_count = false;
				wanted = t;
			}
			fail_if( is_count and not is_integer( given ),
			         std::format( "The value of {}() needs an integer, not a {}",
			                      m.method,
			                      type_name( given ) ) );
			if( not is_count and is_vector( t ) and given and is_integer( given ) ) {
				// A number is used for every lane
				auto const line = p->line;
				auto const file = p->file;
				auto value = daw::vector<ASTNodeExpressionPtr>( );
				value.push_back( std::move( p ) );
				p = daw::make_unique<ASTNodeExpressionFunctionCall>(
				  t->display_name( ), std::move( value ) );
				p->line = line;
				p->file = file;
				args.push_back( std::move( p ) );
			} else {
				if( not is_count ) {
					require_convertible(
					  given, t, std::format( "The value of {}()", m.method ) );
				}
				if( given != wanted or is_untyped_literal( *p ) ) {
					auto const line = p->line;
					auto const file = p->file;
					p = daw::make_unique<ASTNodeExpressionConvert>(
					  std::move( p ),
					  daw::make_unique<ASTNodeExpressionTypeName>(
					    wanted->display_name( ) ) );
					p->line = line;
					p->file = file;
				}
				args.push_back( std::move( p ) );
			}
		}
		m.params = daw::vector<ASTNodeExpressionPtr>( );
		m.object_call = daw::make_unique<ASTNodeExpressionFunctionCall>(
		  "__integer_" + m.method, std::move( args ) );
		m.object_call->line = m.line;
		m.object_call->file = m.file;
		return check_expr( *m.object_call, nullptr );
	}
	TypePtr checker::check_array_method( ASTNodeExpressionMethodCall &m,
	                                     TypePtr t ) {
		if( is_prelude_array_method( m.method ) ) {
			return check_prelude_array_method( m, t );
		}
		array_method_info const *info = nullptr;
		for( auto const &am : array_methods ) {
			if( am.name == m.method ) {
				info = &am;
			}
		}
		fail_if( not info, std::format( "Arrays have no method {}", m.method ) );
		auto const n = m.params.size( );
		fail_if( n < info->min_args or n > info->max_args,
		         std::format( "{}() of an array does not take {} argument{}",
		                      m.method,
		                      n,
		                      n == 1 ? "" : "s" ) );
		m.array_method = info->method;
		if( is_fixed_array( t ) ) {
			check_fixed_method( m, t );
			// An array CONST is in read-only memory
			auto const *constant = constant_root( *m.object );
			if( constant and ( info->method == ArrayMethod::Fill or
			                   info->method == ArrayMethod::Reverse ) ) {
				fail( std::format(
				  "{}( ) changes the array, and a const cannot be changed; change a "
				  "copy, such as var copy = {}",
				  m.method,
				  constant->name ) );
			}
		}
		fail_if( is_array( t ) and t->rank > 1 and one_dimensional( info->method ),
		         std::format( "{}( ) needs a one dimensional array, not a {}",
		                      m.method,
		                      type_name( t ) ) );
		fail_if( is_array( t ) and info->method == ArrayMethod::Resize and
		           n != t->rank,
		         std::format( "resize( ) of a {} takes {} count{}, not {}",
		                      type_name( t ),
		                      t->rank,
		                      t->rank == 1 ? "" : "s, one for each dimension",
		                      n ) );
		auto const element = prog.types.element_of( t );
		auto what = [&]( std::string_view arg ) {
			return std::format( "The {} of {}()", arg, m.method );
		};
		auto check_element = [&]( ASTNodeExpressionPtr &e ) {
			require_convertible(
			  check_function_value( e, element ), element, what( "value" ) );
		};
		switch( info->method ) {
		case ArrayMethod::Size:
			if( n == 1 ) {
				check_int64( *m.params[0], what( "dimension" ) );
			}
			return prog.types.get( "Int64" );
		case ArrayMethod::IsEmpty:
			return prog.types.get( "Boolean" );
		case ArrayMethod::Rank:
			return prog.types.get( "Int64" );
		case ArrayMethod::None:
			break;
		case ArrayMethod::Append:
		case ArrayMethod::AppendAll:
		case ArrayMethod::Insert:
		case ArrayMethod::Remove:
		case ArrayMethod::Pop:
		case ArrayMethod::Resize:
		case ArrayMethod::Clear:
		case ArrayMethod::Reserve:
		case ArrayMethod::Fill:
		case ArrayMethod::Reverse:
		case ArrayMethod::Slice:
			// These copy, make or destroy elements
			break;
		}
		switch( info->method ) {
		case ArrayMethod::Append:
		case ArrayMethod::Fill:
			check_element( m.params[0] );
			return nullptr;
		case ArrayMethod::AppendAll:
			require_convertible( check_expr( *m.params[0], t ), t, what( "values" ) );
			return nullptr;
		case ArrayMethod::Insert:
			check_int64( *m.params[0], what( "index" ) );
			check_element( m.params[1] );
			return nullptr;
		case ArrayMethod::Remove:
			check_int64( *m.params[0], what( "index" ) );
			if( n == 2 ) {
				check_int64( *m.params[1], what( "count" ) );
			}
			return nullptr;
		case ArrayMethod::Pop:
			return element;
		case ArrayMethod::Resize:
			if( auto *ci = class_of( prog.types.in_place( element ) ); ci ) {
				ensure_members_for_construction( *ci );
				fail_if(
				  not ci->has_default_constructor,
				  std::format( "resize() adds default constructed elements, and class "
					             "{} has no constructor that takes no arguments",
				               ci->decl->name ) );
				ensure_lifetime( *ci, true );
			}
			for( auto &count : m.params ) {
				check_int64( *count, what( "count" ) );
			}
			return nullptr;
		case ArrayMethod::Reserve:
			check_int64( *m.params[0], what( "count" ) );
			return nullptr;
		case ArrayMethod::Clear:
		case ArrayMethod::Reverse:
			return nullptr;
		case ArrayMethod::Slice:
			check_int64( *m.params[0], what( "start" ) );
			if( n == 2 ) {
				check_int64( *m.params[1], what( "count" ) );
			}
			// A fixed array's slice is an array of its elements
			return is_fixed_array( t ) ? prog.types.dynamic_of( t ) : t;
		case ArrayMethod::None:
		case ArrayMethod::Size:
		case ArrayMethod::IsEmpty:
		case ArrayMethod::Rank:
			break;
		}
		impl::do_error( "Unexpected array method" );
	}
	/// The UTF-8 units of a string literal, with its escapes replaced
	std::string checker::literal_units( std::string_view text ) const {
		auto result = std::string( );
		auto digits = [&]( std::size_t &n, unsigned base, std::size_t max ) {
			std::uint32_t value = 0;
			std::size_t count = 0;
			for( ; count < max and n < text.size( ); ++count, ++n ) {
				auto const c = text[n];
				auto const d =
				  c >= '0' and c <= '9'   ? static_cast<unsigned>( c - '0' )
				  : c >= 'a' and c <= 'f' ? static_cast<unsigned>( c - 'a' ) + 10U
				  : c >= 'A' and c <= 'F' ? static_cast<unsigned>( c - 'A' ) + 10U
				                          : base;
				if( d >= base ) {
					break;
				}
				value = value * base + d;
			}
			fail_if( count == 0,
			         "A string literal has \\x, \\u or \\U without digits" );
			return std::pair{ value, count };
		};
		for( std::size_t n = 0; n < text.size( ); ) {
			char const c = text[n++];
			if( c != '\\' ) {
				result += c;
				continue;
			}
			// The lexer makes sure something follows a backslash
			char const escape = text[n++];
			switch( escape ) {
			case 'a':
				result += '\a';
				break;
			case 'b':
				result += '\b';
				break;
			case 'f':
				result += '\f';
				break;
			case 'n':
				result += '\n';
				break;
			case 'r':
				result += '\r';
				break;
			case 't':
				result += '\t';
				break;
			case 'v':
				result += '\v';
				break;
			case '\\':
			case '"':
			case '\'':
			case '?':
				result += escape;
				break;
			case 'x':
				// A unit
				result += static_cast<char>( digits( n, 16U, 2U ).first );
				break;
			case 'u':
			case 'U': {
				// A code point
				unsigned const want = escape == 'u' ? 4U : 8U;
				auto const [cp, count] = digits( n, 16U, want );
				fail_if( count != want,
				         std::format(
				           "\\{} in a string literal needs {} digits", escape, want ) );
				fail_if( cp > 0x10FFFFU or ( cp >= 0xD800U and cp <= 0xDFFFU ),
				         std::format( "\\{}{} is not a Unicode scalar value",
				                      escape,
				                      text.substr( n - count, count ) ) );
				append_utf8( result, cp );
				break;
			}
			default: {
				fail_if(
				  escape < '0' or escape > '7',
				  std::format( "Unknown escape \\{} in a string literal", escape ) );
				// Up to 3 octal digits, a unit
				--n;
				auto const value = digits( n, 8U, 3U ).first;
				fail_if( value > 0xFFU,
				         "An octal escape in a string literal is too large" );
				result += static_cast<char>( value );
				break;
			}
			}
		}
		fail_if( not is_valid_utf8( result ),
		         "A string literal is not valid UTF-8" );
		return result;
	}
	TypePtr checker::check_expr_impl( ASTNodeExpression &e, TypePtr hint ) {
		if( auto *p = ast::dyn_cast<ASTNodeExpressionReflection>( &e ); p ) {
			return check_reflection( *p );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionPackForward>( &e ); p ) {
			// Copying a function for a call replaces its own pack's
			fail(
			  std::format( "...{} passes on a pack, but {} is not the pack of this "
			               "function",
			               p->pack,
			               p->pack ) );
		}
		if( ast::dyn_cast<ASTNodeExpressionPackExpand>( &e ) ) {
			// Copying a function with a pack for a call replaces its own
			fail( "...expression expands a pack, but this function has none" );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionBracketed>( &e ); p ) {
			return check_expr( *p->expression, hint );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionValueInteger>( &e ); p ) {
			// A literal for a vector is a value of its lanes' type
			hint = lane_type( hint );
			auto const raw = p->raw_value( );
			auto t = TypePtr( );
			if( auto const name = suffix_type_name( p->suffix ); not name.empty( ) ) {
				t = prog.types.get( std::string( name ) );
			} else if( p->suffix == NumericSuffix::U ) {
				if( hint and is_integer( hint ) and
				    get_type_info( hint ).kind == TypeKind::UnsignedInteger ) {
					t = hint;
				} else if( raw <= std::numeric_limits<std::uint64_t>::max( ) ) {
					t = prog.types.get( "UInt64" );
				} else {
					t = prog.types.get( "UInt128" );
				}
			} else if( hint and is_integer( hint ) ) {
				t = hint;
			} else if( raw <= static_cast<daw::uint128_t>(
			                    std::numeric_limits<std::int64_t>::max( ) ) ) {
				t = prog.types.get( "Int64" );
			} else {
				t = prog.types.get( "Int128" );
			}
			fail_if(
			  not literal_fits( raw, t ),
			  std::format( "The literal does not fit in {}", type_name( t ) ) );
			return t;
		}
		if( auto const *p = ast::dyn_cast<ASTNodeExpressionValueFloat>( &e ); p ) {
			if( auto const name = suffix_type_name( p->suffix ); not name.empty( ) ) {
				return prog.types.get( std::string( name ) );
			}
			hint = lane_type( hint );
			return hint and is_float( hint ) ? hint : prog.types.get( "Float64" );
		}
		if( ast::dyn_cast<ASTNodeExpressionValueBoolean>( &e ) ) {
			return prog.types.get( "Boolean" );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionValueEnum>( &e ); p ) {
			auto const t = find_type( p->enum_name, 0 );
			fail_if( not t or not is_enum( t ), "Unexpected enum value" );
			p->decl = t->enum_decl;
			return t;
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionValueString>( &e ); p ) {
			p->units = p->escaped ? literal_units( p->value ) : p->value;
			p->is_ascii = p->units.find( "\r\n" ) == std::string::npos;
			for( char c : p->units ) {
				p->is_ascii = p->is_ascii and static_cast<unsigned char>( c ) < 0x80U;
			}
			return prog.string_type;
		}
		if( auto *p = ast::dyn_cast<ASTNodeIdentifier>( &e ); p ) {
			auto const &name = p->identifier_name;
			if( options->completion and
			    std::string_view( name ).ends_with( options->completion->marker ) ) {
				complete_name( name );
			}
			if( is_me( name ) ) {
				if( auto const *decl = find_local( name ); decl ) {
					// In a lambda made in a member function: the object it captures
					p->declaration = decl;
					return decl_type( decl );
				}
				auto *ci = current_class( );
				fail_if( not ci or ci->is_lambda,
				         "self can only be used in the functions of a class" );
				// self's declaration is the member function it is in
				p->declaration = ctx->function;
				return ci->type;
			}
			using Kind = found_name::Kind;
			auto const found = lookup( name, NameUse::Value );
			switch( found.kind ) {
			case Kind::Local:
				p->declaration = found.decl;
				if( auto const *param =
				      ast::dyn_cast<ASTNodeStatementFunctionParam>( found.decl );
				    param ) {
					param->is_used = true;
				}
				return decl_type( found.decl );
			case Kind::Member: {
				// Inside a member function, a member's name is self.name
				ensure_members( *found.cls );
				auto const *m = find_member( *found.cls, name );
				p->declaration = m;
				members_used[ctx->function].insert( m );
				check_union_access( *found.cls, e, name );
				return m->checked_type;
			}
			case Kind::Number:
				p->declaration = found.decl;
				return decl_type( found.decl );
			case Kind::Constant:
				if( auto const *d =
				      ast::dyn_cast<ASTNodeStatementDeclare>( found.decl );
				    d ) {
					fail_if(
					  not( ctx and ctx->function->is_unsafe ),
					  std::format( "{} is a lib variable.  Reading it is an unsafe "
						             "operation, so it can only be done in an unsafe "
						             "function",
						             name ) );
				}
				if( auto const *c = ast::dyn_cast<ASTNodeStatementConst>( found.decl );
				    c and c->access == Access::Private ) {
					fail_if( c->owner != found.owner,
					         std::format(
					           "const {} is private to class {}", c->name, c->owner ) );
				}
				p->declaration = found.decl;
				return decl_type( found.decl );
			case Kind::Function: {
				// A FUNCTION's name as a value: an object that calls it
				auto const t = function_object( found.function, *p );
				p->declaration = prog.classes.at( t ).decl;
				return t;
			}
			case Kind::Method:
			case Kind::CapturedMethod:
			case Kind::Nothing:
				break;
			}
			fail( unknown_name( std::string_view( name ),
			                    std::format( "{} is not declared", name ) ) );
		}
		if( auto *p =
		      ast::dyn_cast<ASTNodeExpressionOperatorBuiltinAssignment>( &e );
		    p ) {
			note_assigned( p->left.get( ) );
			if( auto t = check_element_assignment( *p ); t ) {
				return t;
			}
			auto t = check_expr( *p->left, nullptr );
			auto const *root = lvalue_root( *p->left );
			fail_if( not root,
			         "Only a variable, or a member of one, can be assigned to" );
			fail_if( ast::dyn_cast<ASTNodeStatementConst>( root ),
			         "A const cannot be assigned to" );
			if( auto const *c = constant_root( *p->left ); c ) {
				fail( std::format( "The elements of const {} cannot be changed",
				                   c->name ) );
			}
			auto rhs_t = check_expr( *p->right, t );
			if( apply_implicit_conversion( p->right, t, false ) ) {
				rhs_t = p->right->checked_type;
			}
			require_convertible( rhs_t, t, "The assignment" );
			if( is_array( t ) ) {
				check_array_assignment_alignment( t, *p->left, *p->right );
			}
			return t;
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionMemberAccess>( &e ); p ) {
			if( options->completion and p->member == options->completion->marker ) {
				complete_member( *p );
			}
			if( p->is_variant_payload ) {
				auto t = check_expr( *p->object, nullptr );
				auto *ci = t ? class_of( t ) : nullptr;
				fail_if( not ci or not ci->decl or
				           ci->decl->layout != ClassLayout::Variant,
				         std::format( "std.refl.payload needs a variant value, not {}",
				                      type_name( t ) ) );
				if( p->variant_owner != t->identifier ) {
					auto const owner_t = find_type( p->variant_owner, 0 );
					fail(
					  std::format( "std.refl.payload: {}.{} is not an alternative of {}",
					               owner_t ? type_name( owner_t ) : p->variant_owner,
					               p->member,
					               type_name( t ) ) );
				}
				ensure_members( *ci );
				auto const idx = *p->variant_index;
				fail_if( idx >= ci->alternatives.size( ) or
				           ci->alternatives[idx]->is_unit_alternative,
				         std::format( "std.refl.payload: alternative {} has no payload",
				                      p->member ) );
				fail_if( ci->alternatives[idx]->identifier->identifier_name !=
				           p->member,
				         std::format(
				           "std.refl.payload: the alternative {} is not of variant {}",
				           p->member,
				           ci->decl->name ) );
				p->declaration = ci->alternatives[idx];
				return ci->alternatives[idx]->checked_type;
			}
			if( auto *tn =
			      ast::dyn_cast<ASTNodeExpressionTypeName>( p->object.get( ) );
			    tn ) {
				auto const vt = resolve_type( *tn );
				if( auto *vci = vt ? class_of( vt ) : nullptr;
				    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
					if( auto const idx = find_alternative( *vci, p->member ); idx ) {
						auto const *alt = vci->alternatives[*idx];
						fail_if( not alt->is_unit_alternative,
						         std::format( "{}.{} needs a {} payload: {}.{} ( value )",
						                      vci->decl->name,
						                      p->member,
						                      type_name( alt->checked_type ),
						                      vci->decl->name,
						                      p->member ) );
						p->variant_index = *idx;
						ensure_lifetime( *vci, false );
						return vci->type;
					}
				}
			}
			if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( p->object.get( ) );
			    id and not names_a_value( id->identifier_name ) ) {
				auto const t = find_type( id->identifier_name, 0 );
				if( auto *vci = t ? class_of( t ) : nullptr;
				    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
					if( auto const idx = find_alternative( *vci, p->member ); idx ) {
						auto const *alt = vci->alternatives[*idx];
						fail_if( not alt->is_unit_alternative,
						         std::format( "{}.{} needs a {} payload: {}.{} ( value )",
						                      vci->decl->name,
						                      p->member,
						                      type_name( alt->checked_type ),
						                      vci->decl->name,
						                      p->member ) );
						p->variant_index = *idx;
						ensure_lifetime( *vci, false );
						return vci->type;
					}
				}
			}
			if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( p->object.get( ) );
			    id and not find_local( id->identifier_name ) and
			    not find_global( id->identifier_name ) and
			    not( current_class( ) and
			         find_member( *current_class( ), id->identifier_name ) ) ) {
				// Class.name, for a CONST the class does not have
				auto const t = find_type( id->identifier_name, 0 );
				fail_if( t and class_of( t ),
				         std::format( "class {} has no const {}",
				                      id->identifier_name,
				                      p->member ) );
				if( t and is_enum( t ) ) {
					// An ALIAS of the ENUM, or a type parameter, does not have its values
					fail_if( find_global( t->identifier + "." + p->member ) != nullptr,
					         std::format( "{0} is another name for enum {1}, whose "
					                      "values are only named with "
					                      "its own: use {1}.{2}",
					                      id->identifier_name,
					                      type_name( t ),
					                      p->member ) );
					fail( std::format(
					  "enum {} has no value {}", type_name( t ), p->member ) );
				}
			}
			auto t = check_expr( *p->object, nullptr );
			auto *ci = t ? class_of( t ) : nullptr;
			fail_if( not ci,
			         std::format( "A {} has no member variables, so .{} is not "
			                      "valid",
			                      type_name( t ),
			                      p->member ) );
			ensure_members( *ci );
			check_default_can_see( *ci, p->member );
			auto *m = find_member( *ci, p->member );
			fail_if( not m and ci->decl->layout == ClassLayout::Variant and
			           not has_method( *ci, p->member ),
			         std::format( "variant {0} has no member {1}.  A payload is "
			                      "reached with switch or is, "
			                      "e.g. case {0}.{1}( x )",
			                      ci->decl->name,
			                      p->member ) );
			fail_if(
			  not m and has_method( *ci, p->member ),
			  std::format( "{} is a member function of class {}; call it with ( )",
				             p->member,
			               ci->decl->name ) );
			fail_if( not m and
			           find_global( constants_of( *ci->decl ) + "." + p->member ),
			         std::format(
			           "{0} is a const of class {1}, not of each object; use {1}.{0}",
			           p->member,
			           constants_of( *ci->decl ) ) );
			fail_if(
			  not m,
			  std::format( "class {} has no member {}", ci->decl->name, p->member ) );
			fail_if( p->named_by_line and p->named_by_line != m,
			         std::format( "std.refl.member with a member line reaches only "
			                      "the member the line names, not {}.{}",
			                      ci->decl->name,
			                      p->member ) );
			if( not p->allow_private ) {
				check_access( m->access,
				              *ci,
				              std::format( "The member variable {}.{}",
				                           ci->decl->name,
				                           p->member ) );
			}
			p->declaration = m;
			if( ctx ) {
				members_used[ctx->function].insert( m );
			}
			check_union_access( *ci, e, p->member );
			return m->checked_type;
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionMethodCall>( &e ); p ) {
			if( p->object_call ) {
				return check_expr( *p->object_call, hint );
			}
			if( class_alias_names.contains( p->method ) ) {
				// Type.Name( ... ), which makes one of what an ALIAS in a class is
				if( auto outer = written_type( *p->object );
				    outer and type_member( resolve_type( *outer ), p->method ) ) {
					auto type = daw::make_unique<ASTNodeExpressionTypeName>( p->method );
					type->outer = std::move( outer );
					type->line = p->line;
					type->file = p->file;
					auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
					  type->display_name( ), std::move( p->params ) );
					call->constructed = std::move( type );
					call->line = p->line;
					call->file = p->file;
					p->object_call = std::move( call );
					return check_expr( *p->object_call, hint );
				}
			}
			if( auto *tn =
			      ast::dyn_cast<ASTNodeExpressionTypeName>( p->object.get( ) );
			    tn ) {
				auto const vt = resolve_type( *tn );
				if( auto *vci = vt ? class_of( vt ) : nullptr;
				    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
					if( auto const idx = find_alternative( *vci, p->method ); idx ) {
						auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
						  p->method, std::move( p->params ) );
						call->constructed = daw::unique_ptr<ASTNodeExpressionTypeName>(
						  static_cast<ASTNodeExpressionTypeName *>(
						    p->object->clone( ).release( ) ) );
						call->variant_index = *idx;
						call->line = p->line;
						call->file = p->file;
						p->object_call = std::move( call );
						return check_expr( *p->object_call, hint );
					}
				}
			}
			if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( p->object.get( ) );
			    id and not names_a_value( id->identifier_name ) ) {
				if( auto const vt = find_type( id->identifier_name, 0 ); vt ) {
					if( auto *vci = class_of( vt );
					    vci and vci->decl and
					    vci->decl->layout == ClassLayout::Variant ) {
						if( auto const idx = find_alternative( *vci, p->method ); idx ) {
							auto call = daw::make_unique<ASTNodeExpressionFunctionCall>(
							  p->method, std::move( p->params ) );
							call->constructed = daw::make_unique<ASTNodeExpressionTypeName>(
							  id->identifier_name );
							call->variant_index = *idx;
							call->line = p->line;
							call->file = p->file;
							p->object_call = std::move( call );
							return check_expr( *p->object_call, hint );
						}
					}
				}
			}
			if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( p->object.get( ) );
			    id and is_integer_type_function( p->method ) and
			    not names_a_value( id->identifier_name ) ) {
				// Int32.try_from( n ), E.try_from( n ), or that of an ALIAS of it
				if( auto const type = find_type( id->identifier_name, 0 );
				    has_integer_functions( type ) ) {
					p->object_call = integer_type_call( type, p->method, p->params, *p );
					return check_expr( *p->object_call, hint );
				} else if( p->method == "try_from" and type and is_enum( type ) and
				           not is_array( type ) and not is_fixed_array( type ) ) {
					p->object_call = enum_try_from_call( type, p->params, *p );
					return check_expr( *p->object_call, hint );
				}
			}
			auto t = check_expr( *p->object, nullptr );
			if( p->method == "__as_bytes" ) {
				// Made from std.as_bytes( value ), so that value is borrowed as the
				// object of x.view( ) is
				return check_as_bytes( *p, t );
			}
			if( t and p->method == "char8_view" and p->params.size( ) <= 2 ) {
				auto const char8 = prog.types.get( "Char8" );
				// Bytes are viewed as units too.  Units need not be valid UTF-8
				auto const byte = prog.types.get( "Byte" );
				auto const is_unit = [&]( TypePtr element ) {
					return element == char8 or element == byte;
				};
				auto const string_t = prog.types.get( "std.String" );
				auto *obj_ci = class_of( t );
				bool const is_already_view = obj_ci and obj_ci->is_view;
				bool const is_char8_view_src = is_already_view and
				                               obj_ci->is_contiguous_view and
				                               is_unit( obj_ci->view_element_type );
				bool const is_char8_1d =
				  ( is_array( t ) and t->rank == 1 and
					  is_unit( prog.types.element_of( t ) ) ) or
				  ( is_fixed_array( t ) and t->extents.size( ) == 1 and
					  is_unit( prog.types.element_of( t ) ) );
				bool const is_string_src = t == string_t;
				if( is_char8_view_src or is_char8_1d or is_string_src ) {
					auto const int64 = prog.types.get( "Int64" );
					for( auto &arg : p->params ) {
						require_convertible( check_expr( *arg, int64 ), int64, p->method );
					}
					if( not is_already_view ) {
						fail_if( not p->allow_temp_view and
						           not is_lasting( p->object.get( ) ),
						         "Cannot make a Char8View of a temporary value; store it "
						         "in a var first" );
						auto const *cur = strip_brackets( p->object.get( ) );
						while( cur ) {
							if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( cur );
							    id ) {
								if( auto const *vd =
								      ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
								    vd and vd->is_cache ) {
									fail( "Cannot make a Char8View of a cache var" );
								}
								break;
							}
							if( auto const *ma =
							      ast::dyn_cast<ASTNodeExpressionMemberAccess>( cur );
							    ma ) {
								if( ma->declaration and ma->declaration->is_cache ) {
									fail( "Cannot make a Char8View of a cache var" );
								}
								cur = strip_brackets( ma->object.get( ) );
							} else if( auto const *ix =
							             ast::dyn_cast<ASTNodeExpressionIndex>( cur );
							           ix ) {
								cur = strip_brackets( ix->target.get( ) );
							} else {
								break;
							}
						}
					}
					auto const result_type = find_type( "std.Char8View", 0 );
					fail_if( not result_type,
					         "char8_view requires import std.char8_view" );
					p->is_view_create = true;
					p->is_mutable_view_create = false;
					p->checked_type = result_type;
					return result_type;
				}
			}
			if( t and p->method == "c_string_view" ) {
				fail_if( not p->params.empty( ), "c_string_view takes no arguments" );
				auto const string_t = prog.string_type;
				auto const cstring_t = find_type( "std.CString", 0 );
				auto const cstring_view_t = find_type( "std.CStringView", 0 );
				bool const is_already_view = t == cstring_view_t;
				if( t == string_t or t == cstring_t or is_already_view ) {
					if( not is_already_view ) {
						fail_if( not p->allow_temp_view and
						           not is_lasting( p->object.get( ) ),
						  "Cannot make a std.CStringView of a temporary value; store it "
						  "in a var first" );
						auto const *cur = strip_brackets( p->object.get( ) );
						while( cur ) {
							if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( cur );
							    id ) {
								if( auto const *vd =
								      ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
								    vd and vd->is_cache ) {
									fail( "Cannot make a std.CStringView of a cache var" );
								}
								break;
							}
							if( auto const *ma =
							      ast::dyn_cast<ASTNodeExpressionMemberAccess>( cur );
							    ma ) {
								if( ma->declaration and ma->declaration->is_cache ) {
									fail( "Cannot make a std.CStringView of a cache var" );
								}
								cur = strip_brackets( ma->object.get( ) );
							} else if( auto const *ix =
							             ast::dyn_cast<ASTNodeExpressionIndex>( cur );
							           ix ) {
								cur = strip_brackets( ix->target.get( ) );
							} else {
								break;
							}
						}
					}
					p->is_view_create = true;
					p->is_mutable_view_create = false;
					p->checked_type = cstring_view_t;
					return cstring_view_t;
				}
			}
			if( t and ( p->method == "view" or p->method == "mutable_view" ) ) {
				bool const is_mut_req = p->method == "mutable_view";
				auto *obj_ci = class_of( t );
				bool const is_already_view = obj_ci and obj_ci->is_view;
				bool const has_own_method =
				  obj_ci and not is_already_view and has_method( *obj_ci, p->method );
				std::size_t const arr_rank = is_array( t )         ? t->rank
				                             : is_fixed_array( t ) ? t->extents.size( )
				                                                   : 0U;
				bool const is_multi_d = arr_rank >= 2;
				bool const is_1d_array = arr_rank == 1;
				bool const is_viewable_class = obj_ci and not has_own_method and
				                               has_method( *obj_ci, "size" ) and
				                               not obj_ci->getters.empty( );
				bool const arg_count_ok = is_multi_d
				                            ? ( p->params.size( ) == arr_rank - 1 )
				                            : ( p->params.size( ) <= 2 );
				if( ( is_already_view or is_multi_d or is_1d_array or
				      is_viewable_class ) and
				    arg_count_ok ) {
					auto const int64 = prog.types.get( "Int64" );
					for( auto &arg : p->params ) {
						require_convertible( check_expr( *arg, int64 ), int64, p->method );
					}
					if( is_already_view ) {
						fail_if( is_mut_req and not obj_ci->is_mutable_view,
						         "Cannot make a MutableView from a read-only View" );
					} else {
						fail_if( not is_lasting( p->object.get( ) ),
						         "Cannot make a View of a temporary value; store it in a "
						         "var first" );
						if( is_mut_req ) {
							auto const *root = lvalue_root( *p->object );
							fail_if( not root or
							           ast::dyn_cast<ASTNodeStatementConst>( root ) or
							           constant_root( *p->object ),
							         "Cannot make a MutableView of a const value" );
							if( auto const *param =
							      ast::dyn_cast<ASTNodeStatementFunctionParam>( root );
							    param and not param->is_mutable ) {
								fail( std::format(
								  "Cannot make a MutableView of read-only parameter {}",
								  param->name ) );
							}
							fail_if( view_call( p->object.get( ) ),
							         "Cannot make a MutableView of std.sys.view" );
						}
						// Reject viewing a private cache var directly
						auto const *cur = strip_brackets( p->object.get( ) );
						while( cur ) {
							if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( cur );
							    id ) {
								if( auto const *vd =
								      ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
								    vd and vd->is_cache ) {
									fail( "Cannot make a View of a cache var" );
								}
								break;
							}
							if( auto const *ma =
							      ast::dyn_cast<ASTNodeExpressionMemberAccess>( cur );
							    ma ) {
								if( ma->declaration and ma->declaration->is_cache ) {
									fail( "Cannot make a View of a cache var" );
								}
								cur = strip_brackets( ma->object.get( ) );
							} else if( auto const *ix =
							             ast::dyn_cast<ASTNodeExpressionIndex>( cur );
							           ix ) {
								cur = strip_brackets( ix->target.get( ) );
							} else {
								break;
							}
						}
					}
					auto const viewed_t =
					  is_already_view ? obj_ci->viewed_type
					  : ( is_fixed_array( t ) and t->extents.size( ) == 1 )
					    ? prog.types.dynamic_of( t )
					    : t;
					auto const result_type = instantiate_class(
					  is_mut_req ? "std.MutableView" : "std.View", { viewed_t } );
					p->is_view_create = true;
					p->is_mutable_view_create = is_mut_req;
					p->checked_type = result_type;
					return result_type;
				}
			}
			if( t and ( is_array( t ) or is_fixed_array( t ) ) ) {
				return check_array_method( *p, t );
			}
			if( t and
			    ( is_integer( t ) or ( is_vector( t ) and lane_is_integer( t ) ) ) ) {
				return check_integer_method( *p, t );
			}
			if( t and
			    ( is_float( t ) or ( is_vector( t ) and lane_is_float( t ) ) ) ) {
				return check_float_method( *p, t );
			}
			auto *ci = t ? class_of( t ) : nullptr;
			fail_if( not ci,
			         std::format( "Member functions of {} are not supported yet",
			                      type_name( t ) ) );
			check_default_can_see( *ci, p->method );
			if( p->method != "()" and find_member( *ci, p->method ) ) {
				// A member variable whose class has an OPERATOR () is called.  A
				// member variable and a member function cannot share a name
				auto member = daw::make_unique<ASTNodeExpressionMemberAccess>(
				  std::move( p->object ), p->method );
				member->line = p->line;
				member->file = p->file;
				p->object = std::move( member );
				p->method = "()";
				t = check_expr( *p->object, nullptr );
				ci = t ? class_of( t ) : nullptr;
				fail_if(
				  not ci or not has_call_operator( *ci ),
				  std::format(
				    "The member variable {} has type {}, which cannot be called: it is "
				    "not a class with operator ()",
				    static_cast<ASTNodeExpressionMemberAccess const &>( *p->object )
				      .member,
				    type_name( t ) ) );
			}
			fail_if(
			  p->method == "()" and not has_call_operator( *ci ),
			  std::format( "A {} cannot be called, as class {} has no operator ()",
				             type_name( t ),
			               ci->decl->name ) );
			if( p->method == "()" and ci->is_dispatch_table ) {
				return check_dispatch_call( *ci, *p );
			}
			take_type_args( p->params, p->type_args );
			auto args = std::vector<ASTNodeExpression *>( );
			for( auto &a : p->params ) {
				args.push_back( a.get( ) );
			}
			p->target = resolve_method( *ci, p->method, args, p->type_args );
			apply_implicit_conversions( p->params, *p->target );
			return p->target->checked_result_type;
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionOperatorCall>( &e ); p ) {
			return check_operator( *p, hint );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionFunctionCall>( &e ); p ) {
			return check_call( *p, hint );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionIsType>( &e ); p ) {
			auto const *asked =
			  ast::dyn_cast<ASTNodeExpressionReflection>( p->expression.get( ) );
			bool is_value = asked and asked->query == "value";
			if( auto const named =
			      is_value ? nullptr : type_argument( *p->expression );
			    named ) {
				// T is Int32: whether a value of type T is
				auto params = daw::vector<ASTNodeExpressionPtr>( );
				auto type = daw::make_unique<ASTNodeExpressionTypeName>(
				  named->identifier, named->rank );
				if( auto const *id =
				      ast::dyn_cast<ASTNodeIdentifier>( p->expression.get( ) );
				    id ) {
					type =
					  daw::make_unique<ASTNodeExpressionTypeName>( id->identifier_name );
				} else {
					type->extents = named->extents;
				}
				params.push_back( std::move( type ) );
				p->expression = daw::make_unique<ASTNodeExpressionReflection>(
				  "value", std::move( params ) );
				p->expression->line = p->line;
				p->expression->file = p->file;
				is_value = true;
			}
			any_allowed = p->expression.get( );
			auto t =
			  is_value
			           ? resolve_type( ast::cast<ASTNodeExpressionTypeName>(
			               *ast::cast<ASTNodeExpressionReflection>( *p->expression )
			                  .params[0] ) )
			    : check_expr( *p->expression, nullptr );
			p->expression->checked_type = t;
			fail_if( not t, "is needs an expression with a value" );
			if( auto *vci = class_of( t );
			    vci and vci->decl and vci->decl->layout == ClassLayout::Variant ) {
				// Variant tag test: v IS V.Alt or v IS V.Alt( x {mutable} ), or
				// std.refl.is_alternative
				fail_if( not p->binding_name.empty( ) and &e != binding_allowed,
				         "A payload binding in is has to be the whole if condition" );
				if( p->variant_index ) {
					auto const &written = p->type->identifier;
					fail_if( written.substr( 0, written.rfind( '.' ) ) != t->identifier,
					         std::format(
					           "std.refl.is_alternative: {} is not an alternative of {}",
					           written,
					           type_name( t ) ) );
					ensure_members( *vci );
					fail_if( *p->variant_index >= vci->alternatives.size( ),
					         "Invalid variant alternative index" );
					return prog.types.get( "Boolean" );
				}
				std::string alt_name;
				TypePtr rhs_variant = nullptr;
				if( p->type->outer ) {
					rhs_variant = resolve_type( *p->type->outer );
					alt_name = p->type->identifier;
				} else if( auto const dot = p->type->identifier.rfind( '.' );
				           dot != std::string::npos ) {
					rhs_variant = find_type( p->type->identifier.substr( 0, dot ), 0 );
					alt_name = p->type->identifier.substr( dot + 1 );
				}
				if( rhs_variant == t ) {
					auto const idx = find_alternative( *vci, alt_name );
					fail_if( not idx,
					         std::format( "variant {} has no alternative {}",
					                      vci->decl->name,
					                      alt_name ) );
					auto const *alt = vci->alternatives[*idx];
					if( not p->binding_name.empty( ) ) {
						fail_if( alt->is_unit_alternative,
						         std::format( "{}.{} has no payload to bind to {}",
						                      vci->decl->name,
						                      alt_name,
						                      p->binding_name ) );
						p->binding_type = alt->checked_type;
					}
					p->variant_index = *idx;
					return prog.types.get( "Boolean" );
				}
			}
			fail_if(
			  p->variant_index.has_value( ),
			  std::format( "std.refl.is_alternative needs a variant value, not {}",
				             type_name( t ) ) );
			fail_if(
			  not p->binding_name.empty( ),
			  "A binding in is is only allowed when matching a variant alternative" );
			auto const tested = resolve_type( *p->type );
			if( is_any( t ) ) {
				// Tested when the program runs, by the error's type
				p->any_variable = any_variable( *p->expression );
				p->tested = tested;
				return prog.types.get( "Boolean" );
			}
			p->result = t == tested;
			return prog.types.get( "Boolean" );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionIndex>( &e ); p ) {
			return check_index( *p, false );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionLambda>( &e ); p ) {
			return check_lambda( *p );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionCall>( &e ); p ) {
			if( not p->object_call and not creates_array( *p ) ) {
				// Calling an object: its OPERATOR ()
				p->object_call = object_call( std::move( p->callee ), p->params, *p );
			}
			if( p->object_call ) {
				return check_expr( *p->object_call, hint );
			}
			return check_array_call( *p );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionArrayLiteral>( &e ); p ) {
			return check_array_literal( *p, hint );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionConstantObject>( &e ); p ) {
			// Only made by compile-time evaluation, with a value for each member
			auto const t = find_type( p->class_name, 0 );
			auto const &ci = prog.classes.at( t );
			daw_fail_if( ci.members.size( ) != p->values.size( ) and not ci.maybe,
			             "Unexpected constant object" );
			for( std::size_t n = 0; n < p->values.size( ); ++n ) {
				(void)check_expr( *p->values[n], ci.members[n]->checked_type );
			}
			return t;
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionConvert>( &e ); p ) {
			auto to = resolve_type( *p->type );
			auto const *inner = p->expression.get( );
			while( auto const *b =
			         ast::dyn_cast<ASTNodeExpressionBracketed>( inner ) ) {
				inner = b->expression.get( );
			}
			if( ( is_array( to ) or is_fixed_array( to ) ) and
			    ast::dyn_cast<ASTNodeExpressionArrayLiteral>( inner ) ) {
				// {...} AS Type[] gives an array literal its type
				require_convertible(
				  check_expr( *p->expression, to ), to, "The array literal" );
				return to;
			}
			auto from = check_expr( *p->expression, nullptr );
			fail_if( not from, "as needs a value to convert" );
			if( views_as( from, to ) ) {
				// A fixed array's elements copied into an array whose size can
				// change
				return to;
			}
			if( is_vector( from ) and to == prog.string_type ) {
				// Its lanes, as (1.0, 2.0)
				p->function = resolve_call(
				  "__VectorText", false, { p->expression.get( ) }, nullptr );
				return to;
			}
			// The conversions between numeric types are built in, and a value
			// converts to its own type
			if( is_enum( to ) and is_integer( from ) ) {
				auto const c = constant_value( *p->expression );
				auto const *v = c ? std::get_if<__int128>( &*c ) : nullptr;
				if( v and not enum_index( to, *v ) ) {
					fail( std::format( "{} is not the number of a value of enum {}",
					                   number_text( *v ),
					                   type_name( to ) ) );
				}
			}
			if( is_enum( from ) and to == prog.string_type ) {
				p->function = enum_text( from );
				return to;
			}
			if( builtin_conversion( from, to ) ) {
				return to;
			}
			return check_conversion( *p, from, to );
		}
		if( auto *p = ast::dyn_cast<ASTNodeExpressionTypeName>( &e ); p ) {
			if( auto found = class_const( *p ); found ) {
				return found;
			}
			fail( std::format( "{} is a type, not a value", p->display_name( ) ) );
		}
		fail( std::format( "A {} is not supported yet", node_kind( e ) ) );
	}
	TypePtr checker::class_const( ASTNodeExpressionTypeName &name ) {
		if( not name.outer or name.rank != 0 or not name.type_args.empty( ) ) {
			return nullptr;
		}
		auto *ci = class_of( resolve_type( *name.outer ) );
		if( not ci or not ci->decl ) {
			return nullptr;
		}
		auto const owner = constants_of( *ci->decl );
		auto const *c = ast::dyn_cast<ASTNodeStatementConst>(
		  find_const_of( owner, name.identifier ) );
		if( not c ) {
			return nullptr;
		}
		fail_if(
		  c->access == Access::Private and c->owner != const_owner and
		    ( not current_class( ) or constants_of( *class_around( ) ) != owner ),
		  std::format( "const {} is private to class {}", c->name, c->owner ) );
		auto constant = daw::make_unique<ASTNodeIdentifier>( c->name );
		constant->line = name.line;
		constant->file = name.file;
		constant->declaration = c;
		constant->checked_type = decl_type( c );
		auto const result = constant->checked_type;
		name.constant = std::move( constant );
		return result;
	}
	TypePtr checker::check_expr( ASTNodeExpression &e, TypePtr hint ) {
		// An error in it is at it, not only somewhere in its statement
		auto const here = impl::location_scope( e.at );
		auto const *any_allowed_here = std::exchange( any_allowed, nullptr );
		auto t = [&] {
			auto const key =
			  std::pair{ static_cast<ASTNodeExpression const *>( &e ), hint };
			if( auto it = checked_expressions.find( key );
			    it != checked_expressions.end( ) and it->second.context == ctx and
			    e.checked_type == it->second.result ) {
				// Its checked_type is what the last check gave, whatever its hint
				return it->second.result;
			}
			auto result = check_expr_impl( e, hint );
			checked_expressions[key] = checked_expression{ ctx, result };
			return result;
		}( );
		fail_if(
		  is_any( t ) and &e != any_allowed_here,
		  "An Any can only be thrown again with throw, tested with is, or be the "
		  "value of a switch whose CASEs are types" );
		e.checked_type = t;
		require_unsafe_for( t );
		if( e.is_noinline_call or e.is_always_inline_call ) {
			mark_noinline_call( e );
		}
		if( e.is_musttail_call ) {
			check_musttail_call( e );
		}
		return t;
	}
	/// d( index, args... ): checks a dispatch table call
	TypePtr checker::check_dispatch_call( class_info &ci,
	                                      ASTNodeExpressionMethodCall &m ) {
		fail_if( m.params.empty( ),
		         "A dispatch table call needs an index as its first argument" );
		auto const idx_t = check_expr( *m.params[0], nullptr );
		std::size_t const first_handler = ci.has_dispatch_default ? 1U : 0U;
		auto const table_size = ci.members.size( ) - first_handler;
		if( is_enum( idx_t ) ) {
			number_enum( *idx_t->enum_decl );
			auto const &values = idx_t->enum_decl->values;
			auto seen = std::vector<bool>( values.size( ), false );
			for( auto const &v : values ) {
				fail_if(
				  v.number < 0 or
				    static_cast<std::size_t>( v.number ) >= values.size( ) or
				    seen[static_cast<std::size_t>( v.number )],
				  std::format(
				    "Dispatch table index enum {} must have contiguous values 0..{}",
				    type_name( idx_t ),
				    values.size( ) - 1 ) );
				seen[static_cast<std::size_t>( v.number )] = true;
			}
			fail_if(
			  not ci.has_dispatch_default and values.size( ) > table_size,
			  std::format(
			    "enum {} has {} values, but dispatch table only has {} handlers",
			    type_name( idx_t ),
			    values.size( ),
			    table_size ) );
		} else {
			fail_if(
			  not is_integer( idx_t ),
			  std::format(
			    "Dispatch table index must be an integer or contiguous enum, not {}",
			    idx_t ? type_name( idx_t ) : std::string( "void" ) ) );
		}
		auto args = std::vector<ASTNodeExpression *>( );
		for( std::size_t i = 1; i < m.params.size( ); ++i ) {
			args.push_back( m.params[i].get( ) );
		}
		m.dispatch_targets.clear( );
		m.dispatch_targets.reserve( table_size );
		m.dispatch_default_target = nullptr;
		TypePtr result_t = nullptr;
		auto verify_signature = [&]( ASTNodeStatementFunctionUser const *first,
		                             ASTNodeStatementFunctionUser const *other,
		                             std::string_view label ) {
			fail_if( other->checked_result_type != first->checked_result_type,
			         std::format( "Dispatch table {} returns {}, expected {}",
			                      label,
			                      other->checked_result_type
			                        ? type_name( other->checked_result_type )
			                        : std::string( "void" ),
			                      first->checked_result_type
			                        ? type_name( first->checked_result_type )
			                        : std::string( "void" ) ) );
			fail_if(
			  other->params.size( ) != first->params.size( ),
			  std::format( "Dispatch table {} takes {} parameters, expected {}",
			               label,
			               other->params.size( ),
			               first->params.size( ) ) );
			for( std::size_t k = 0; k < first->params.size( ); ++k ) {
				auto const &fp = *first->params[k];
				auto const &op = *other->params[k];
				fail_if(
				  op.checked_type != fp.checked_type or op.is_mutable != fp.is_mutable,
				  std::format(
				    "Dispatch table {} parameter {} has type {}{}, expected {}{}",
				    label,
				    k + 1U,
				    type_name( op.checked_type ),
				    op.is_mutable ? " mutable" : "",
				    type_name( fp.checked_type ),
				    fp.is_mutable ? " mutable" : "" ) );
			}
		};
		for( std::size_t i = 0; i < table_size; ++i ) {
			auto *hci = class_of( ci.members[first_handler + i]->checked_type );
			auto const *target = resolve_method( *hci, "()", args, m.type_args );
			fail_if( not target->is_macro,
			         std::format( "Dispatch table handler {} must be a macro", i ) );
			m.dispatch_targets.push_back( target );
			if( i == 0 ) {
				result_t = target->checked_result_type;
			} else {
				verify_signature(
				  m.dispatch_targets[0], target, std::format( "handler {}", i ) );
			}
		}
		if( ci.has_dispatch_default ) {
			auto *dci = class_of( ci.members[0]->checked_type );
			auto const *dtarget = resolve_method( *dci, "()", args, m.type_args );
			fail_if( not dtarget->is_macro,
			         "Dispatch table default handler must be a macro" );
			verify_signature( m.dispatch_targets[0], dtarget, "default handler" );
			m.dispatch_default_target = dtarget;
		}
		// All handlers share the exact same parameter signature, so apply any
		// implicit conversions once before dispatch.
		auto const *sig = m.dispatch_targets[0];
		for( std::size_t k = 0;
		     k < sig->params.size( ) and k + 1U < m.params.size( );
		     ++k ) {
			if( sig->params[k]->type and not sig->params[k]->is_mutable ) {
				(void)apply_implicit_conversion(
				  m.params[k + 1U], sig->params[k]->checked_type, true );
			}
		}
		return result_t;
	}
	/// std.optimization.noinline( e ) / std.optimization.inline( e ): e has to
	/// call a function, and the mark moves to the node that makes the call
	void checker::mark_noinline_call( ASTNodeExpression &e ) {
		bool const want_inline = e.is_always_inline_call;
		bool const want_noinline = e.is_noinline_call;
		fail_if( want_inline and want_noinline,
		         "A call cannot be marked with both std.optimization.inline and "
		         "std.optimization.noinline" );
		auto const label =
		  want_inline ? "std.optimization.inline" : "std.optimization.noinline";
		auto *node = &e;
		ASTNodeStatementFunction const *target = nullptr;
		while( node ) {
			if( auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( node ); b ) {
				node = b->expression.get( );
			} else if( auto *f = ast::dyn_cast<ASTNodeExpressionFunctionCall>( node );
			           f ) {
				if( not f->object_call ) {
					target = f->is_contract_old ? nullptr : f->target;
					break;
				}
				node = f->object_call.get( );
			} else if( auto *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( node );
			           m ) {
				if( not m->object_call ) {
					target = m->target;
					break;
				}
				node = m->object_call.get( );
			} else if( auto *call = ast::dyn_cast<ASTNodeExpressionCall>( node );
			           call ) {
				node = call->object_call.get( );
			} else {
				break;
			}
		}
		fail_if( not target or target->intrinsic.starts_with( "llvm." ),
		         std::format(
		           "{} needs a call of a function or a lambda.  This is not one, "
		           "or is built into the compiler",
		           label ) );
		fail_if( target->is_macro,
		         std::format( "{} cannot call a macro, which is always expanded",
		                      label ) );
		if( want_inline ) {
			fail_if(
			  target->is_noinline,
			  std::format(
			    "std.optimization.inline cannot call {}, which is declared noinline",
			    target->name ) );
			node->is_always_inline_call = true;
		} else {
			node->is_noinline_call = true;
		}
	}
	/// TAIL_RETURN e: verifies caller/callee compatibility and moves the
	/// musttail mark to the call node
	void checker::check_musttail_call( ASTNodeExpression &e ) {
		fail_if( e.is_always_inline_call,
		         "tail_return cannot be combined with std.optimization.inline" );
		fail_if( not ctx, "tail_return can only be used inside a function" );
		auto &caller = *ctx->function;
		fail_if( caller.is_constructor or caller.is_destructor,
		         "tail_return cannot be used in a constructor or destructor" );
		fail_if( ctx->try_depth > 0,
		         "tail_return cannot be used inside a try block" );
		fail_if( std::ranges::any_of( caller.contracts,
		                              []( auto const &c ) {
			                              return c.post;
		                              } ),
		         "tail_return cannot be used in a function with a post contract" );
		fail_if( caller.owner and caller.owner->invariant_fn and
		           not caller.is_destructor and caller.access != Access::Private and
		           caller.mutates_me,
		         "tail_return cannot be used in a method that checks class "
		         "invariants on exit" );
		auto *node = &e;
		ASTNodeStatementFunction const *target = nullptr;
		ASTNodeExpressionFunctionCall *fn_call = nullptr;
		ASTNodeExpressionMethodCall *meth_call = nullptr;
		while( node ) {
			if( auto *b = ast::dyn_cast<ASTNodeExpressionBracketed>( node ); b ) {
				node = b->expression.get( );
			} else if( auto *f = ast::dyn_cast<ASTNodeExpressionFunctionCall>( node );
			           f ) {
				if( not f->object_call ) {
					fn_call = f;
					target = f->is_contract_old ? nullptr : f->target;
					break;
				}
				node = f->object_call.get( );
			} else if( auto *m = ast::dyn_cast<ASTNodeExpressionMethodCall>( node );
			           m ) {
				if( not m->object_call ) {
					meth_call = m;
					target = m->target;
					break;
				}
				node = m->object_call.get( );
			} else if( auto *call = ast::dyn_cast<ASTNodeExpressionCall>( node );
			           call ) {
				node = call->object_call.get( );
			} else {
				break;
			}
		}
		auto const *user_target =
		  ast::dyn_cast<ASTNodeStatementFunctionUser>( target );
		fail_if( not user_target or not user_target->intrinsic.empty( ),
		         "tail_return needs a call of a Basically function or method" );
		fail_if( user_target->is_macro,
		         "tail_return cannot call a macro, which is always expanded" );
		fail_if( user_target->is_constructor or user_target->is_destructor,
		         "tail_return cannot call a constructor or destructor" );
		// Check live locals in scope for non-trivial destructors
		for( auto const &sc : ctx->scopes ) {
			for( auto const &[name, decl] : sc.names ) {
				if( auto const *v = ast::dyn_cast<ASTNodeStatementVar>( decl ); v ) {
					fail_if(
					  v->checked_type and has_lifetime( v->checked_type ),
					  std::format( "tail_return cannot be used while local '{}' "
						             "(of type {}) needs destruction before returning",
					               name,
					               type_name( v->checked_type ) ) );
				}
			}
		}
		// Check that no caller local is passed to a mutable (by-ref) parameter
		auto is_caller_local = [&]( ASTNode const *root ) -> bool {
			if( not root ) {
				return false;
			}
			if( ast::dyn_cast<ASTNodeStatementVar>( root ) or
			    ast::dyn_cast<ASTNodeStatementLoopForEach>( root ) ) {
				return true;
			}
			if( auto const *param =
			      ast::dyn_cast<ASTNodeStatementFunctionParam>( root );
			    param and not param->is_mutable ) {
				return true;
			}
			return false;
		};
		auto const &call_args = fn_call ? fn_call->params : meth_call->params;
		for( std::size_t i = 0;
		     i < call_args.size( ) and i < user_target->params.size( );
		     ++i ) {
			auto const &param = *user_target->params[i];
			if( param.is_mutable ) {
				fail_if( is_caller_local( lvalue_root( *call_args[i] ) ),
				         std::format( "tail_return cannot pass a local variable to "
				                      "mutable parameter '{}'",
				                      param.name ) );
			}
		}
		if( meth_call and user_target->mutates_me ) {
			fail_if(
			  is_caller_local( lvalue_root( *meth_call->object ) ),
			  "tail_return cannot call a mutating method on a local variable" );
		}
		node->is_musttail_call = true;
		musttail_calls.push_back(
		  musttail_call_site{ ctx->function, user_target, impl::error_location } );
	}
	/// A Handle is unsafe: it can only be used in an UNSAFE function
	void checker::require_unsafe_for( TypePtr t ) const {
		fail_if( t and is_handle( t ) and ctx and not ctx->function->is_unsafe,
		         "A Handle can only be used in an unsafe function" );
	}
	/// The types whose bytes are all of their value
	bool checker::has_plain_bytes( TypePtr t ) {
		return t and not is_array( t ) and not is_fixed_array( t ) and
		       not is_vector( t ) and
		       ( is_integer( t ) or is_float( t ) or
		         t == prog.types.get( "Boolean" ) or
		         t == prog.types.get( "Byte" ) or t == prog.types.get( "Char8" ) or
		         t == prog.types.get( "CodePoint" ) );
	}
	TypePtr checker::check_as_bytes( ASTNodeExpressionMethodCall &p, TypePtr t ) {
		auto *ci = t ? class_of( t ) : nullptr;
		bool const is_view = ci and ci->is_view and ci->is_contiguous_view and
		                     has_plain_bytes( ci->view_element_type );
		bool const is_char8_view = ci and ci->decl->name == "std.Char8View" and
		                           ast::is_system( ci->decl->file );
		bool const is_elements = t and ( is_array( t ) or is_fixed_array( t ) ) and
		                         has_plain_bytes( prog.types.element_of( t ) );
		fail_if(
		  not( is_view or is_char8_view or is_elements or t == prog.string_type or
			     has_plain_bytes( t ) ),
		  std::format( "std.as_bytes cannot view {}.  It views numbers, "
			             "Boolean, Byte, Char8 and CodePoint, arrays and views "
			             "of them, String and std.Char8View",
			             type_name( t ) ) );
		if( not is_view and not is_char8_view ) {
			fail_if( not is_lasting( p.object.get( ) ),
			         "std.as_bytes cannot view a temporary value; store it in a var "
			         "first" );
			for( auto const *cur = strip_brackets( p.object.get( ) ); cur; ) {
				if( auto const *id = ast::dyn_cast<ASTNodeIdentifier>( cur ); id ) {
					auto const *vd =
					  ast::dyn_cast<ASTNodeStatementVar>( id->declaration );
					fail_if( vd and vd->is_cache,
					         "std.as_bytes cannot view a cache var" );
					break;
				}
				if( auto const *ma =
				      ast::dyn_cast<ASTNodeExpressionMemberAccess>( cur );
				    ma ) {
					fail_if( ma->declaration and ma->declaration->is_cache,
					         "std.as_bytes cannot view a cache var" );
					cur = strip_brackets( ma->object.get( ) );
				} else if( auto const *ix =
				             ast::dyn_cast<ASTNodeExpressionIndex>( cur );
				           ix ) {
					cur = strip_brackets( ix->target.get( ) );
				} else {
					break;
				}
			}
		}
		auto const result_type = instantiate_class(
		  "std.View", { prog.types.array_of( prog.types.get( "Byte" ) ) } );
		p.is_view_create = true;
		p.is_mutable_view_create = false;
		p.checked_type = result_type;
		return result_type;
	}

} // namespace daw::basically::check::detail
