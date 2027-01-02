// Copyright (c) Darrell Wright
//
// Distributed under the Boost Software License, Version 1.0. (See accompanying
// file LICENSE or copy at http://www.boost.org/LICENSE_1_0.txt)
//
// Official repository: https://github.com/beached/basically
//

#pragma once

#include "daw/basically/defines.h"
#include "daw/basically/errors.h"
#include "daw/basically/source_file.h"

#include <cstdint>
#include <daw/daw_formatters.h>
#include <daw/daw_unique_ptr.h>

#include <format>
#include <iterator>
#include <limits>
#include <llvm/IR/Value.h>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace daw::basically::compile {
	struct generate_code_state;
}

namespace daw::basically::ast {
	/// While a lambda's body is cloned to find what it captures: the names it
	/// uses, in order, and the names it declares
	struct name_collector {
		std::vector<std::string> used{ };
		std::set<std::string> declared{ };
	};

	/// The collector the body being cloned records into, or null
	inline thread_local name_collector *collecting_names = nullptr;

	/// While the members of a CUSTOMIZABLE CLASS are cloned for a generic
	/// CUSTOMIZE block that uses one of its names for another type: what the
	/// point's are called instead
	inline thread_local std::map<std::string, std::string, std::less<>> const
	  *renaming_types = nullptr;

	/// name, or what the type that it starts with is called instead
	[[nodiscard]] inline std::string renamed_type( std::string_view name ) {
		if( renaming_types ) {
			auto const dot = name.find( '.' );
			if( auto const it = renaming_types->find( name.substr( 0, dot ) );
			    it != renaming_types->end( ) ) {
				return dot == std::string_view::npos
				         ? it->second
				         : it->second + std::string( name.substr( dot ) );
			}
		}
		return std::string( name );
	}

	/// Discriminator for fast AST node checks (ast::isa / ast::dyn_cast)
	/// without RTTI dynamic_cast overhead.  Intermediate base classes occupy
	/// contiguous ranges so range checks handle base-class casts in O(1).
	enum class NodeKind : std::uint8_t {
		// --- ASTNodeExpression (ValueInt1 .. ValueEnum) ---
		// ASTNodeExpressionValue (ValueInt1 .. ValueString)
		// ASTNodeExpressionValueInteger (ValueInt1 .. ValueUInt128)
		ValueInt1,
		ValueUInt1,
		ValueInt8,
		ValueUInt8,
		ValueInt16,
		ValueUInt16,
		ValueInt32,
		ValueUInt32,
		ValueInt64,
		ValueUInt64,
		ValueInt128,
		ValueUInt128,
		ValueBoolean,
		ValueFloat,
		ValueString,
		// ASTNodeExpressionOperatorBuiltin (OperatorBuiltinAdd ..
		// OperatorBuiltinMul)
		OperatorBuiltinAdd,
		OperatorBuiltinAssignment,
		OperatorBuiltinExp,
		OperatorBuiltinMul,
		// ASTNodeExpressionTypeId (TypeName .. TypeOf)
		TypeName,
		TypeOf,
		// Direct ASTNodeExpression subclasses
		ArrayLiteral,
		Bracketed,
		Call,
		ConstantObject,
		Convert,
		FunctionCall,
		Identifier,
		Index,
		IsType,
		Lambda,
		MemberAccess,
		MethodCall,
		OperatorCall,
		PackExpand,
		PackForward,
		Reflection,
		ValueEnum,

		// --- Non-expression statements & helpers ---
		// ASTNodeStatementFunction (StatementFunctionBuiltin ..
		// StatementFunctionUser)
		StatementFunctionBuiltin,
		StatementFunctionUser,
		// ASTNodeStatementLoop (StatementLoopForEach .. StatementLoopLoopEndLoop)
		StatementLoopForEach,
		StatementLoopLoopEndLoop,
		// Direct ASTNode subclasses
		Block,
		Catch,
		DeclareParam,
		FunctionParam,
		SwitchCase,
		SwitchCaseValue,
		StatementAlias,
		StatementBreak,
		StatementClass,
		StatementConst,
		StatementContinue,
		StatementDeclare,
		StatementEnum,
		StatementIfElseEndIf,
		StatementOperator,
		StatementReturn,
		StatementSwitch,
		StatementThrow,
		StatementTry,
		StatementVar,
		StatementWhen
	};

	struct ASTNode {
		/// The line it starts on, counting from 1, or 0 when it was made by the
		/// compiler
		std::uint32_t line = 0;
		SourceFile file = SourceFile::Program;
		/// Concrete node discriminator (fits in existing tail padding)
		NodeKind kind;
		/// For a statement written _ = expression, whose value is meant to be
		/// ignored
		bool is_discarded = false;
		/// For a call written std.optimization.noinline( call ), which is never
		/// inlined, std.optimization.inline( call ), which is always inlined, or
		/// std.optimization.musttail( call ), which must be a tail call
		bool is_noinline_call = false;
		bool is_always_inline_call = false;
		bool is_musttail_call = false;
		/// Where an error about it is, when the parser said.  Only for messages:
		/// an expression has no line or file of its own
		impl::source_location at{ };

		explicit constexpr ASTNode( NodeKind k ) noexcept
		  : kind( k ) {}
		constexpr virtual ~ASTNode( ) = default;

		[[nodiscard]] static constexpr bool classof( ASTNode const * ) noexcept {
			return true;
		}

		[[nodiscard]] virtual llvm::Value *
		generate_code( compile::generate_code_state &state ) const {
			not_implemented( );
		}

		[[nodiscard]] virtual std::string to_json( ) const = 0;

		/// A copy of the node and its children, as the parser made them.  Used to
		/// make a typed copy of a generic function.  Nodes that cannot appear in a
		/// generic function do not implement it
		[[nodiscard]] virtual daw::unique_ptr<ASTNode> clone( ) const;

		/*
		[[nodiscard]] virtual constexpr unsigned precedence( ) const noexcept {
		  return std::numeric_limits<unsigned>::max( );
		}*/

		ASTNode( ASTNode const & ) = delete;
		ASTNode( ASTNode && ) = delete;
		ASTNode &operator=( ASTNode const & ) = delete;
		ASTNode &operator=( ASTNode && ) = delete;
	};

	using ASTNodePtr = daw::unique_ptr<ASTNode>;

	template<typename T>
	[[nodiscard]] constexpr bool isa( ASTNode const *n ) noexcept {
		return n != nullptr and T::classof( n );
	}

	template<typename T>
	[[nodiscard]] constexpr T *dyn_cast( ASTNode *n ) noexcept {
		return ( n != nullptr and T::classof( n ) ) ? static_cast<T *>( n )
		                                            : nullptr;
	}

	template<typename T>
	[[nodiscard]] constexpr T const *dyn_cast( ASTNode const *n ) noexcept {
		return ( n != nullptr and T::classof( n ) ) ? static_cast<T const *>( n )
		                                            : nullptr;
	}

	template<typename T>
	[[nodiscard]] constexpr T &cast( ASTNode &n ) {
		daw_fail_if( not T::classof( &n ), "Unexpected AST node kind" );
		return static_cast<T &>( n );
	}

	template<typename T>
	[[nodiscard]] constexpr T const &cast( ASTNode const &n ) {
		daw_fail_if( not T::classof( &n ), "Unexpected AST node kind" );
		return static_cast<T const &>( n );
	}

	/// Where an error about a node is: its line has no column when that is all
	/// that is known
	[[nodiscard]] constexpr impl::source_location
	position_of( ASTNode const &node ) {
		if( node.at.line != 0 ) {
			return node.at;
		}
		return impl::source_location{ node.line, 0, node.file };
	}

	/// The node's kind, the "type" of its JSON, for error messages
	[[nodiscard]] inline std::string node_kind( ASTNode const &node ) {
		auto const json = node.to_json( );
		constexpr std::string_view key = R"("type":")";
		auto const first = json.find( key );
		if( first == std::string::npos ) {
			return "node";
		}
		auto const start = first + key.size( );
		return json.substr( start, json.find( '"', start ) - start );
	}

	inline daw::unique_ptr<ASTNode> ASTNode::clone( ) const {
		impl::do_error( "A generic function cannot yet contain a " +
		                node_kind( *this ) );
	}

	/// Clone a possibly null node, keeping its static type
	template<std::derived_from<ASTNode> T>
	[[nodiscard]] daw::unique_ptr<T> clone_node( daw::unique_ptr<T> const &p ) {
		if( not p ) {
			return nullptr;
		}
		auto copy = p->clone( );
		copy->line = p->line;
		copy->file = p->file;
		copy->is_discarded = p->is_discarded;
		copy->is_noinline_call = p->is_noinline_call;
		copy->is_always_inline_call = p->is_always_inline_call;
		copy->is_musttail_call = p->is_musttail_call;
		copy->at = p->at;
		auto *typed = dyn_cast<T>( copy.get( ) );
		daw_fail_if( not typed, "Clone produced a different kind of node" );
		(void)copy.release( );
		return daw::unique_ptr<T>( typed );
	}

	template<std::derived_from<ASTNode> T>
	constexpr std::string to_json( daw::unique_ptr<T> const &p ) {
		if( p ) {
			return p->to_json( );
		}
		return "null";
	}

	template<typename T>
	requires( requires( T const &v ) { v.to_json( ); } )
	constexpr std::string to_json( T const &n ) {
		return n.to_json( );
	}

	template<typename Container>
	requires( requires( Container const &c ) {
		std::begin( c );
		std::end( c );
	} )
	constexpr std::string to_json( Container const &c ) {
		std::string s = "[";
		bool first = true;
		for( auto const &elem : c ) {
			if( not first ) {
				s += ',';
			} else {
				first = false;
			}
			s += ast::to_json( elem );
		}
		s += ']';
		return s;
	}
} // namespace daw::basically::ast
