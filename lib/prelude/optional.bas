' ----------------------------------------------------------------------------
' Values that can be absent
' ----------------------------------------------------------------------------

' Room for a value that may not be there.  The compiler makes value when it is
' assigned, which sets full, and copies and destroys it only when full is true.
' Reading value when full is false is a bug in the prelude
class __Maybe( of T )
	var full = false
	var value as T
endclass

' As __Maybe, with the value on the heap, so that an object only holds where it
' is, and T can be a class that has one of these.  __HasBoxed says whether there
' is a value
class __Boxed( of T )
	var value as T
endclass

declare function __HasBoxed intrinsic "has_boxed" ( from ) as Boolean

' Moves the value out, and leaves none
declare function __TakeValue intrinsic "take_value" ( from mutable )

namespace std
	' A T, or nothing.  The value is held in place, not on the heap
	class Optional( of T )
		alias Value = T
		private var held as __Maybe( of T )

		' Nothing
		function Optional( )
			post( not has_value( ) )
		endfunction

		function Optional( readonly value as T )
			post( has_value( ) )
			held.value = value
		endfunction

		function has_value( ) as Boolean
			return held.full
		endfunction

		' A copy of the value.  With no value, a precondition violation
		function value( ) as T where std.refl.is_copyable( T )
			pre( has_value( ), "no value" )
			return held.value
		endfunction

		function value_or( readonly fallback as T ) as T where std.refl.is_copyable( T )
			if held.full then
				return held.value
			endif
			return fallback
		endfunction

		' A copy of the value.  With no value, throws error
		function value_or_throw( readonly error ) as T where std.refl.is_copyable( T )
			if not held.full then
				throw error
			endif
			return held.value
		endfunction

		' Moves the value out, which leaves nothing.  With no value, a precondition
		' violation
		function take( ) as T
			pre( has_value( ), "no value" )
			post( not has_value( ) )
			return __TakeValue( held )
		endfunction

		function clear( )
			post( not has_value( ) )
			held = __Maybe( of T )( )
		endfunction

		function __Same( readonly other as Optional( of T ) ) as Boolean
			if held.full and other.held.full then
				return held.value = other.held.value
			endif
			return held.full = other.held.full
		endfunction

		operator as String
			if held.full then
				return std.__Text( held.value )
			endif
			return "nothing"
		endoperator
	endclass
endnamespace

alias Optional( of T ) = std.Optional( of T )

' Two are equal when both have equal values, or neither has one
operator =( of T )( lhs as Optional( of T ), readonly rhs as Optional( of T ) ) precedence 10 as Boolean where std.refl.is_valid( std.refl.value( T ) = std.refl.value( T ) )
	return lhs.__Same( rhs )
endoperator

operator <>( of T )( lhs as Optional( of T ), readonly rhs as Optional( of T ) ) precedence 10 as Boolean where std.refl.is_valid( std.refl.value( T ) = std.refl.value( T ) )
	return not lhs.__Same( rhs )
endoperator

declare function __ViewAt intrinsic "view_at" ( from, index as Int64 )
declare function __ViewSet intrinsic "view_set" ( into, index as Int64, value )
declare function __ViewAdvance intrinsic "view_advance" ( view mutable, n as Int64 )

namespace std
	' A read-only, non-escaping view of a contiguous range of a container T.
	' Created via x.view( ), x.view( start ), or x.view( start, count ) (or
	' x.view( i, ... ) for a row of a multidimensional array).
	class View( of T )
		private var __target as Handle
		private var __start = 0 as Int64
		private var __count = 0 as Int64

		private function View( )
		endfunction

		function size( ) as Int64
			return __count
		endfunction

		function is_empty( ) as Boolean
			return __count = 0
		endfunction

		unsafe function __Data( ) as Handle
			return __target
		endfunction

		operator []( index as Int64 ) as __Element
			pre( index >= 0 and index < __count, "view index out of range" )
			return __ViewAt( self, index )
		endoperator

		function front( ) as __Element
			pre( __count > 0, "view is empty" )
			return self[0]
		endfunction

		function back( ) as __Element
			pre( __count > 0, "view is empty" )
			return self[__count - 1]
		endfunction

		function pop_front( ) as __Element
			pre( __count > 0, "view is empty" )
			var value = self[0]
			__ViewAdvance( self, 1 )
			return value
		endfunction

		function pop_back( ) as __Element
			pre( __count > 0, "view is empty" )
			var value = self[__count - 1]
			__count = __count - 1
			return value
		endfunction

		function remove_prefix( n as Int64 )
			pre( n >= 0 and n <= __count, "view prefix out of range" )
			__ViewAdvance( self, n )
		endfunction

		function remove_suffix( n as Int64 )
			pre( n >= 0 and n <= __count, "view suffix out of range" )
			__count = __count - n
		endfunction
	endclass
endnamespace

alias View( of T ) = std.View( of T )

namespace std
	' A writable, non-escaping, exclusive view of a contiguous range of a container T.
	' Created via x.mutable_view( ), x.mutable_view( start ), or x.mutable_view( start, count )
	' (or x.mutable_view( i, ... ) for a row of a multidimensional array).
	class MutableView( of T )
		private var __target as Handle
		private var __start = 0 as Int64
		private var __count = 0 as Int64

		private function MutableView( )
		endfunction

		function size( ) as Int64
			return __count
		endfunction

		function is_empty( ) as Boolean
			return __count = 0
		endfunction

		unsafe function __Data( ) as Handle
			return __target
		endfunction

		operator []( index as Int64 ) as __Element
			pre( index >= 0 and index < __count, "view index out of range" )
			return __ViewAt( self, index )
		endoperator

		operator []=( index as Int64, readonly value as __Element )
			pre( index >= 0 and index < __count, "view index out of range" )
			__ViewSet( self, index, value )
		endoperator

		function front( ) as __Element
			pre( __count > 0, "view is empty" )
			return self[0]
		endfunction

		function back( ) as __Element
			pre( __count > 0, "view is empty" )
			return self[__count - 1]
		endfunction

		function pop_front( ) as __Element
			pre( __count > 0, "view is empty" )
			var value = self[0]
			__ViewAdvance( self, 1 )
			return value
		endfunction

		function pop_back( ) as __Element
			pre( __count > 0, "view is empty" )
			var value = self[__count - 1]
			__count = __count - 1
			return value
		endfunction

		function remove_prefix( n as Int64 )
			pre( n >= 0 and n <= __count, "view prefix out of range" )
			__ViewAdvance( self, n )
		endfunction

		function remove_suffix( n as Int64 )
			pre( n >= 0 and n <= __count, "view suffix out of range" )
			__count = __count - n
		endfunction
	endclass
endnamespace

alias MutableView( of T ) = std.MutableView( of T )

' What a std.Function holds: the callable, on the heap
class __Held( of T )
	var boxed as __Boxed( of T )

	function __Held( readonly value as T )
		boxed.value = value
	endfunction
endclass

namespace std
	' Any callable of one signature: std.Function( of function( Int64 ) as Int64 ).
	' The compiler adds an alternative for each type of callable made into one, and
	' an operator () that calls the one it holds
	variant Function( of Signature )
		__empty
		__shape as __Boxed( of Int8 )

		' Whether it has a callable to call
		function has_value( ) as Boolean
			return not ( self is std.Function( of Signature ).__empty )
		endfunction
	endvariant

	' A T, or nothing, as Optional is.  The value is on the heap, so a class can have a
	' Box of itself, and one with no value is only a pointer
	class Box( of T )
		alias Value = T
		private var held as __Boxed( of T )

		' Nothing
		function Box( )
			post( not has_value( ) )
		endfunction

		function Box( readonly value as T )
			post( has_value( ) )
			held.value = value
		endfunction

		function has_value( ) as Boolean
			return __HasBoxed( held )
		endfunction

		' A copy of the value.  With no value, a precondition violation
		function value( ) as T where std.refl.is_copyable( T )
			pre( has_value( ), "no value" )
			return held.value
		endfunction

		function value_or( readonly fallback as T ) as T where std.refl.is_copyable( T )
			if __HasBoxed( held ) then
				return held.value
			endif
			return fallback
		endfunction

		' Moves the value out, which leaves nothing.  With no value, a precondition
		' violation
		function take( ) as T
			pre( has_value( ), "no value" )
			post( not has_value( ) )
			return __TakeValue( held )
		endfunction

		function clear( )
			post( not has_value( ) )
			held = __Boxed( of T )( )
		endfunction

		function __Same( readonly other as std.Box( of T ) ) as Boolean
			if __HasBoxed( held ) and __HasBoxed( other.held ) then
				return held.value = other.held.value
			endif
			return __HasBoxed( held ) = __HasBoxed( other.held )
		endfunction

		operator as String
			if __HasBoxed( held ) then
				return std.__Text( held.value )
			endif
			return "nothing"
		endoperator
	endclass
endnamespace

' Two are equal when both have equal values, or neither has one
operator =( of T )( lhs as std.Box( of T ), readonly rhs as std.Box( of T ) ) precedence 10 as Boolean where std.refl.is_valid( std.refl.value( T ) = std.refl.value( T ) )
	return lhs.__Same( rhs )
endoperator

operator <>( of T )( lhs as std.Box( of T ), readonly rhs as std.Box( of T ) ) precedence 10 as Boolean where std.refl.is_valid( std.refl.value( T ) = std.refl.value( T ) )
	return not lhs.__Same( rhs )
endoperator
