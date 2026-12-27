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
		_ = limbs.pop( )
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

' Adds count limbs of source, from sourceFrom on, into target at at, carrying as
' far as it goes
function __BigAddAt( target as UInt64[] mutable, at as Int64, source as UInt64[], sourceFrom as Int64, count as Int64 )
	var carry = 0u
	var i = 0
	while i < count or carry <> 0u
		var sum = ( target[at + i] as UInt128 ) + ( carry as UInt128 )
		if i < count then
			sum += source[sourceFrom + i] as UInt128
		endif
		target[at + i] = UInt64.from_wrapped( sum )
		carry = UInt64.from_wrapped( sum >> 64 )
		i += 1
	wend
endfunction

' Below this many limbs, Karatsuba is slower than multiplying each limb of one
' by each of the other.  It must be at least 4, so that the halves get shorter
const __BigKaratsubaFrom = 32

' Multiplies each limb of a range of lhs by each of a range of rhs, into the
' zeros of result at at
function __BigMultiplyBasic( result as UInt64[] mutable, at as Int64, lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	for i = 0 to lhsCount
		var factor = lhs[lhsFrom + i] as UInt128
		var carry = 0u
		for j = 0 to rhsCount
			' At most ( 2 ** 64 - 1 ) ** 2 + 2 * ( 2 ** 64 - 1 ), which just fits
			var sum = factor * ( rhs[rhsFrom + j] as UInt128 ) + ( result[at + i + j] as UInt128 ) + ( carry as UInt128 )
			result[at + i + j] = UInt64.from_wrapped( sum )
			carry = UInt64.from_wrapped( sum >> 64 )
		next
		result[at + i + rhsCount] = carry
	next
endfunction

' Karatsuba's multiplication of two ranges of count limbs, into the 2 * count
' zeros of result at at.  With each number as a high and a low half, it takes
' three multiplications of half the size instead of four, as
' low * high + high * low is
' ( low + high ) * ( low + high ) - low * low - high * high
function __BigKaratsuba( result as UInt64[] mutable, at as Int64, lhs as UInt64[], lhsFrom as Int64, rhs as UInt64[], rhsFrom as Int64, count as Int64 )
	if count < __BigKaratsubaFrom then
		__BigMultiplyBasic( result, at, lhs, lhsFrom, count, rhs, rhsFrom, count )
		return
	endif
	var low = count / 2
	var high = count - low
	__BigKaratsuba( result, at, lhs, lhsFrom, rhs, rhsFrom, low )
	__BigKaratsuba( result, at + 2 * low, lhs, lhsFrom + low, rhs, rhsFrom + low, high )

	var lhsSum = UInt64[high + 1]
	__BigAddAt( lhsSum, 0, lhs, lhsFrom + low, high )
	__BigAddAt( lhsSum, 0, lhs, lhsFrom, low )
	var rhsSum = UInt64[high + 1]
	__BigAddAt( rhsSum, 0, rhs, rhsFrom + low, high )
	__BigAddAt( rhsSum, 0, rhs, rhsFrom, low )

	var middle = UInt64[2 * high + 2]
	__BigKaratsuba( middle, 0, lhsSum, 0, rhsSum, 0, high + 1 )
	__BigSubtractAt( middle, result, at, 2 * low )
	__BigSubtractAt( middle, result, at + 2 * low, 2 * high )
	' The limbs of middle that are beyond the end of the result are zeros
	__BigAddAt( result, at + low, middle, 0, std.math.min( middle.size( ), 2 * count - low ) )
endfunction

' Takes count limbs of source, from sourceFrom on, from target, which is at
' least as much
function __BigSubtractAt( target as UInt64[] mutable, source as UInt64[], sourceFrom as Int64, count as Int64 )
	var borrow = 0u
	var i = 0
	while i < count or borrow <> 0u
		var other = 0u
		if i < count then
			other = source[sourceFrom + i]
		endif
		var limb = target[i]
		var difference = limb.sub_wrapped( other )
		target[i] = difference.sub_wrapped( borrow )
		if limb < other or difference < borrow then
			borrow = 1u
		else
			borrow = 0u
		endif
		i += 1
	wend
endfunction

' The product of two ranges, neither of them empty, into the zeros of result at
' at.  The longer one is cut into pieces the size of the shorter one, as
' Karatsuba needs two of the same size
function __BigMultiplyInto( result as UInt64[] mutable, at as Int64, lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	if lhsCount > rhsCount then
		__BigMultiplyInto( result, at, rhs, rhsFrom, rhsCount, lhs, lhsFrom, lhsCount )
		return
	endif
	if lhsCount < __BigKaratsubaFrom then
		__BigMultiplyBasic( result, at, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
		return
	endif
	var done = 0
	while done < rhsCount
		var size = std.math.min( lhsCount, rhsCount - done )
		var piece = UInt64[lhsCount + size]
		if size = lhsCount then
			__BigKaratsuba( piece, 0, lhs, lhsFrom, rhs, rhsFrom + done, size )
		else
			__BigMultiplyInto( piece, 0, lhs, lhsFrom, lhsCount, rhs, rhsFrom + done, size )
		endif
		__BigAddAt( result, at + done, piece, 0, piece.size( ) )
		done += size
	wend
endfunction

function __BigMultiply( lhs as UInt64[], rhs as UInt64[] ) as UInt64[]
	if lhs.size( ) = 0 or rhs.size( ) = 0 then
		var nothing as UInt64[]
		return nothing
	endif
	var result = UInt64[lhs.size( ) + rhs.size( )]
	__BigMultiplyInto( result, 0, lhs, 0, lhs.size( ), rhs, 0, rhs.size( ) )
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

		' To the power of exponent, which is not negative.  0 ** 0 is 1
		function pow( exponent as Int64 ) as std.BigInt
			Pre( exponent >= 0, "negative exponent" )
			var result = std.BigInt( 1 )
			var power = __Copy( )
			var remaining = exponent
			while remaining > 0
				if ( remaining & 1 ) = 1 then
					result = result.__Multiply( power )
				endif
				remaining = remaining >> 1
				if remaining > 0 then
					power = power.__Multiply( power )
				endif
			wend
			return result
		endfunction

		' The same, or nothing when exponent is negative
		function try_pow( exponent as Int64 ) as Optional( of std.BigInt )
			if exponent < 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( pow( exponent ) )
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

		function __Multiply( other as std.BigInt ) as std.BigInt
			var result as std.BigInt
			result.magnitude = __BigMultiply( magnitude, other.magnitude )
			result.negative = negative <> other.negative and result.magnitude.size( ) > 0
			return result
		endfunction

		private function __Copy( ) as std.BigInt
			var result as std.BigInt
			result.magnitude = magnitude
			result.negative = negative
			return result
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

operator *( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Multiply( rhs )
endoperator

operator *( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Multiply( std.BigInt( rhs ) )
endoperator

operator *( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Multiply( rhs )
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
