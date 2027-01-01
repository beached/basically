// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "ast_node.h"
#include "ast_node_expression.h"

#include "ast_node_expression_typeid.h"
#include <daw/daw_string_view.h>

#include <daw/daw_unique_ptr.h>
#include <daw/vector.h>

#include <format>
#include <string>
#include <vector>

namespace daw::basically::ast {
	struct ASTNodeStatementVar;
	struct ASTNodeStatementFunctionUser;
	struct ASTNodeExpressionTypeName;

	namespace postfix_impl {
		template<typename Container>
		[[nodiscard]] daw::vector<ASTNodeExpressionPtr>
		clone_all( Container const &c ) {
			auto result = daw::vector<ASTNodeExpressionPtr>( );
			for( auto const &e : c ) {
				result.push_back( clone_node( e ) );
			}
			return result;
		}
	} // namespace postfix_impl

	/// expression[index{, index...}].  Also creates arrays, e.g. Int32[10];
	/// which one it is is decided by name resolution
	struct ASTNodeExpressionIndex : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Index;
		}

		ASTNodeExpressionPtr target;
		daw::vector<ASTNodeExpressionPtr> indices;
		ASTNodeExpressionPtr alignment;
		std::uint64_t requested_alignment = 0;
		/// Set by the checking pass when this creates an array, e.g. Int32[10]:
		/// the element type.  Null when it indexes an array
		ASTNodeExpressionTypeName const *created_element = nullptr;
		/// The immediately following will_write_promise initializes the
		/// elements outside its range instead of initializing them here.
		bool deferred_initialization = false;
		/// For an element of a class, its OPERATOR [] and OPERATOR []=, set by the
		/// checking pass.  setter is null when the class has none that matches
		ASTNodeStatementFunctionUser const *getter = nullptr;
		ASTNodeStatementFunctionUser const *setter = nullptr;
		/// The element of a class is the target of an assignment, which calls
		/// only OPERATOR []=
		bool assigned = false;

		explicit constexpr ASTNodeExpressionIndex(
		  ASTNodeExpressionPtr target_expr,
		  daw::vector<ASTNodeExpressionPtr> index_exprs )
		  : ASTNodeExpression( NodeKind::Index )
		  , target( std::move( target_expr ) )
		  , indices( std::move( index_exprs ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			if( alignment ) {
				return std::format(
				  R"({{"type":"index","target":{},"indices":{},"alignment":{}}})",
				  ast::to_json( target ),
				  ast::to_json( indices ),
				  ast::to_json( alignment ) );
			}
			return std::format( R"({{"type":"index","target":{},"indices":{}}})",
			                    ast::to_json( target ),
			                    ast::to_json( indices ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			auto result = daw::make_unique<ASTNodeExpressionIndex>(
			  clone_node( target ), postfix_impl::clone_all( indices ) );
			result->alignment = clone_node( alignment );
			return result;
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionIndexPtr = daw::unique_ptr<ASTNodeExpressionIndex>;

	/// object.member
	struct ASTNodeExpressionMemberAccess : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::MemberAccess;
		}

		ASTNodeExpressionPtr object;
		std::string member;
		/// The member variable, set by the checking pass
		ASTNodeStatementVar const *declaration = nullptr;
		/// True when expanded from std.refl.member on an item from
		/// std.refl.all_members
		bool allow_private = false;
		/// For std.refl.member on a member line: the only member it may reach
		ASTNodeStatementVar const *named_by_line = nullptr;
		/// When accessing a unit VARIANT alternative (V.Null): its 0-based tag
		/// index
		std::optional<std::size_t> variant_index{ };
		/// True for std.refl.payload( v, alt ): checks variant tag and returns
		/// payload lvalue
		bool is_variant_payload = false;
		/// Resolved VARIANT type identifier that owns the reflected alternative
		std::string variant_owner{ };

		explicit constexpr ASTNodeExpressionMemberAccess(
		  ASTNodeExpressionPtr obj, daw::string_view member_name )
		  : ASTNodeExpression( NodeKind::MemberAccess )
		  , object( std::move( obj ) )
		  , member( member_name ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"member access","object":{},"member":"{}"}})",
			  ast::to_json( object ),
			  member );
		}

		/// In pack_expansion.cpp, as a FOREACH over std.refl.members replaces
		/// m.name
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionMemberAccessPtr =
	  daw::unique_ptr<ASTNodeExpressionMemberAccess>;

	/// The methods built into arrays
	enum class ArrayMethod {
		None,
		Size,
		IsEmpty,
		Rank,
		Append,
		AppendAll,
		Insert,
		Remove,
		Pop,
		Resize,
		Clear,
		Reserve,
		Fill,
		Reverse,
		Slice
	};

	/// object.method( params )
	struct ASTNodeExpressionMethodCall : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::MethodCall;
		}

		ASTNodeExpressionPtr object;
		std::string method;
		daw::vector<ASTNodeExpressionPtr> params;
		/// The arguments that are types, once checked
		daw::vector<TypeArgument> type_args{ };
		/// The member function this calls, set by the checking pass
		ASTNodeStatementFunctionUser const *target = nullptr;
		/// For a method of an array, which one, set by the checking pass
		ArrayMethod array_method = ArrayMethod::None;
		/// True when this is x.view( ... ) or x.mutable_view( ... )
		bool is_view_create = false;
		bool is_mutable_view_create = false;
		/// True for an implicit view conversion in a call argument, where a
		/// temporary lives for the duration of the call and cannot escape
		bool allow_temp_view = false;
		/// For a call of a dispatch table d( index, args... ): the resolved
		/// handler macro functions, one per table entry (0..N-1), plus optional
		/// fallback handler for out-of-range indices
		std::vector<ASTNodeStatementFunctionUser const *> dispatch_targets{ };
		ASTNodeStatementFunctionUser const *dispatch_default_target = nullptr;
		/// For a method of an array that is written in the prelude, such as
		/// sort( ), the call of its function, set by the checking pass.  It has
		/// the object and the arguments, and everything after checking uses it in
		/// place of this
		ASTNodeExpressionPtr object_call{ };

		explicit constexpr ASTNodeExpressionMethodCall(
		  ASTNodeExpressionPtr obj, daw::string_view method_name,
		  daw::vector<ASTNodeExpressionPtr> args )
		  : ASTNodeExpression( NodeKind::MethodCall )
		  , object( std::move( obj ) )
		  , method( method_name )
		  , params( std::move( args ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"method call","object":{},"method":"{}","params":{}}})",
			  ast::to_json( object ),
			  method,
			  ast::to_json( params ) );
		}

		/// In src/daw/basically/ast/pack_expansion.cpp
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionMethodCallPtr =
	  daw::unique_ptr<ASTNodeExpressionMethodCall>;

	/// A call of an expression that is not a plain name, e.g. Int32[10](7)
	struct ASTNodeExpressionCall : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::Call;
		}

		ASTNodeExpressionPtr callee;
		daw::vector<ASTNodeExpressionPtr> params;
		/// For an array of a class, the constructor each element is made with,
		/// set by the checking pass.  Null with copies for the implicit copy, or
		/// for the implicit constructor of a class that declares none
		ASTNodeStatementFunctionUser const *constructor = nullptr;
		/// Each element is a copy of the one argument
		bool copies = false;
		/// Set by the checking pass when the callee is an object whose class has
		/// an OPERATOR (), not the creation of an array: the call as a method
		/// call named () on it, which has the callee and the arguments.
		/// Everything after checking uses it in place of this
		ASTNodeExpressionPtr object_call{ };

		explicit constexpr ASTNodeExpressionCall(
		  ASTNodeExpressionPtr callee_expr, daw::vector<ASTNodeExpressionPtr> args )
		  : ASTNodeExpression( NodeKind::Call )
		  , callee( std::move( callee_expr ) )
		  , params( std::move( args ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"call","callee":{},"params":{}}})",
			                    ast::to_json( callee ),
			                    ast::to_json( params ) );
		}

		/// In src/daw/basically/ast/pack_expansion.cpp, as passing a pack on
		/// changes the arguments
		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override;

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::No;
		}
	};
	using ASTNodeExpressionCallPtr = daw::unique_ptr<ASTNodeExpressionCall>;

	/// {element, element...}
	struct ASTNodeExpressionArrayLiteral : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ArrayLiteral;
		}

		daw::vector<ASTNodeExpressionPtr> elements;
		/// Set by the checking pass when every element is a constant number,
		/// Boolean, Char8 or Byte, so the elements can be in read-only data,
		/// which the array borrows
		bool read_only = false;
		/// Set by the checking pass for a multidimensional array: its size in each
		/// dimension.  The elements are then literals, down to the last dimension
		std::vector<std::size_t> shape{ };

		/// The elements of the array, with the last index changing fastest
		[[nodiscard]] std::vector<ASTNodeExpression const *> leaves( ) const {
			auto result = std::vector<ASTNodeExpression const *>( );
			add_leaves( result, shape.size( ) );
			return result;
		}

		explicit constexpr ASTNodeExpressionArrayLiteral(
		  daw::vector<ASTNodeExpressionPtr> elems )
		  : ASTNodeExpression( NodeKind::ArrayLiteral )
		  , elements( std::move( elems ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format( R"({{"type":"array literal","elements":{}}})",
			                    ast::to_json( elements ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionArrayLiteral>(
			  postfix_impl::clone_all( elements ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			auto result = IsConstant::Yes;
			for( auto const &e : elements ) {
				result = result and e->is_constant( );
			}
			return result;
		}

	private:
		void add_leaves( std::vector<ASTNodeExpression const *> &result,
		                 std::size_t dimensions ) const {
			for( auto const &e : elements ) {
				if( dimensions > 1 ) {
					dynamic_cast<ASTNodeExpressionArrayLiteral const &>( *e ).add_leaves(
					  result, dimensions - 1 );
				} else {
					result.push_back( e.get( ) );
				}
			}
		}
	};
	using ASTNodeExpressionArrayLiteralPtr =
	  daw::unique_ptr<ASTNodeExpressionArrayLiteral>;

	/// An object a CONST worked out while compiling has: the value of each of
	/// its class's member variables, in order.  It is made without running a
	/// constructor, as the values are those the object had
	struct ASTNodeExpressionConstantObject : ASTNodeExpression {
		[[nodiscard]] static constexpr bool classof( ASTNode const *n ) noexcept {
			return n->kind == NodeKind::ConstantObject;
		}

		/// The class's name, as its type is found by
		std::string class_name;
		daw::vector<ASTNodeExpressionPtr> values;

		explicit ASTNodeExpressionConstantObject(
		  std::string name, daw::vector<ASTNodeExpressionPtr> member_values )
		  : ASTNodeExpression( NodeKind::ConstantObject )
		  , class_name( std::move( name ) )
		  , values( std::move( member_values ) ) {}

		[[nodiscard]] inline std::string to_json( ) const override {
			return std::format(
			  R"({{"type":"constant object","class":"{}","values":{}}})",
			  class_name,
			  ast::to_json( values ) );
		}

		[[nodiscard]] daw::unique_ptr<ASTNode> clone( ) const override {
			return daw::make_unique<ASTNodeExpressionConstantObject>(
			  class_name, postfix_impl::clone_all( values ) );
		}

		[[nodiscard]] llvm::Value *
		generate_code( compile::generate_code_state &state ) const override;

		[[nodiscard]] constexpr IsConstant is_constant( ) const noexcept override {
			return IsConstant::Yes;
		}
	};
} // namespace daw::basically::ast
