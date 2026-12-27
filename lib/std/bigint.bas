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
	readonly var size = std.math.max( lhs.size( ), rhs.size( ) )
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
		readonly var difference = lhs[at].sub_wrapped( other )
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
		readonly var factor = lhs[lhsFrom + i] as UInt128
		var carry = 0u
		for j = 0 to rhsCount
			' At most ( 2 ** 64 - 1 ) ** 2 + 2 * ( 2 ** 64 - 1 ), which just fits
			readonly var sum = factor * ( rhs[rhsFrom + j] as UInt128 ) + ( result[at + i + j] as UInt128 ) + ( carry as UInt128 )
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
	readonly var low = count / 2
	readonly var high = count - low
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
		readonly var limb = target[i]
		readonly var difference = limb.sub_wrapped( other )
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
		readonly var size = std.math.min( lhsCount, rhsCount - done )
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
		return UInt64[0]
	endif
	var result = UInt64[lhs.size( ) + rhs.size( )]
	__BigMultiplyInto( result, 0, lhs, 0, lhs.size( ), rhs, 0, rhs.size( ) )
	__BigTrim( result )
	return result
endfunction

' limbs * factor + addend, in place
function __BigMultiplyAdd( limbs as UInt64[] mutable, factor as UInt64, addend as UInt64 )
	var carry = addend
	for i = 0 to limbs.size( )
		readonly var sum = ( limbs[i] as UInt128 ) * ( factor as UInt128 ) + ( carry as UInt128 )
		limbs[i] = UInt64.from_wrapped( sum )
		carry = UInt64.from_wrapped( sum >> 64 )
	next
	if carry <> 0u then
		limbs.append( carry )
	endif
endfunction

' A quotient and remainder of one limb each
class __BigLimbDivision
	readonly var quotient = 0u
	readonly var remainder = 0u

	function __BigLimbDivision( quotient as UInt64, remainder as UInt64 )
		self.quotient = quotient
		self.remainder = remainder
	endfunction
endclass

' Dividing 128 bits by 64 is slow, so a divisor whose highest bit is 1 is
' divided by once, to get its reciprocal, and after that dividing by it is
' multiplying.  This is Moller and Granlund's "Improved division by invariant
' integers"
function __BigReciprocal( divisor as UInt64 ) as UInt64
	return UInt64.from_wrapped( UInt128.Max / ( divisor as UInt128 ) )
endfunction

' ( high * 2 ** 64 + low ) divided by divisor, whose highest bit is 1 and which
' is more than high
function __BigDivideLimb( high as UInt64, low as UInt64, divisor as UInt64, reciprocal as UInt64 ) as __BigLimbDivision
	readonly var estimate = ( ( reciprocal as UInt128 ) * ( high as UInt128 ) ).add_wrapped( ( ( high as UInt128 ) << 64 ) | ( low as UInt128 ) )
	var quotient = UInt64.from_wrapped( estimate >> 64 ).add_wrapped( 1u )
	var remainder = low.sub_wrapped( quotient.mul_wrapped( divisor ) )
	if remainder > UInt64.from_wrapped( estimate ) then
		quotient = quotient.sub_wrapped( 1u )
		remainder = remainder.add_wrapped( divisor )
	endif
	if remainder >= divisor then
		quotient = quotient.add_wrapped( 1u )
		remainder = remainder.sub_wrapped( divisor )
	endif
	return __BigLimbDivision( quotient, remainder )
endfunction

' The bits of the limb below that move into a limb shifted left by shift, which
' is from 0 to 63
function __BigBitsFromBelow( below as UInt64, shift as Int64 ) as UInt64
	return ( below >> 1 ) >> ( 63 - shift )
endfunction

' Divides limbs by one limb, which is not zero, in place.  Gives the remainder
function __BigDivideInPlace( limbs as UInt64[] mutable, divisor as UInt64 ) as UInt64
	readonly var shift = divisor.count_leading_zeros( ) as Int64
	readonly var normal = divisor << shift
	readonly var reciprocal = __BigReciprocal( normal )
	readonly var size = limbs.size( )
	var remainder = 0u
	if size > 0 then
		remainder = __BigBitsFromBelow( limbs[size - 1], shift )
	endif
	var at = size - 1
	while at >= 0
		var low = limbs[at] << shift
		if at > 0 then
			low = low | __BigBitsFromBelow( limbs[at - 1], shift )
		endif
		readonly var division = __BigDivideLimb( remainder, low, normal, reciprocal )
		limbs[at] = division.quotient
		remainder = division.remainder
		at -= 1
	wend
	__BigTrim( limbs )
	return remainder >> shift
endfunction

' Long division by two or more limbs, Knuth's Algorithm D.  dividend has at
' least as many limbs as divisor.  Both are shifted until the highest bit of the
' divisor is 1, which makes a quotient limb estimated from the highest limbs at
' most 2 too large
function __BigDivideLong( quotient as UInt64[] mutable, remainder as UInt64[] mutable, dividend as UInt64[], divisor as UInt64[] )
	readonly var count = divisor.size( )
	readonly var size = dividend.size( )
	readonly var shift = divisor[count - 1].count_leading_zeros( ) as Int64

	var d = UInt64[count]
	for i = 0 to count
		d[i] = divisor[i] << shift
		if i > 0 then
			d[i] = d[i] | __BigBitsFromBelow( divisor[i - 1], shift )
		endif
	next
	' What is left of the dividend, with room for the bits shifted out of it
	var rest = UInt64[size + 1]
	for i = 0 to size
		rest[i] = dividend[i] << shift
		if i > 0 then
			rest[i] = rest[i] | __BigBitsFromBelow( dividend[i - 1], shift )
		endif
	next
	rest[size] = __BigBitsFromBelow( dividend[size - 1], shift )

	readonly var first = d[count - 1]
	readonly var second = d[count - 2]
	readonly var reciprocal = __BigReciprocal( first )
	quotient.resize( size - count + 1 )
	var at = size - count
	while at >= 0
		readonly var high = rest[at + count]
		readonly var middle = rest[at + count - 1]
		var estimate = UInt64.Max
		var left = 0 as UInt128
		' high is at most first, and when they are equal the quotient does not fit
		if high < first then
			readonly var division = __BigDivideLimb( high, middle, first, reciprocal )
			estimate = division.quotient
			left = division.remainder as UInt128
		else
			left = ( middle as UInt128 ) + ( first as UInt128 )
		endif
		' With the next limb of each, the estimate is at most 1 too large
		while left <= ( UInt64.Max as UInt128 ) and ( estimate as UInt128 ) * ( second as UInt128 ) > ( ( left << 64 ) | ( rest[at + count - 2] as UInt128 ) )
			estimate -= 1u
			left += first as UInt128
		wend

		var borrow = 0u
		for i = 0 to count
			readonly var product = ( estimate as UInt128 ) * ( d[i] as UInt128 ) + ( borrow as UInt128 )
			readonly var low = UInt64.from_wrapped( product )
			borrow = UInt64.from_wrapped( product >> 64 )
			if rest[at + i] < low then
				borrow += 1u
			endif
			rest[at + i] = rest[at + i].sub_wrapped( low )
		next
		readonly var negative = high < borrow
		rest[at + count] = high.sub_wrapped( borrow )
		if negative then
			' It was still 1 too large, which is rare: add one divisor back
			estimate -= 1u
			var carry = 0u
			for i = 0 to count
				readonly var sum = ( rest[at + i] as UInt128 ) + ( d[i] as UInt128 ) + ( carry as UInt128 )
				rest[at + i] = UInt64.from_wrapped( sum )
				carry = UInt64.from_wrapped( sum >> 64 )
			next
			rest[at + count] = rest[at + count].add_wrapped( carry )
		endif
		quotient[at] = estimate
		at -= 1
	wend
	__BigTrim( quotient )

	remainder.resize( count )
	for i = 0 to count
		readonly var above = rest[i + 1]
		remainder[i] = ( rest[i] >> shift ) | ( ( above << 1 ) << ( 63 - shift ) )
	next
	__BigTrim( remainder )
endfunction

' The quotient, rounded toward zero, and remainder of dividend by divisor, which
' is not zero
function __BigDivide( quotient as UInt64[] mutable, remainder as UInt64[] mutable, dividend as UInt64[], divisor as UInt64[] )
	if __BigCompare( dividend, divisor ) < 0 then
		remainder = dividend
	elseif divisor.size( ) = 1 then
		quotient = dividend
		readonly var rest = __BigDivideInPlace( quotient, divisor[0] )
		if rest <> 0u then
			remainder.append( rest )
		endif
	else
		__BigDivideLong( quotient, remainder, dividend, divisor )
	endif
endfunction

' The bit operations are of numbers as two's complement, a negative one having
' ones without end above its highest limb

' The size lowest limbs of a number in two's complement
function __BigToBits( magnitude as UInt64[], negative as Boolean, size as Int64 ) as UInt64[]
	var bits = UInt64[size]
	' -magnitude is !( magnitude - 1 )
	var borrow = 0u
	if negative then
		borrow = 1u
	endif
	for i = 0 to size
		var limb = 0u
		if i < magnitude.size( ) then
			limb = magnitude[i]
		endif
		if negative then
			bits[i] = !( limb.sub_wrapped( borrow ) )
			if limb >= borrow then
				borrow = 0u
			endif
		else
			bits[i] = limb
		endif
	next
	return bits
endfunction

' Turns the two's complement of a negative number into its magnitude, in place
function __BigNegateBits( bits as UInt64[] mutable )
	var carry = 1u
	for i = 0 to bits.size( )
		readonly var limb = !( bits[i] )
		bits[i] = limb.add_wrapped( carry )
		if bits[i] >= limb then
			carry = 0u
		endif
	next
endfunction

function __BigShiftLeft( magnitude as UInt64[], count as Int64 ) as UInt64[]
	if magnitude.size( ) = 0 then
		return UInt64[0]
	endif
	readonly var limbs = count >> 6
	readonly var bits = count & 63
	var result = UInt64[magnitude.size( ) + limbs + 1]
	for i = 0 to magnitude.size( )
		result[i + limbs] = result[i + limbs] | ( magnitude[i] << bits )
		result[i + limbs + 1] = __BigBitsFromBelow( magnitude[i], bits )
	next
	__BigTrim( result )
	return result
endfunction

' Rounds toward zero.  lost is set when a 1 bit was shifted out
function __BigShiftRight( magnitude as UInt64[], count as Int64, lost as Boolean mutable ) as UInt64[]
	readonly var limbs = std.math.min( count >> 6, magnitude.size( ) )
	readonly var bits = count & 63
	lost = false
	for i = 0 to limbs
		if magnitude[i] <> 0u then
			lost = true
		endif
	next
	readonly var size = magnitude.size( ) - limbs
	var result = UInt64[size]
	for i = 0 to size
		result[i] = magnitude[i + limbs] >> bits
		if i + 1 < size then
			result[i] = result[i] | ( ( magnitude[i + limbs + 1] << 1 ) << ( 63 - bits ) )
		endif
	next
	if size > 0 and ( magnitude[limbs] & ( ( 1u << bits ) - 1u ) ) <> 0u then
		lost = true
	endif
	__BigTrim( result )
	return result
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
				readonly var wide = value as Int128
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

		' Division that rounds so that the remainder is not negative.  Dividing by
		' zero is a precondition violation
		function div_euclid( other as std.BigInt ) as std.BigInt
			Pre( other.signum( ) <> 0, "division by zero" )
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			if remainder.negative then
				if other.negative then
					return quotient.__Add( std.BigInt( 1 ) )
				endif
				return quotient.__Subtract( std.BigInt( 1 ) )
			endif
			return quotient
		endfunction

		function rem_euclid( other as std.BigInt ) as std.BigInt
			Pre( other.signum( ) <> 0, "division by zero" )
			readonly var remainder = __Remainder( other )
			if remainder.negative then
				if other.negative then
					return remainder.__Subtract( other )
				endif
				return remainder.__Add( other )
			endif
			return remainder
		endfunction

		' Nothing when other is zero
		function try_div( other as std.BigInt ) as Optional( of std.BigInt )
			if other.magnitude.size( ) = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( __Divide( other ) )
		endfunction

		' Nothing when other is zero
		function try_rem( other as std.BigInt ) as Optional( of std.BigInt )
			if other.magnitude.size( ) = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( __Remainder( other ) )
		endfunction

		' Nothing when other is zero
		function try_div_euclid( other as std.BigInt ) as Optional( of std.BigInt )
			if other.magnitude.size( ) = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( div_euclid( other ) )
		endfunction

		' Nothing when other is zero
		function try_rem_euclid( other as std.BigInt ) as Optional( of std.BigInt )
			if other.magnitude.size( ) = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( rem_euclid( other ) )
		endfunction

		function div_euclid( of T )( other as T ) as std.BigInt where __IsBigSource( T )
			return div_euclid( std.BigInt( other ) )
		endfunction

		function rem_euclid( of T )( other as T ) as std.BigInt where __IsBigSource( T )
			return rem_euclid( std.BigInt( other ) )
		endfunction

		function try_div( of T )( other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_div( std.BigInt( other ) )
		endfunction

		function try_rem( of T )( other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_rem( std.BigInt( other ) )
		endfunction

		function try_div_euclid( of T )( other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_div_euclid( std.BigInt( other ) )
		endfunction

		function try_rem_euclid( of T )( other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_rem_euclid( std.BigInt( other ) )
		endfunction

		' How many bits are 1.  A negative number has them without end, so it is a
		' precondition violation
		function count_ones( ) as Int64
			Pre( not negative, "a negative BigInt has 1 bits without end" )
			var total = 0
			for i = 0 to magnitude.size( )
				total += magnitude[i].count_ones( ) as Int64
			next
			return total
		endfunction

		' How many bits are 0 below the lowest 1.  Zero has no 1, so it is a
		' precondition violation
		function count_trailing_zeros( ) as Int64
			Pre( magnitude.size( ) > 0, "zero has 0 bits without end" )
			var at = 0
			while magnitude[at] = 0u
				at += 1
			wend
			return at * 64 + magnitude[at].count_trailing_zeros( ) as Int64
		endfunction

		function __ShiftLeft( count as Int64 ) as std.BigInt
			Pre( count >= 0, "negative shift count" )
			var result as std.BigInt
			result.magnitude = __BigShiftLeft( magnitude, count )
			result.negative = negative
			return result
		endfunction

		' Rounds down, as for the other integers
		function __ShiftRight( count as Int64 ) as std.BigInt
			Pre( count >= 0, "negative shift count" )
			var lost = false
			var result as std.BigInt
			result.magnitude = __BigShiftRight( magnitude, count, lost )
			if negative then
				if lost then
					var one = UInt64[1]
					one[0] = 1u
					result.magnitude = __BigAdd( result.magnitude, one )
				endif
				result.negative = true
			endif
			return result
		endfunction

		function __And( other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( magnitude.size( ), other.magnitude.size( ) ) + 1
			var bits = __BigToBits( magnitude, negative, size )
			readonly var more = __BigToBits( other.magnitude, other.negative, size )
			for i = 0 to size
				bits[i] = bits[i] & more[i]
			next
			return __FromBits( bits )
		endfunction

		function __Or( other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( magnitude.size( ), other.magnitude.size( ) ) + 1
			var bits = __BigToBits( magnitude, negative, size )
			readonly var more = __BigToBits( other.magnitude, other.negative, size )
			for i = 0 to size
				bits[i] = bits[i] | more[i]
			next
			return __FromBits( bits )
		endfunction

		function __Xor( other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( magnitude.size( ), other.magnitude.size( ) ) + 1
			var bits = __BigToBits( magnitude, negative, size )
			readonly var more = __BigToBits( other.magnitude, other.negative, size )
			for i = 0 to size
				bits[i] = bits[i] ^ more[i]
			next
			return __FromBits( bits )
		endfunction

		' ( self ** exponent ) rem_euclid modulus, without making the whole power.
		' exponent cannot be negative, and modulus has to be more than zero
		function pow_mod( exponent as std.BigInt, modulus as std.BigInt ) as std.BigInt
			Pre( not exponent.negative, "negative exponent" )
			Pre( modulus.is_positive( ), "the modulus must be more than zero" )
			' 0 when modulus is 1
			var result = std.BigInt( 1 ).__Remainder( modulus )
			readonly var base = rem_euclid( modulus )
			' From the highest bit of the exponent down
			var limb = exponent.magnitude.size( ) - 1
			while limb >= 0
				var bit = 63
				while bit >= 0
					result = result.__Multiply( result ).__Remainder( modulus )
					if ( ( exponent.magnitude[limb] >> bit ) & 1u ) <> 0u then
						result = result.__Multiply( base ).__Remainder( modulus )
					endif
					bit -= 1
				wend
				limb -= 1
			wend
			return result
		endfunction

		function pow_mod( of E, M )( exponent as E, modulus as M ) as std.BigInt where __IsBigSource( E ) and __IsBigSource( M )
			return pow_mod( std.BigInt( exponent ), std.BigInt( modulus ) )
		endfunction

		function pow_mod( of E )( exponent as E, modulus as std.BigInt ) as std.BigInt where __IsBigSource( E )
			return pow_mod( std.BigInt( exponent ), modulus )
		endfunction

		function pow_mod( of M )( exponent as std.BigInt, modulus as M ) as std.BigInt where __IsBigSource( M )
			return pow_mod( exponent, std.BigInt( modulus ) )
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

		function __Divide( other as std.BigInt ) as std.BigInt
			Pre( other.magnitude.size( ) > 0, "division by zero" )
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			return quotient
		endfunction

		function __Remainder( other as std.BigInt ) as std.BigInt
			Pre( other.magnitude.size( ) > 0, "division by zero" )
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			return remainder
		endfunction

		' Rounds toward zero, so the remainder has the sign of this number
		private function __DivideInto( other as std.BigInt, quotient as std.BigInt mutable, remainder as std.BigInt mutable )
			__BigDivide( quotient.magnitude, remainder.magnitude, magnitude, other.magnitude )
			quotient.negative = negative <> other.negative and quotient.magnitude.size( ) > 0
			remainder.negative = negative and remainder.magnitude.size( ) > 0
		endfunction

		private function __FromBits( bits as UInt64[] mutable ) as std.BigInt
			var result as std.BigInt
			result.negative = ( bits[bits.size( ) - 1] >> 63 ) <> 0u
			if result.negative then
				__BigNegateBits( bits )
			endif
			__BigTrim( bits )
			result.magnitude = bits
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

		' Reads a number in base 10, with a - when it is negative, that starts at
		' units[start], as std.numeric.from_chars does.  One with more than
		' max_digits digits is out_of_range, as reading takes time that grows with
		' the square of them.  self is only changed when the number is parsed
		function from_chars( units, start as Int64 = 0, max_digits as Int64 = 100000 ) as std.numeric.ParseResult
			Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
			var first = start
			var minus = false
			if first < units.size( ) then
				if ( units[first] as UInt8 ) = ( 45 as UInt8 ) then
					minus = true
					first += 1
				endif
			endif
			var last = first
			while last < units.size( )
				readonly var unit = units[last] as UInt8
				if unit < ( 48 as UInt8 ) or unit > ( 57 as UInt8 ) then
					break
				endif
				last += 1
			wend
			if last = first then
				return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
			endif
			if last - first > max_digits then
				return std.numeric.ParseResult( last - start, std.numeric.ParseResult.out_of_range )
			endif
			' 19 digits at a time, as many as always fit in a UInt64
			var result as UInt64[]
			var at = first
			while at < last
				var part = 0u
				var scale = 1u
				readonly var end_of_part = std.math.min( at + 19, last )
				while at < end_of_part
					part = part * 10u + ( ( units[at] as UInt8 ) - ( 48 as UInt8 ) ) as UInt64
					scale = scale * 10u
					at += 1
				wend
				__BigMultiplyAdd( result, scale, part )
			wend
			magnitude = result
			negative = minus and magnitude.size( ) > 0
			return std.numeric.ParseResult( last - start, std.numeric.ParseResult.parsed )
		endfunction

		' Writes the number into units, from start on, as std.numeric.to_chars does
		function to_chars( units mutable, start as Int64 = 0 ) as std.numeric.FormatResult
			Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
			alias Unit = std.refl.elementtype( std.refl.typeof( units ) )
			readonly var text = ( self as String ).code_units( )
			if text.size( ) > units.size( ) - start then
				return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
			endif
			for i = 0 to text.size( )
				units[start + i] = ( text[i] as UInt8 ) as Unit
			next
			return std.numeric.FormatResult( text.size( ), std.numeric.FormatResult.written )
		endfunction

		' Equal numbers have equal hashes, so a BigInt can be a key
		function hash( ) as UInt64
			return std.hash( std.hash( magnitude ), negative )
		endfunction

		' The number as a T, or nothing when a T cannot hold it
		function try_to( T as Type const ) as Optional( of T ) where __IsBigSource( T )
			if not __Fits( T ) then
				return Optional( of T )( )
			endif
			return std.some( __Value( T ) )
		endfunction

		private function __Low( ) as UInt128
			var low = 0 as UInt128
			if magnitude.size( ) > 1 then
				low = ( magnitude[1] as UInt128 ) << 64
			endif
			if magnitude.size( ) > 0 then
				low = low | ( magnitude[0] as UInt128 )
			endif
			return low
		endfunction

		private function __Fits( T as Type const ) as Boolean
			if magnitude.size( ) > 2 then
				return false
			endif
			if negative then
				if T.Min < ( 0 as T ) then
					' The magnitude of the lowest value, which has no positive T
					return __Low( ) <= ( -( ( T.Min as Int128 ) + ( 1 as Int128 ) ) ) as UInt128 + ( 1 as UInt128 )
				endif
				return false
			endif
			return __Low( ) <= T.Max as UInt128
		endfunction

		' The number as a T that holds it
		private function __Value( T as Type const ) as T
			if negative then
				return ( -( ( __Low( ) - ( 1 as UInt128 ) ) as Int128 ) - ( 1 as Int128 ) ) as T
			endif
			return __Low( ) as T
		endfunction

		' A number that the type cannot hold is a precondition violation
		operator as Int8
			Pre( __Fits( Int8 ), "the BigInt does not fit in an Int8" )
			return __Value( Int8 )
		endoperator

		operator as Int16
			Pre( __Fits( Int16 ), "the BigInt does not fit in an Int16" )
			return __Value( Int16 )
		endoperator

		operator as Int32
			Pre( __Fits( Int32 ), "the BigInt does not fit in an Int32" )
			return __Value( Int32 )
		endoperator

		operator as Int64
			Pre( __Fits( Int64 ), "the BigInt does not fit in an Int64" )
			return __Value( Int64 )
		endoperator

		operator as Int128
			Pre( __Fits( Int128 ), "the BigInt does not fit in an Int128" )
			return __Value( Int128 )
		endoperator

		operator as UInt8
			Pre( __Fits( UInt8 ), "the BigInt does not fit in a UInt8" )
			return __Value( UInt8 )
		endoperator

		operator as UInt16
			Pre( __Fits( UInt16 ), "the BigInt does not fit in a UInt16" )
			return __Value( UInt16 )
		endoperator

		operator as UInt32
			Pre( __Fits( UInt32 ), "the BigInt does not fit in a UInt32" )
			return __Value( UInt32 )
		endoperator

		operator as UInt64
			Pre( __Fits( UInt64 ), "the BigInt does not fit in a UInt64" )
			return __Value( UInt64 )
		endoperator

		operator as UInt128
			Pre( __Fits( UInt128 ), "the BigInt does not fit in a UInt128" )
			return __Value( UInt128 )
		endoperator

		operator as String
			if magnitude.size( ) = 0 then
				return "0"
			endif
			' A limb has at most 20 digits, and there may be a -
			var units = Char8[magnitude.size( ) * 20 + 1]
			var at = units.size( )
			var rest = magnitude
			while rest.size( ) > 0
				' 19 digits at a time, all of them unless these are the first
				var part = __BigDivideInPlace( rest, 10000000000000000000u )
				var digits = 0
				repeat
					at -= 1
					units[at] = ( part % 10u + 48u ) as Char8
					part = part / 10u
					digits += 1
				until part = 0u and ( digits = 19 or rest.size( ) = 0 )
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

operator /( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Divide( rhs )
endoperator

operator /( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Divide( std.BigInt( rhs ) )
endoperator

operator /( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Divide( rhs )
endoperator

operator %( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Remainder( rhs )
endoperator

operator %( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Remainder( std.BigInt( rhs ) )
endoperator

operator %( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Remainder( rhs )
endoperator

operator <<( lhs as std.BigInt, count as Int64 ) as std.BigInt
	return lhs.__ShiftLeft( count )
endoperator

operator >>( lhs as std.BigInt, count as Int64 ) as std.BigInt
	return lhs.__ShiftRight( count )
endoperator

' The same as -value - 1
operator !( value as std.BigInt ) as std.BigInt
	return value.__Negated( ).__Subtract( std.BigInt( 1 ) )
endoperator

operator &( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__And( rhs )
endoperator

operator &( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__And( std.BigInt( rhs ) )
endoperator

operator &( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__And( rhs )
endoperator

operator |( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Or( rhs )
endoperator

operator |( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Or( std.BigInt( rhs ) )
endoperator

operator |( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Or( rhs )
endoperator

operator ^( lhs as std.BigInt, rhs as std.BigInt ) as std.BigInt
	return lhs.__Xor( rhs )
endoperator

operator ^( of T )( lhs as std.BigInt, rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Xor( std.BigInt( rhs ) )
endoperator

operator ^( of T )( lhs as T, rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Xor( rhs )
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

namespace std.math
	function min( a as std.BigInt, b as std.BigInt ) as std.BigInt
		if b < a then
			return b
		endif
		return a
	endfunction

	function max( a as std.BigInt, b as std.BigInt ) as std.BigInt
		if a < b then
			return b
		endif
		return a
	endfunction

	function abs( value as std.BigInt ) as std.BigInt
		return value.abs( )
	endfunction

	' The largest number that divides both, which is not negative.  It is 0 when
	' both are
	function gcd( a as std.BigInt, b as std.BigInt ) as std.BigInt
		var larger = a.abs( )
		var smaller = b.abs( )
		while smaller <> 0
			readonly var rest = larger % smaller
			larger = smaller
			smaller = rest
		wend
		return larger
	endfunction

	' The smallest number that both divide, which is not negative
	function lcm( a as std.BigInt, b as std.BigInt ) as std.BigInt
		if a = 0 or b = 0 then
			return std.BigInt( )
		endif
		return ( a / std.math.gcd( a, b ) * b ).abs( )
	endfunction
endnamespace
