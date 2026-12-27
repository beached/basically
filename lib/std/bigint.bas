' import std.bigint: std.BigInt, a signed integer of any size.
' Text is base 10

' The types that a std.BigInt can be made from, and be used with
function __IsBigSource( T as Type const ) as Boolean
	return __IsWhole( T ) or T is Int128 or T is UInt128
endfunction

' A magnitude is limbs of 64 bits, the lowest first, with no zeros at the top,
' so zero has none

function __BigTrim( limbs as UInt64[] mutable )
	while limbs.size( ) > 0
		if limbs[limbs.size( ) - 1] <> 0u then
			return
		endif
		limbs.pop( )
	wend
endfunction

' -1, 0 or 1 as lhs is less than, equal to or more than rhs
function __BigCompare( lhs as UInt64[], rhs as UInt64[] ) as Int32
	if lhs.size( ) < rhs.size( ) then
		return -1
	elseif lhs.size( ) > rhs.size( ) then
		return 1
	endif
	var at = lhs.size( ) - 1
	while at >= 0
		if lhs[at] < rhs[at] then
			return -1
		elseif lhs[at] > rhs[at] then
			return 1
		endif
		at -= 1
	wend
	return 0
endfunction

function __BigAdd( lhs as UInt64[], rhs as UInt64[] ) as UInt64[]
	var size = std.math.max( lhs.size( ), rhs.size( ) )
	var result as UInt64[]
	result.reserve( size + 1 )
	var carry = 0u
	for at = 0 to size
		var sum = carry as UInt128
		if at < lhs.size( ) then
			sum += lhs[at] as UInt128
		endif
		if at < rhs.size( ) then
			sum += rhs[at] as UInt128
		endif
		result.append( UInt64.from_wrapped( sum ) )
		carry = UInt64.from_wrapped( sum >> 64 )
	next
	if carry <> 0u then
		result.append( carry )
	endif
	return result
endfunction

' lhs - rhs, where lhs is at least rhs
function __BigSubtract( lhs as UInt64[], rhs as UInt64[] ) as UInt64[]
	var result as UInt64[]
	result.reserve( lhs.size( ) )
	var borrow = 0u
	for at = 0 to lhs.size( )
		var other = 0u
		if at < rhs.size( ) then
			other = rhs[at]
		endif
		var difference = lhs[at].sub_wrapped( other )
		result.append( difference.sub_wrapped( borrow ) )
		if lhs[at] < other or difference < borrow then
			borrow = 1u
		else
			borrow = 0u
		endif
	next
	__BigTrim( result )
	return result
endfunction

' Divides by a number that is less than 2 ** 32, giving the remainder.  A half
' of a limb is divided at a time, so that a UInt64 is enough
function __BigDivideSmall( limbs as UInt64[] mutable, divisor as UInt64 ) as UInt64
	var remainder = 0u
	var at = limbs.size( ) - 1
	while at >= 0
		var high = ( remainder << 32 ) | ( limbs[at] >> 32 )
		remainder = high % divisor
		var low = ( remainder << 32 ) | ( limbs[at] & &HFFFFFFFFu )
		remainder = low % divisor
		limbs[at] = ( ( high / divisor ) << 32 ) | ( low / divisor )
		at -= 1
	wend
	__BigTrim( limbs )
	return remainder
endfunction

namespace std
	class BigInt
		private var magnitude as UInt64[]
		' Never for zero
		private var negative = false

		function BigInt( )
		endfunction

		function BigInt( of T )( value as T ) where __IsBigSource( T )
			var rest = 0 as UInt128
			if T is UInt128 then
				rest = value as UInt128
			else
				var wide = value as Int128
				negative = wide < ( 0 as Int128 )
				if negative then
					' The lowest value has no positive Int128, but wide + 1 does
					rest = ( -( wide + ( 1 as Int128 ) ) ) as UInt128 + ( 1 as UInt128 )
				else
					rest = wide as UInt128
				endif
			endif
			while rest <> ( 0 as UInt128 )
				magnitude.append( UInt64.from_wrapped( rest ) )
				rest = rest >> 64
			wend
		endfunction

		function is_positive( ) as Boolean
			return not negative and magnitude.size( ) > 0
		endfunction

		function is_negative( ) as Boolean
			return negative
		endfunction

		' -1, 0 or 1 as the number is negative, zero or positive
		function signum( ) as std.BigInt
			if negative then
				return std.BigInt( -1 )
			elseif magnitude.size( ) > 0 then
				return std.BigInt( 1 )
			endif
			return std.BigInt( )
		endfunction

		function abs( ) as std.BigInt
			var result as std.BigInt
			result.magnitude = magnitude
			return result
		endfunction

		' The distance between two numbers
		function abs_diff( other as std.BigInt ) as std.BigInt
			var result = __Plus( other, not other.negative )
			result.negative = false
			return result
		endfunction

		' The operators are outside the class, so these are what they call

		function __Compare( other as std.BigInt ) as Int32
			if negative <> other.negative then
				if negative then
					return -1
				endif
				return 1
			endif
			if negative then
				return __BigCompare( other.magnitude, magnitude )
			endif
			return __BigCompare( magnitude, other.magnitude )
		endfunction

		function __Negated( ) as std.BigInt
			var result as std.BigInt
			result.magnitude = magnitude
			result.negative = not negative and magnitude.size( ) > 0
			return result
		endfunction

		function __Add( other as std.BigInt ) as std.BigInt
			return __Plus( other, other.negative )
		endfunction

		function __Subtract( other as std.BigInt ) as std.BigInt
			return __Plus( other, not other.negative )
		endfunction

		' Adds other's magnitude with the given sign
		private function __Plus( other as std.BigInt, other_negative as Boolean ) as std.BigInt
			var result as std.BigInt
			var sign = negative
			if negative = other_negative then
				result.magnitude = __BigAdd( magnitude, other.magnitude )
			elseif __BigCompare( magnitude, other.magnitude ) >= 0 then
				result.magnitude = __BigSubtract( magnitude, other.magnitude )
			else
				result.magnitude = __BigSubtract( other.magnitude, magnitude )
				sign = other_negative
			endif
			result.negative = sign and result.magnitude.size( ) > 0
			return result
		endfunction

		operator as String
			if magnitude.size( ) = 0 then
				return "0"
			endif
			' A limb has at most 20 digits, and there may be a -
			var units = Char8[magnitude.size( ) * 20 + 1]
			var at = units.size( )
			var rest = magnitude
			while rest.size( ) > 0
				' 9 digits at a time, all of them unless these are the first
				var part = __BigDivideSmall( rest, 1000000000u )
				var digits = 0
				repeat
					at -= 1
					units[at] = ( part % 10u + 48u ) as Char8
					part = part / 10u
					digits += 1
				until part = 0u and ( digits = 9 or rest.size( ) = 0 )
			wend
			if negative then
				at -= 1
				units[at] = 45 as Char8
			endif
			return String( units.slice( at ) )
		endoperator
	endclass
endnamespace

operator -( value as std.BigInt ) as std.BigInt
	return value.__Negated( )
endoperator

operator +( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Add( rhs )
endoperator

operator +( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Add( std.BigInt( rhs ) )
endoperator

operator +( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Add( rhs )
endoperator

operator -( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Subtract( rhs )
endoperator

operator -( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Subtract( std.BigInt( rhs ) )
endoperator

operator -( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Subtract( rhs )
endoperator

operator <=>( lhs as std.BigInt, rhs as std.BigInt ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator <=>( of T )( lhs as std.BigInt, rhs as T ) precedence 9 as Int32 where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) )
endoperator

operator <=>( of T )( lhs as T, rhs as std.BigInt ) precedence 9 as Int32 where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs )
endoperator

operator =( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) = 0
endoperator

operator =( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) = 0
endoperator

operator =( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) = 0
endoperator

operator <>( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <> 0
endoperator

operator <>( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) <> 0
endoperator

operator <>( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) <> 0
endoperator

operator <( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) < 0
endoperator

operator <( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) < 0
endoperator

operator <=( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator <=( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) <= 0
endoperator

operator <=( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) <= 0
endoperator

operator >( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) > 0
endoperator

operator >( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) > 0
endoperator

operator >=( lhs as std.BigInt, rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator

operator >=( of T )( lhs as std.BigInt, rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) >= 0
endoperator

operator >=( of T )( lhs as T, rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) >= 0
endoperator
