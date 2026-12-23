' import std.bitset: std.Bitset

namespace std
	function is_unsigned_integer( T as Type const ) as Boolean
		return T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64 or T is UInt128
	endfunction

	' The bits of a T, where bit 0 is the lowest, as Booleans or as groups of
	' neighbouring bits that hold a number.  It is the size of a T
	class Bitset( of T ) where std.is_unsigned_integer( T )
		private var word = 0 as T

		function Bitset( )
		endfunction

		function Bitset( bits as T )
			word = bits
		endfunction

		function bits( ) as T
			return word
		endfunction

		' How many bits there are
		function size( ) as Int64
			return std.refl.bits( T )
		endfunction

		operator []( index as Int64 ) as Boolean
			__check( index, 1 )
			return ( ( word >> index ) & ( 1 as T ) ) <> ( 0 as T )
		endoperator

		operator []=( index as Int64, value as Boolean )
			__check( index, 1 )
			if value then
				word = word | ( ( 1 as T ) << index )
			else
				word = word & !( ( 1 as T ) << index )
			endif
		endoperator

		' Sets the bits at some positions, such as set_bits( 1, 2, 4 )
		function set_bits( ...positions as Int64 )
			foreach position in positions
				self[position] = true
			next
		endfunction

		' The number in the count bits that start at bit first
		function get_field( first as Int64, count as Int64 ) as T
			__check( first, count )
			return ( word >> first ) & __mask( count )
		endfunction

		' Puts a number in the count bits that start at bit first.  One that does
		' not fit in them is a precondition violation
		function set_field( first as Int64, count as Int64, value as T )
			__check( first, count )
			if value > __mask( count ) then
				precondition_violation( "value does not fit in the bits" )
			endif
			word = ( word & !( __mask( count ) << first ) ) | ( value << first )
		endfunction

		' How many bits are set
		unsafe function count( ) as Int64
			if std.refl.bits( T ) > 64 then
				return ( __PopCount( ( word >> ( std.refl.bits( T ) - 64 ) ) as UInt64 ) + __PopCount( ( word & __mask( 64 ) ) as UInt64 ) ) as Int64
			else
				return __PopCount( word as UInt64 ) as Int64
			endif
		endfunction

		function any( ) as Boolean
			return word <> ( 0 as T )
		endfunction

		function none( ) as Boolean
			return word = ( 0 as T )
		endfunction

		function all( ) as Boolean
			return word = !( 0 as T )
		endfunction

		function clear( )
			word = 0 as T
		endfunction

		' Every bit as 0 or 1, the highest first, as binary numbers are written
		operator as String
			var text as Char8[]
			for i = 1 to const size( ) + 1
				if self[size( ) - i] then
					text.append( 49 as Char8 )
				else
					text.append( 48 as Char8 )
				endif
			next
			return String( text )
		endoperator

		private function __mask( count as Int64 ) as T
			return !( 0 as T ) >> ( std.refl.bits( T ) - count )
		endfunction

		private function __check( first as Int64, count as Int64 )
			if first < 0 or count < 1 or count > std.refl.bits( T ) - first then
				precondition_violation( "bits out of range" )
			endif
		endfunction
	endclass
endnamespace

operator &( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 6 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) & rhs.bits( ) )
endoperator

operator ^( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 7 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) ^ rhs.bits( ) )
endoperator

operator |( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 8 as std.Bitset( of T )
	return std.Bitset( of T )( lhs.bits( ) | rhs.bits( ) )
endoperator

operator !( of T )( value as std.Bitset( of T ) ) precedence 2 as std.Bitset( of T )
	return std.Bitset( of T )( !value.bits( ) )
endoperator

operator =( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 10 as Boolean
	return lhs.bits( ) = rhs.bits( )
endoperator

operator <>( of T )( lhs as std.Bitset( of T ), rhs as std.Bitset( of T ) ) precedence 10 as Boolean
	return lhs.bits( ) <> rhs.bits( )
endoperator
