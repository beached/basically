' ----------------------------------------------------------------------------
' Hashes
' ----------------------------------------------------------------------------

' Both halves of a * b, so that every bit of a changes about half of the result
function __Mix( a as UInt64, b as UInt64 ) as UInt64
	var product = ( a as UInt128 ) * ( b as UInt128 )
	return ( ( product >> 64 ) as UInt64 ) ^ ( ( product & UInt128( 18446744073709551615 ) ) as UInt64 )
endfunction

' The bits of an integer that can be negative
function __Bits( value as Int64 ) as UInt64
	if value < 0 then
		return !( ( -( value + 1 ) ) as UInt64 )
	endif
	return value as UInt64
endfunction

' A T, which is a number, that need not be aligned, as a UInt64
unsafe function __WordAt( T as Type const, from as Handle, index as Int64 ) as UInt64
	return std.sys.view( T, std.sys.offset( from, index ), 1 )[0] as UInt64
endfunction

' The hash of count units, 16 at a time, in the way wyhash does.  The last
' numbers read overlap those before
unsafe function __HashUnits( from as Handle, count as Int64 ) as UInt64
	const first = UInt64( 11562461410679940143 )
	const second = UInt64( 16646288086500911323 )
	var seed = UInt64( 10285213230658275043 )
	var a = 0 as UInt64
	var b = 0 as UInt64
	if count > 16 then
		var i = 0
		while i + 16 < count
			seed = __Mix( __WordAt( UInt64, from, i ) ^ first, __WordAt( UInt64, from, i + 8 ) ^ seed )
			i = i + 16
		wend
		a = __WordAt( UInt64, from, count - 16 )
		b = __WordAt( UInt64, from, count - 8 )
	elseif count >= 8 then
		a = __WordAt( UInt64, from, 0 )
		b = __WordAt( UInt64, from, count - 8 )
	elseif count >= 4 then
		a = __WordAt( UInt32, from, 0 )
		b = __WordAt( UInt32, from, count - 4 )
	elseif count > 0 then
		a = ( __WordAt( UInt8, from, 0 ) << 16 ) | ( __WordAt( UInt8, from, count / 2 ) << 8 ) | __WordAt( UInt8, from, count - 1 )
	endif
	return __Mix( second ^ ( count as UInt64 ), __Mix( a ^ first, b ^ seed ) )
endfunction

' Whether a T is a number that has one way to be written, which leaves out floats
function __IsWhole( T as Type const ) as Boolean
	return T is Int8 or T is Int16 or T is Int32 or T is Int64 or T is UInt8 or T is UInt16 or T is UInt32 or T is UInt64
endfunction

' Units of text, which can be used to find a String without making one
function __IsUnits( T as Type const ) as Boolean
	return T is Char8[] or T is Byte[]
endfunction

' Whether a class says what its hash is
function __HasHash( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ).hash( ) ^ ( 0 as UInt64 ) )
endfunction

function __IsEnum( T as Type const ) as Boolean
	return not __IsWhole( T ) and not T is Boolean and not T is Byte and not T is Char8 and not T is CodePoint and not T is Int128 and not T is UInt128 and not T is Float32 and not T is Float64 and not std.refl.isclass( T ) and std.refl.valid( std.refl.value( T ) as Int64 )
endfunction

namespace std
	' A fraction that is part of a type, such as how many seconds a unit of time
	' has.  It has no value of its own: Num and Den are used from its type, as in
	' Period.Num
	class Ratio( of Num as Int64 const, Den as Int64 const ) where Den > 0
	endclass

	alias Nano = std.Ratio( of 1, 1000000000 )
	alias Micro = std.Ratio( of 1, 1000000 )
	alias Milli = std.Ratio( of 1, 1000 )
	alias Centi = std.Ratio( of 1, 100 )
	alias Deci = std.Ratio( of 1, 10 )
	alias One = std.Ratio( of 1, 1 )
	alias Deca = std.Ratio( of 10, 1 )
	alias Hecto = std.Ratio( of 100, 1 )
	alias Kilo = std.Ratio( of 1000, 1 )
	alias Mega = std.Ratio( of 1000000, 1 )
	alias Giga = std.Ratio( of 1000000000, 1 )
endnamespace

namespace std
	' Whether std.hash can be used on a T, and so whether it can be a key.  Floats
	' cannot, as 0.0 and -0.0 are equal and a NaN does not equal itself
	function is_hashable( T as Type const ) as Boolean
		if __IsWhole( T ) or T is Boolean or T is Byte or T is Char8 or T is CodePoint or T is Int128 or T is UInt128 or T is String or T is Char then
			return true
		elseif __HasHash( T ) or __IsEnum( T ) then
			return true
		elseif std.refl.valid( std.refl.rank( T ) ) then
			return std.is_hashable( std.refl.elementtype( T ) )
		endif
		return false
	endfunction

	' A number worked out from a value, that is the same for values that are equal
	' and most likely differs for others.  A class has one when it has a
	' hash( ) as UInt64
	unsafe function hash( value ) as UInt64 where std.is_hashable( std.refl.typeof( value ) )
		alias T = std.refl.typeof( value )
		const by = UInt64( 11400714819323198485 )
		if T is UInt64 then
			return __Mix( value, by )
		elseif T is Boolean then
			if value then
				return by
			endif
			return 0 as UInt64
		elseif T is Byte then
			return __Mix( ( value as UInt8 ) as UInt64, by )
		elseif __IsWhole( T ) or __IsEnum( T ) or T is Char8 or T is CodePoint then
			if T is Char8 or T is CodePoint then
				return __Mix( ( value as UInt32 ) as UInt64, by )
			else
				return __Mix( __Bits( value as Int64 ), by )
			endif
		elseif T is UInt128 then
			return __Mix( __Mix( ( value >> 64 ) as UInt64, by ) ^ ( ( value & UInt128( 18446744073709551615 ) ) as UInt64 ), by )
		elseif T is Int128 then
			if value < ( 0 as Int128 ) then
				return !std.hash( ( -( value + ( 1 as Int128 ) ) ) as UInt128 )
			endif
			return std.hash( value as UInt128 )
		elseif T is String then
			return value.__Hash( )
		elseif T is Char then
			return std.hash( value as String )
		elseif __HasHash( T ) then
			return __Mix( value.hash( ), by )
		elseif __IsUnits( T ) then
			return __HashUnits( std.sys.handle_of( value ), value.size( ) )
		else
			var result = value.size( ) as UInt64
			foreach element in value
				result = __Mix( result ^ std.hash( element ), by )
			next
			return result
		endif
	endfunction

	' The hash of several values together, for the hash( ) of a class
	function hash( first, second, ...others ) as UInt64
		var result = __Mix( std.hash( first ), UInt64( 11400714819323198485 ) ) ^ std.hash( second )
		foreach other in others
			result = __Mix( result, UInt64( 11400714819323198485 ) ) ^ std.hash( other )
		next
		return result
	endfunction
endnamespace
