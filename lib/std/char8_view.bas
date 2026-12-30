' PROVIDES: std.Char8View
' import std.char8_view: std.Char8View

function __IsAsciiSpace( c as Char8 ) as Boolean
	var b = c as UInt8
	return b = 32 as UInt8 or ( b >= 9 as UInt8 and b <= 13 as UInt8 )
endfunction

namespace std
	' A read-only, non-escaping view of a contiguous range of Char8 code units,
	' with parsing, searching, splitting, and trimming operations.
	' Created via x.char8_view( ), x.char8_view( start ), or x.char8_view( start, count )
	' on a String, Char8[], Char8[const N], View( of Char8[] ), MutableView( of Char8[] ),
	' or another std.Char8View.
	class Char8View
		private var __target as Handle
		private var __count = 0 as Int64

		function Char8View( )
		endfunction

		private unsafe function Char8View( data as Handle, count as Int64 )
			__target = data
			__count = count
		endfunction

		unsafe function __Data( ) as Handle
			return __target
		endfunction

		function size( ) as Int64
			return __count
		endfunction

		function is_empty( ) as Boolean
			return __count = 0
		endfunction

		operator []( index as Int64 ) as Char8
			Pre( index >= 0 and index < __count, "Char8View index out of range" )
			return __ViewAt( self, index )
		endoperator

		function front( ) as Char8
			Pre( __count > 0, "Char8View is empty" )
			return self[0]
		endfunction

		function back( ) as Char8
			Pre( __count > 0, "Char8View is empty" )
			return self[__count - 1]
		endfunction

		function clear( )
			__count = 0
		endfunction

		unsafe function substr( pos as Int64 = 0 ) as std.Char8View
			Pre( pos >= 0 and pos <= __count, "Char8View substr pos {} out of range for size {}", pos, __count )
			var remaining = __count - pos
			if remaining = 0 then
				return std.Char8View( )
			endif
			return std.Char8View( std.sys.offset( __target, pos ), remaining )
		endfunction

		unsafe function substr( pos as Int64, count as Int64 ) as std.Char8View
			Pre( pos >= 0 and pos <= __count, "Char8View substr pos {} out of range for size {}", pos, __count )
			Pre( count >= 0, "Char8View substr count is negative" )
			var n = std.math.min( count, __count - pos )
			if n = 0 then
				return std.Char8View( )
			endif
			return std.Char8View( std.sys.offset( __target, pos ), n )
		endfunction

		function remove_prefix( n as Int64 = 1 )
			Pre( n >= 0, "Char8View remove_prefix count is negative" )
			if n >= __count then
				__count = 0
			elseif n > 0 then
				__ViewAdvance( self, n )
			endif
		endfunction

		function remove_suffix( n as Int64 = 1 )
			Pre( n >= 0, "Char8View remove_suffix count is negative" )
			if n >= __count then
				__count = 0
			else
				__count = __count - n
			endif
		endfunction

		function resize( new_size as Int64 )
			Pre( new_size >= 0, "Char8View resize count is negative" )
			if new_size < __count then
				__count = new_size
			endif
		endfunction

		' --------------------------------------------------------------------
		' Searching
		' --------------------------------------------------------------------

		unsafe function find( c as Char8, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			if pos >= __count then
				return Optional( of Int64 )( )
			endif
			return __Found( __FindUnit( __target, __count, __IsUnit( c as UInt8 ), pos ) )
		endfunction

		unsafe function find( readonly v as std.Char8View, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			if pos > __count or v.__count > __count - pos then
				return Optional( of Int64 )( )
			endif
			if v.__count = 0 then
				return Optional( of Int64 )( pos )
			endif
			return __Found( __FindText( __target, __count, v.__target, v.__count, pos ) )
		endfunction

		unsafe function find( readonly text as String, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return find( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		unsafe function rfind( c as Char8 ) as Optional( of Int64 )
			return rfind( c, __count )
		endfunction

		unsafe function rfind( c as Char8, pos as Int64 ) as Optional( of Int64 )
			if pos < 0 or __count = 0 then
				return Optional( of Int64 )( )
			endif
			var target = c as UInt8
			var at = std.math.min( pos, __count - 1 )
			while at >= 0
				if __UnitAt( __target, at ) = target then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function rfind( readonly v as std.Char8View ) as Optional( of Int64 )
			return rfind( v, __count )
		endfunction

		unsafe function rfind( readonly v as std.Char8View, pos as Int64 ) as Optional( of Int64 )
			if pos < 0 or v.__count > __count then
				return Optional( of Int64 )( )
			endif
			var at = std.math.min( pos, __count - v.__count )
			if v.__count = 0 then
				return Optional( of Int64 )( at )
			endif
			while at >= 0
				if __SameUnits( std.sys.offset( __target, at ), v.__target, v.__count ) then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function rfind( readonly text as String ) as Optional( of Int64 )
			return rfind( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), __count )
		endfunction

		unsafe function rfind( readonly text as String, pos as Int64 ) as Optional( of Int64 )
			return rfind( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		unsafe function find_first_of( c as Char8, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return find( c, pos )
		endfunction

		unsafe function find_first_of( readonly v as std.Char8View, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			if pos >= __count or v.__count = 0 then
				return Optional( of Int64 )( )
			endif
			return __Found( __FindUnit( __target, __count, __IsAnyUnit( v.__target, v.__count ), pos ) )
		endfunction

		unsafe function find_first_of( readonly text as String, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return find_first_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		function find_first_of_if( of F )( pred as F, pos as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, Char8 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			for i = pos to __count
				if pred( self[i] ) then
					return Optional( of Int64 )( i )
				endif
			next
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_first_not_of( c as Char8, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			var target = c as UInt8
			for i = pos to __count
				if __UnitAt( __target, i ) <> target then
					return Optional( of Int64 )( i )
				endif
			next
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_first_not_of( readonly v as std.Char8View, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			if pos >= __count then
				return Optional( of Int64 )( )
			endif
			if v.__count = 0 then
				return Optional( of Int64 )( pos )
			endif
			for i = pos to __count
				if __FindUnit( v.__target, v.__count, __IsUnit( __UnitAt( __target, i ) ), 0 ) < 0 then
					return Optional( of Int64 )( i )
				endif
			next
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_first_not_of( readonly text as String, pos as Int64 = 0 ) as Optional( of Int64 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return find_first_not_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		function find_first_not_of_if( of F )( pred as F, pos as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, Char8 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			for i = pos to __count
				if not pred( self[i] ) then
					return Optional( of Int64 )( i )
				endif
			next
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_last_of( c as Char8 ) as Optional( of Int64 )
			return rfind( c, __count )
		endfunction

		unsafe function find_last_of( c as Char8, pos as Int64 ) as Optional( of Int64 )
			return rfind( c, pos )
		endfunction

		unsafe function find_last_of( readonly v as std.Char8View ) as Optional( of Int64 )
			return find_last_of( v, __count )
		endfunction

		unsafe function find_last_of( readonly v as std.Char8View, pos as Int64 ) as Optional( of Int64 )
			if pos < 0 or __count = 0 or v.__count = 0 then
				return Optional( of Int64 )( )
			endif
			var at = std.math.min( pos, __count - 1 )
			while at >= 0
				if __FindUnit( v.__target, v.__count, __IsUnit( __UnitAt( __target, at ) ), 0 ) >= 0 then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_last_of( readonly text as String ) as Optional( of Int64 )
			return find_last_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), __count )
		endfunction

		unsafe function find_last_of( readonly text as String, pos as Int64 ) as Optional( of Int64 )
			return find_last_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		function find_last_of_if( of F )( readonly pred as F ) as Optional( of Int64 ) where __tests( F, Char8 )
			return find_last_of_if( pred, __count )
		endfunction

		function find_last_of_if( of F )( pred as F, pos as Int64 ) as Optional( of Int64 ) where __tests( F, Char8 )
			if pos < 0 or __count = 0 then
				return Optional( of Int64 )( )
			endif
			var at = std.math.min( pos, __count - 1 )
			while at >= 0
				if pred( self[at] ) then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_last_not_of( c as Char8 ) as Optional( of Int64 )
			return find_last_not_of( c, __count )
		endfunction

		unsafe function find_last_not_of( c as Char8, pos as Int64 ) as Optional( of Int64 )
			if pos < 0 or __count = 0 then
				return Optional( of Int64 )( )
			endif
			var target = c as UInt8
			var at = std.math.min( pos, __count - 1 )
			while at >= 0
				if __UnitAt( __target, at ) <> target then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_last_not_of( readonly v as std.Char8View ) as Optional( of Int64 )
			return find_last_not_of( v, __count )
		endfunction

		unsafe function find_last_not_of( readonly v as std.Char8View, pos as Int64 ) as Optional( of Int64 )
			if pos < 0 or __count = 0 then
				return Optional( of Int64 )( )
			endif
			var at = std.math.min( pos, __count - 1 )
			if v.__count = 0 then
				return Optional( of Int64 )( at )
			endif
			while at >= 0
				if __FindUnit( v.__target, v.__count, __IsUnit( __UnitAt( __target, at ) ), 0 ) < 0 then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		unsafe function find_last_not_of( readonly text as String ) as Optional( of Int64 )
			return find_last_not_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), __count )
		endfunction

		unsafe function find_last_not_of( readonly text as String, pos as Int64 ) as Optional( of Int64 )
			return find_last_not_of( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ), pos )
		endfunction

		function find_last_not_of_if( of F )( readonly pred as F ) as Optional( of Int64 ) where __tests( F, Char8 )
			return find_last_not_of_if( pred, __count )
		endfunction

		function find_last_not_of_if( of F )( pred as F, pos as Int64 ) as Optional( of Int64 ) where __tests( F, Char8 )
			if pos < 0 or __count = 0 then
				return Optional( of Int64 )( )
			endif
			var at = std.math.min( pos, __count - 1 )
			while at >= 0
				if not pred( self[at] ) then
					return Optional( of Int64 )( at )
				endif
				at = at - 1
			wend
			return Optional( of Int64 )( )
		endfunction

		' --------------------------------------------------------------------
		' Queries
		' --------------------------------------------------------------------

		function starts_with( c as Char8 ) as Boolean
			return __count > 0 and self[0] = c
		endfunction

		unsafe function starts_with( readonly v as std.Char8View ) as Boolean
			return v.__count <= __count and ( v.__count = 0 or __SameUnits( __target, v.__target, v.__count ) )
		endfunction

		unsafe function starts_with( readonly text as String ) as Boolean
			return starts_with( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ) )
		endfunction

		function ends_with( c as Char8 ) as Boolean
			return __count > 0 and self[__count - 1] = c
		endfunction

		unsafe function ends_with( readonly v as std.Char8View ) as Boolean
			return v.__count <= __count and ( v.__count = 0 or __SameUnits( std.sys.offset( __target, __count - v.__count ), v.__target, v.__count ) )
		endfunction

		unsafe function ends_with( readonly text as String ) as Boolean
			return ends_with( std.Char8View( text.__FirstUnit( ), text.__UnitCount( ) ) )
		endfunction

		function contains( c as Char8 ) as Boolean
			return find( c ).has_value( )
		endfunction

		function contains( readonly v as std.Char8View ) as Boolean
			return find( v ).has_value( )
		endfunction

		function contains( readonly text as String ) as Boolean
			return find( text ).has_value( )
		endfunction

		function all_of( c as Char8, pos as Int64 = 0 ) as Boolean
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return not find_first_not_of( c, pos ).has_value( )
		endfunction

		function all_of( readonly v as std.Char8View, pos as Int64 = 0 ) as Boolean
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return not find_first_not_of( v, pos ).has_value( )
		endfunction

		function all_of( readonly text as String, pos as Int64 = 0 ) as Boolean
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return not find_first_not_of( text, pos ).has_value( )
		endfunction

		function all_of_if( of F )( readonly pred as F, pos as Int64 = 0 ) as Boolean where __tests( F, Char8 )
			Pre( pos >= 0, "start {} out of range for size {}", pos, __count )
			return not find_first_not_of_if( pred, pos ).has_value( )
		endfunction

		' --------------------------------------------------------------------
		' Popping & Splitting
		' --------------------------------------------------------------------

		function pop_front( ) as Char8
			Pre( __count > 0, "Char8View is empty" )
			var value = self[0]
			__ViewAdvance( self, 1 )
			return value
		endfunction

		function pop_front( count as Int64 ) as std.Char8View
			Pre( count >= 0, "Char8View pop_front count is negative" )
			var n = std.math.min( count, __count )
			var result = substr( 0, n )
			remove_prefix( n )
			return result
		endfunction

		function pop_back( ) as Char8
			Pre( __count > 0, "Char8View is empty" )
			var value = self[__count - 1]
			__count = __count - 1
			return value
		endfunction

		function pop_back( count as Int64 ) as std.Char8View
			Pre( count >= 0, "Char8View pop_back count is negative" )
			var n = std.math.min( count, __count )
			var result = substr( __count - n, n )
			__count = __count - n
			return result
		endfunction

		function pop_front_until( delim as Char8, discard as Boolean = true ) as std.Char8View
			var found = find( delim )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return result
		endfunction

		function pop_front_until( readonly delim as std.Char8View, discard as Boolean = true ) as std.Char8View
			var found = find( delim )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + delim.__count )
			else
				remove_prefix( pos )
			endif
			return result
		endfunction

		unsafe function pop_front_until( readonly delim as String, discard as Boolean = true ) as std.Char8View
			return pop_front_until( std.Char8View( delim.__FirstUnit( ), delim.__UnitCount( ) ), discard )
		endfunction

		function pop_front_until_if( of F )( readonly pred as F, discard as Boolean = true ) as std.Char8View where __tests( F, Char8 )
			var found = find_first_of_if( pred )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return result
		endfunction

		function pop_front_until_any( readonly chars as std.Char8View, discard as Boolean = true ) as std.Char8View
			var found = find_first_of( chars )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return result
		endfunction

		unsafe function pop_front_until_any( readonly chars as String, discard as Boolean = true ) as std.Char8View
			return pop_front_until_any( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ), discard )
		endfunction

		function try_pop_front_until( delim as Char8, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = find( delim )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		function try_pop_front_until( readonly delim as std.Char8View, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = find( delim )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + delim.__count )
			else
				remove_prefix( pos )
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		unsafe function try_pop_front_until( readonly delim as String, discard as Boolean = true ) as Optional( of std.Char8View )
			return try_pop_front_until( std.Char8View( delim.__FirstUnit( ), delim.__UnitCount( ) ), discard )
		endfunction

		function try_pop_front_until_if( of F )( readonly pred as F, discard as Boolean = true ) as Optional( of std.Char8View ) where __tests( F, Char8 )
			var found = find_first_of_if( pred )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		function try_pop_front_until_any( readonly chars as std.Char8View, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = find_first_of( chars )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( 0, pos )
			if discard then
				remove_prefix( pos + 1 )
			else
				remove_prefix( pos )
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		unsafe function try_pop_front_until_any( readonly chars as String, discard as Boolean = true ) as Optional( of std.Char8View )
			return try_pop_front_until_any( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ), discard )
		endfunction

		function pop_front_while( c as Char8 ) as std.Char8View
			var found = find_first_not_of( c )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_front( found.value( ) )
		endfunction

		function pop_front_while( readonly chars as std.Char8View ) as std.Char8View
			var found = find_first_not_of( chars )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_front( found.value( ) )
		endfunction

		unsafe function pop_front_while( readonly chars as String ) as std.Char8View
			return pop_front_while( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ) )
		endfunction

		function pop_front_while_if( of F )( readonly pred as F ) as std.Char8View where __tests( F, Char8 )
			var found = find_first_not_of_if( pred )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_front( found.value( ) )
		endfunction

		function pop_back_until( delim as Char8, discard as Boolean = true ) as std.Char8View
			var found = rfind( delim )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return result
		endfunction

		function pop_back_until( readonly delim as std.Char8View, discard as Boolean = true ) as std.Char8View
			var found = rfind( delim )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( pos + delim.__count )
			if discard then
				__count = pos
			else
				__count = pos + delim.__count
			endif
			return result
		endfunction

		unsafe function pop_back_until( readonly delim as String, discard as Boolean = true ) as std.Char8View
			return pop_back_until( std.Char8View( delim.__FirstUnit( ), delim.__UnitCount( ) ), discard )
		endfunction

		function pop_back_until_if( of F )( readonly pred as F, discard as Boolean = true ) as std.Char8View where __tests( F, Char8 )
			var found = find_last_of_if( pred )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return result
		endfunction

		function pop_back_until_any( readonly chars as std.Char8View, discard as Boolean = true ) as std.Char8View
			var found = find_last_of( chars )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return result
		endfunction

		unsafe function pop_back_until_any( readonly chars as String, discard as Boolean = true ) as std.Char8View
			return pop_back_until_any( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ), discard )
		endfunction

		function try_pop_back_until( delim as Char8, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = rfind( delim )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		function try_pop_back_until( readonly delim as std.Char8View, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = rfind( delim )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( pos + delim.__count )
			if discard then
				__count = pos
			else
				__count = pos + delim.__count
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		unsafe function try_pop_back_until( readonly delim as String, discard as Boolean = true ) as Optional( of std.Char8View )
			return try_pop_back_until( std.Char8View( delim.__FirstUnit( ), delim.__UnitCount( ) ), discard )
		endfunction

		function try_pop_back_until_if( of F )( readonly pred as F, discard as Boolean = true ) as Optional( of std.Char8View ) where __tests( F, Char8 )
			var found = find_last_of_if( pred )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		function try_pop_back_until_any( readonly chars as std.Char8View, discard as Boolean = true ) as Optional( of std.Char8View )
			var found = find_last_of( chars )
			if not found.has_value( ) then
				return Optional( of std.Char8View )( )
			endif
			var pos = found.value( )
			var result = substr( pos + 1 )
			if discard then
				__count = pos
			else
				__count = pos + 1
			endif
			return Optional( of std.Char8View )( result )
		endfunction

		unsafe function try_pop_back_until_any( readonly chars as String, discard as Boolean = true ) as Optional( of std.Char8View )
			return try_pop_back_until_any( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ), discard )
		endfunction

		function pop_back_while( c as Char8 ) as std.Char8View
			var found = find_last_not_of( c )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_back( __count - ( found.value( ) + 1 ) )
		endfunction

		function pop_back_while( readonly chars as std.Char8View ) as std.Char8View
			var found = find_last_not_of( chars )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_back( __count - ( found.value( ) + 1 ) )
		endfunction

		unsafe function pop_back_while( readonly chars as String ) as std.Char8View
			return pop_back_while( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ) )
		endfunction

		function pop_back_while_if( of F )( readonly pred as F ) as std.Char8View where __tests( F, Char8 )
			var found = find_last_not_of_if( pred )
			if not found.has_value( ) then
				var result = self
				clear( )
				return result
			endif
			return pop_back( __count - ( found.value( ) + 1 ) )
		endfunction

		' --------------------------------------------------------------------
		' Remove prefix/suffix until/while & Trimming
		' --------------------------------------------------------------------

		function remove_prefix_until( delim as Char8, discard as Boolean = true )
			_ = pop_front_until( delim, discard )
		endfunction

		function remove_prefix_until( readonly delim as std.Char8View, discard as Boolean = true )
			_ = pop_front_until( delim, discard )
		endfunction

		function remove_prefix_until( readonly delim as String, discard as Boolean = true )
			_ = pop_front_until( delim, discard )
		endfunction

		function remove_prefix_until_if( of F )( readonly pred as F, discard as Boolean = true ) where __tests( F, Char8 )
			_ = pop_front_until_if( pred, discard )
		endfunction

		function remove_prefix_while( c as Char8 )
			var found = find_first_not_of( c )
			if not found.has_value( ) then
				clear( )
			else
				remove_prefix( found.value( ) )
			endif
		endfunction

		function remove_prefix_while( readonly chars as std.Char8View )
			var found = find_first_not_of( chars )
			if not found.has_value( ) then
				clear( )
			else
				remove_prefix( found.value( ) )
			endif
		endfunction

		unsafe function remove_prefix_while( readonly chars as String )
			remove_prefix_while( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ) )
		endfunction

		function remove_prefix_while_if( of F )( readonly pred as F ) where __tests( F, Char8 )
			var found = find_first_not_of_if( pred )
			if not found.has_value( ) then
				clear( )
			else
				remove_prefix( found.value( ) )
			endif
		endfunction

		function remove_suffix_until( delim as Char8, discard as Boolean = true )
			_ = pop_back_until( delim, discard )
		endfunction

		function remove_suffix_until( readonly delim as std.Char8View, discard as Boolean = true )
			_ = pop_back_until( delim, discard )
		endfunction

		function remove_suffix_until( readonly delim as String, discard as Boolean = true )
			_ = pop_back_until( delim, discard )
		endfunction

		function remove_suffix_until_if( of F )( readonly pred as F, discard as Boolean = true ) where __tests( F, Char8 )
			_ = pop_back_until_if( pred, discard )
		endfunction

		function remove_suffix_while( c as Char8 )
			var found = find_last_not_of( c )
			if not found.has_value( ) then
				clear( )
			else
				__count = found.value( ) + 1
			endif
		endfunction

		function remove_suffix_while( readonly chars as std.Char8View )
			var found = find_last_not_of( chars )
			if not found.has_value( ) then
				clear( )
			else
				__count = found.value( ) + 1
			endif
		endfunction

		unsafe function remove_suffix_while( readonly chars as String )
			remove_suffix_while( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ) )
		endfunction

		function remove_suffix_while_if( of F )( readonly pred as F ) where __tests( F, Char8 )
			var found = find_last_not_of_if( pred )
			if not found.has_value( ) then
				clear( )
			else
				__count = found.value( ) + 1
			endif
		endfunction

		function trim_prefix( )
			var at = 0
			while at < __count and __IsAsciiSpace( self[at] )
				at = at + 1
			wend
			remove_prefix( at )
		endfunction

		function trim_prefix_copy( ) as std.Char8View
			var result = self
			result.trim_prefix( )
			return result
		endfunction

		function trim_suffix( )
			while __count > 0 and __IsAsciiSpace( self[__count - 1] )
				__count = __count - 1
			wend
		endfunction

		function trim_suffix_copy( ) as std.Char8View
			var result = self
			result.trim_suffix( )
			return result
		endfunction

		function trim( )
			trim_prefix( )
			trim_suffix( )
		endfunction

		function trim( readonly chars as std.Char8View )
			remove_prefix_while( chars )
			remove_suffix_while( chars )
		endfunction

		unsafe function trim( readonly chars as String )
			trim( std.Char8View( chars.__FirstUnit( ), chars.__UnitCount( ) ) )
		endfunction

		function trim_copy( ) as std.Char8View
			var result = self
			result.trim( )
			return result
		endfunction

		function trim_copy( readonly chars as std.Char8View ) as std.Char8View
			var result = self
			result.trim( chars )
			return result
		endfunction

		function trim_copy( readonly chars as String ) as std.Char8View
			var result = self
			result.trim( chars )
			return result
		endfunction

		' --------------------------------------------------------------------
		' Comparison, Hashing & Conversions
		' --------------------------------------------------------------------

		unsafe function compare( readonly other as std.Char8View ) as Int32
			return __CompareAt( __target, __count, other.__target, other.__count )
		endfunction

		unsafe function compare( readonly text as String ) as Int32
			return __CompareAt( __target, __count, text.__FirstUnit( ), text.__UnitCount( ) )
		endfunction

		unsafe function __Same( readonly other as std.Char8View ) as Boolean
			return __count = other.__count and ( __count = 0 or __SameUnits( __target, other.__target, __count ) )
		endfunction

		unsafe function __SameText( readonly text as String ) as Boolean
			var count = text.__UnitCount( )
			return __count = count and ( __count = 0 or __SameUnits( __target, text.__FirstUnit( ), __count ) )
		endfunction

		unsafe function hash( ) as UInt64
			return __HashUnits( __target, __count )
		endfunction

		unsafe function to_units( ) as Char8[]
			if __count = 0 then
				return Char8[0]
			endif
			return std.sys.view( Char8, __target, __count )
		endfunction

		operator as Char8[]
			return to_units( )
		endoperator

		function try_to_string( ) as Optional( of String )
			var units = to_units( )
			if __UnitsState( units ) < 0 then
				return Optional( of String )( )
			endif
			return Optional( of String )( String( units ) )
		endfunction

		operator as String
			return String( to_units( ) )
		endoperator
	endclass
endnamespace

operator <=>( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

operator =( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator

operator <( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return lhs.compare( rhs ) < 0
endoperator

operator <=( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return lhs.compare( rhs ) <= 0
endoperator

operator >( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return lhs.compare( rhs ) > 0
endoperator

operator >=( readonly lhs as std.Char8View, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return lhs.compare( rhs ) >= 0
endoperator

operator <=>( readonly lhs as std.Char8View, readonly rhs as String ) precedence 9 as Int32
	return lhs.compare( rhs )
endoperator

operator =( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return lhs.__SameText( rhs )
endoperator

operator <>( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return not lhs.__SameText( rhs )
endoperator

operator <( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return lhs.compare( rhs ) < 0
endoperator

operator <=( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return lhs.compare( rhs ) <= 0
endoperator

operator >( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return lhs.compare( rhs ) > 0
endoperator

operator >=( readonly lhs as std.Char8View, readonly rhs as String ) precedence 10 as Boolean
	return lhs.compare( rhs ) >= 0
endoperator

operator <=>( readonly lhs as String, readonly rhs as std.Char8View ) precedence 9 as Int32
	return -rhs.compare( lhs )
endoperator

operator =( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return rhs.__SameText( lhs )
endoperator

operator <>( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return not rhs.__SameText( lhs )
endoperator

operator <( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return rhs.compare( lhs ) > 0
endoperator

operator <=( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return rhs.compare( lhs ) >= 0
endoperator

operator >( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return rhs.compare( lhs ) < 0
endoperator

operator >=( readonly lhs as String, readonly rhs as std.Char8View ) precedence 10 as Boolean
	return rhs.compare( lhs ) <= 0
endoperator

namespace std.numeric
	unsafe function from_chars( readonly view as std.Char8View, value mutable, readonly ...args ) as std.numeric.ParseResult where std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		if view.is_empty( ) then
			return value.from_chars( Char8[0], ...args )
		endif
		return value.from_chars( std.sys.view( Char8, view.__Data( ), view.size( ) ), ...args )
	endfunction

	unsafe function from_chars( readonly view as std.Char8View, value mutable, start as Int64 = 0 ) as std.numeric.ParseResult where not std.numeric.__ParsesItself( std.refl.typeof( value ), Char8[] )
		Pre( start >= 0 and start <= view.size( ), "start {} out of range for size {}", start, view.size( ) )
		if view.is_empty( ) then
			return std.numeric.__FromUnits( Char8[0], value, 0 )
		endif
		return std.numeric.__FromUnits( std.sys.view( Char8, view.__Data( ), view.size( ) ), value, start )
	endfunction
endnamespace
