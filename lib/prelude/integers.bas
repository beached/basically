' ----------------------------------------------------------------------------
' Integers
' ----------------------------------------------------------------------------

' The member functions of floating point numbers and vectors of them:
' x.algebraic_add( y ) is a call of __float_algebraic_add( x, y ), and so on.
' Unlike + - * and /, what they give can be regrouped and fused with others
declare function __float_algebraic_add intrinsic "algebraic_add" ( lhs, rhs )
declare function __float_algebraic_subtract intrinsic "algebraic_subtract" ( lhs, rhs )
declare function __float_algebraic_multiply intrinsic "algebraic_multiply" ( lhs, rhs )
declare function __float_algebraic_divide intrinsic "algebraic_divide" ( lhs, rhs )

' The member functions of integers: n.add_wrapped( m ) is a call of
' __integer_add_wrapped( n, m ), and so on.  What they do when the result does
' not fit is in their name, however the program is compiled.  Dividing by zero is
' a precondition violation, other than for try_div and try_rem
declare function __integer_add_checked intrinsic "add_checked" ( lhs, rhs )
declare function __integer_add_wrapped intrinsic "add_wrapped" ( lhs, rhs )
declare function __integer_add_saturated intrinsic "add_saturated" ( lhs, rhs )
declare function __integer_sub_checked intrinsic "sub_checked" ( lhs, rhs )
declare function __integer_sub_wrapped intrinsic "sub_wrapped" ( lhs, rhs )
declare function __integer_sub_saturated intrinsic "sub_saturated" ( lhs, rhs )
declare function __integer_mul_checked intrinsic "mul_checked" ( lhs, rhs )
declare function __integer_mul_wrapped intrinsic "mul_wrapped" ( lhs, rhs )
declare function __integer_mul_saturated intrinsic "mul_saturated" ( lhs, rhs )
declare function __integer_div_checked intrinsic "div_checked" ( lhs, rhs )
declare function __integer_div_wrapped intrinsic "div_wrapped" ( lhs, rhs )
declare function __integer_div_saturated intrinsic "div_saturated" ( lhs, rhs )
declare function __integer_rem_checked intrinsic "rem_checked" ( lhs, rhs )
declare function __integer_rem_wrapped intrinsic "rem_wrapped" ( lhs, rhs )
declare function __integer_rem_saturated intrinsic "rem_saturated" ( lhs, rhs )

function __integer_negate_checked( readonly value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_checked( value )
endfunction

function __integer_negate_wrapped( readonly value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_wrapped( value )
endfunction

function __integer_negate_saturated( readonly value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_saturated( value )
endfunction

namespace std
	' The result of an operation, wrapped, and whether it did not fit
	class Overflowing( of T )
		var value as T
		var overflowed = false

		function Overflowing( readonly result as T, did_overflow as Boolean )
			value = result
			overflowed = did_overflow
		endfunction
	endclass

	' A sum, wrapped, and the 1 to add to the limb above
	class Carrying( of T )
		var value as T
		var carry = false

		function Carrying( readonly result as T, carried as Boolean )
			value = result
			carry = carried
		endfunction
	endclass

	' A difference, wrapped, and the 1 to take from the limb above
	class Borrowing( of T )
		var value as T
		var borrow = false

		function Borrowing( readonly result as T, borrowed as Boolean )
			value = result
			borrow = borrowed
		endfunction
	endclass

	' The low half of a product, and the high half, which is to be carried into
	' the limb above
	class Multiplying( of T )
		var value as T
		var carry as T

		function Multiplying( readonly low as T, readonly high as T )
			value = low
			carry = high
		endfunction
	endclass
endnamespace

function __integer_add_overflowing( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.add_wrapped( rhs ), std.add_overflows( lhs, rhs ) )
endfunction

' The limbs of numbers too long for one integer are added, subtracted and
' multiplied with these.  a.add_carrying( b, carry ) is a + b + carry
function __integer_add_carrying( readonly lhs, readonly rhs, carry as Boolean )
	alias Kind = std.refl.typeof( lhs )
	if std.refl.sizeof( Kind ) <= 8 then
		' The carry is what the sum has above the width, which the CPU adds with
		' its carry flag
		var sum = ( lhs as UInt128 ) + ( rhs as UInt128 )
		if carry then
			sum += UInt128( 1 )
		endif
		return std.Carrying( of Kind )( Kind.from_wrapped( sum ), ( sum >> std.refl.bits( Kind ) ) <> 0 )
	else
		readonly var sum = lhs.add_wrapped( rhs )
		var one = Kind( 0 )
		if carry then
			one = Kind( 1 )
		endif
		return std.Carrying( of Kind )( sum.add_wrapped( one ), std.add_overflows( lhs, rhs ) or std.add_overflows( sum, one ) )
	endif
endfunction

' a - b - borrow
function __integer_sub_borrowing( readonly lhs, readonly rhs, borrow as Boolean )
	alias Kind = std.refl.typeof( lhs )
	if std.refl.sizeof( Kind ) <= 8 then
		var difference = ( lhs as UInt128 ).sub_wrapped( rhs as UInt128 )
		if borrow then
			difference = difference.sub_wrapped( UInt128( 1 ) )
		endif
		return std.Borrowing( of Kind )( Kind.from_wrapped( difference ), ( difference >> std.refl.bits( Kind ) ) <> 0 )
	else
		readonly var difference = lhs.sub_wrapped( rhs )
		var one = Kind( 0 )
		if borrow then
			one = Kind( 1 )
		endif
		return std.Borrowing( of Kind )( difference.sub_wrapped( one ), std.sub_overflows( lhs, rhs ) or std.sub_overflows( difference, one ) )
	endif
endfunction

' a * b + addend + carry, which twice the width of a always holds
function __integer_mul_carrying( readonly lhs, readonly rhs, readonly addend, readonly carry )
	alias Kind = std.refl.typeof( lhs )
	readonly var sum = ( lhs as UInt128 ) * ( rhs as UInt128 ) + ( addend as UInt128 ) + ( carry as UInt128 )
	return std.Multiplying( of Kind )( Kind.from_wrapped( sum ), Kind.from_wrapped( sum >> std.refl.bits( Kind ) ) )
endfunction

function __integer_sub_overflowing( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.sub_wrapped( rhs ), std.sub_overflows( lhs, rhs ) )
endfunction

function __integer_mul_overflowing( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.mul_wrapped( rhs ), std.mul_overflows( lhs, rhs ) )
endfunction

function __integer_div_overflowing( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.div_wrapped( rhs ), std.div_overflows( lhs, rhs ) )
endfunction

function __integer_rem_overflowing( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.rem_wrapped( rhs ), std.div_overflows( lhs, rhs ) )
endfunction

function __integer_negate_overflowing( value )
	alias Kind = std.refl.typeof( value )
	return std.Overflowing( of Kind )( value.negate_wrapped( ), value = Kind.Min )
endfunction

function __integer_try_add( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if std.add_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.add_wrapped( rhs ) )
endfunction

function __integer_try_sub( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if std.sub_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.sub_wrapped( rhs ) )
endfunction

function __integer_try_mul( readonly lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if std.mul_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.mul_wrapped( rhs ) )
endfunction

function __integer_try_div( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or std.div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.div_wrapped( rhs ) )
endfunction

function __integer_try_rem( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or std.div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.rem_wrapped( rhs ) )
endfunction

function __integer_try_negate( value )
	alias Kind = std.refl.typeof( value )
	if value = Kind.Min then
		return Optional( of Kind )( )
	endif
	return std.some( value.negate_wrapped( ) )
endfunction

' Whether a comparison is true, of numbers, or for any lane of vectors
function __AnyLane( readonly test ) as Boolean
	if test is Boolean then
		return test
	else
		return std.simd.any( test )
	endif
endfunction

' Euclidean division: the remainder is never negative, and the quotient is what
' leaves it
function __integer_div_euclid( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs / rhs
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid( readonly lhs, readonly rhs )
	var rest = lhs % rhs
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_checked( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_checked( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_checked( lhs, readonly rhs )
	var rest = lhs.rem_checked( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_wrapped( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_wrapped( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_wrapped( lhs, readonly rhs )
	var rest = lhs.rem_wrapped( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_saturated( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_saturated( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_saturated( lhs, readonly rhs )
	var rest = lhs.rem_saturated( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_overflowing( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.div_euclid_wrapped( rhs ), std.div_overflows( lhs, rhs ) )
endfunction

function __integer_try_div_euclid( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or std.div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.div_euclid_wrapped( rhs ) )
endfunction

function __integer_rem_euclid_overflowing( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.rem_euclid_wrapped( rhs ), std.div_overflows( lhs, rhs ) )
endfunction

function __integer_try_rem_euclid( lhs, readonly rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or std.div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.rem_euclid_wrapped( rhs ) )
endfunction

' Powers, by squaring.  A square is only made when it is used, so one that does
' not fit means that the result does not either.  A negative exponent is a
' precondition violation
function __integer_pow( readonly base, exponent as Int64 )
	pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	loop
		if ( remaining & 1 ) = 1 then
			result = result * power
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return result
		endif
		power = power * power
	endloop
endfunction

function __integer_pow_checked( readonly base, exponent as Int64 )
	pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	loop
		if ( remaining & 1 ) = 1 then
			result = result.mul_checked( power )
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return result
		endif
		power = power.mul_checked( power )
	endloop
endfunction

function __integer_pow_wrapped( readonly base, exponent as Int64 )
	pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	loop
		if ( remaining & 1 ) = 1 then
			result = result.mul_wrapped( power )
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return result
		endif
		power = power.mul_wrapped( power )
	endloop
endfunction

function __integer_pow_saturated( readonly base, exponent as Int64 )
	pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	loop
		if ( remaining & 1 ) = 1 then
			result = result.mul_saturated( power )
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return result
		endif
		power = power.mul_saturated( power )
	endloop
endfunction

function __integer_pow_overflowing( readonly base, exponent as Int64 )
	pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	var overflowed = false
	loop
		if ( remaining & 1 ) = 1 then
			overflowed = overflowed or std.mul_overflows( result, power )
			result = result.mul_wrapped( power )
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return std.Overflowing( of Kind )( result, overflowed )
		endif
		overflowed = overflowed or std.mul_overflows( power, power )
		power = power.mul_wrapped( power )
	endloop
endfunction

function __integer_try_pow( base, exponent as Int64 )
	alias Kind = std.refl.typeof( base )
	if exponent < 0 then
		return Optional( of Kind )( )
	endif
	var result = base.pow_overflowing( exponent )
	if result.overflowed then
		return Optional( of Kind )( )
	endif
	return std.some( result.value )
endfunction

' Magnitudes and signs
function __integer_abs( readonly value )
	' Only the lowest value has a negative that does not fit, and it is negative
	return std.simd.select( value < 0, -value, value )
endfunction

function __integer_abs_checked( value )
	return std.simd.select( value < 0, value.negate_checked( ), value )
endfunction

function __integer_abs_wrapped( value )
	return std.simd.select( value < 0, value.negate_wrapped( ), value )
endfunction

function __integer_abs_saturated( value )
	return std.simd.select( value < 0, value.negate_saturated( ), value )
endfunction

function __integer_abs_overflowing( value )
	alias Kind = std.refl.typeof( value )
	return std.Overflowing( of Kind )( value.abs_wrapped( ), value = Kind.Min )
endfunction

function __integer_try_abs( value )
	if value < 0 then
		return value.try_negate( )
	endif
	return std.some( value )
endfunction

function __integer_unsigned_abs( value )
	return value.abs_wrapped( ).as_unsigned( )
endfunction

function __integer_abs_diff( readonly lhs, readonly rhs )
	return __integer_as_unsigned( std.simd.select( lhs < rhs, rhs.sub_wrapped( lhs ), lhs.sub_wrapped( rhs ) ) )
endfunction

function __integer_signum( readonly value )
	alias Kind = std.refl.typeof( value )
	return std.simd.select( value < 0, Kind( -1 ), std.simd.select( value > 0, Kind( 1 ), Kind( 0 ) ) )
endfunction

function __integer_is_positive( readonly value )
	return value > 0
endfunction

function __integer_is_negative( readonly value )
	return value < 0
endfunction

' The integer of the same size with the other sign: with the same bits, or when
' it has the same value
declare function __integer_as_unsigned intrinsic "as_unsigned" ( value )
declare function __integer_as_signed intrinsic "as_signed" ( value )

function __integer_as_exact_unsigned( value )
	if __AnyLane( value < 0 ) then
		precondition_violation( "number is negative" )
	endif
	return value.as_unsigned( )
endfunction

function __integer_try_as_unsigned( value )
	alias Kind = std.refl.typeof( value.as_unsigned( ) )
	if value < 0 then
		return Optional( of Kind )( )
	endif
	return std.some( value.as_unsigned( ) )
endfunction

function __integer_as_exact_signed( value )
	if __AnyLane( value.as_signed( ) < 0 ) then
		precondition_violation( "number is more than the signed type's Max" )
	endif
	return value.as_signed( )
endfunction

function __integer_try_as_signed( value )
	alias Kind = std.refl.typeof( value.as_signed( ) )
	if value.as_signed( ) < 0 then
		return Optional( of Kind )( )
	endif
	return std.some( value.as_signed( ) )
endfunction

' The bits of an integer, in two's complement
declare function __integer_count_ones intrinsic "count_ones" ( value )
declare function __integer_count_leading_zeros intrinsic "count_leading_zeros" ( value )
declare function __integer_count_trailing_zeros intrinsic "count_trailing_zeros" ( value )
declare function __integer_reverse_bits intrinsic "reverse_bits" ( value )
declare function __integer_swap_bytes intrinsic "swap_bytes" ( value )
declare function __integer_rotate_left intrinsic "rotate_left" ( value, count )
declare function __integer_rotate_right intrinsic "rotate_right" ( value, count )

function __integer_count_zeros( readonly value )
	return ( !value ).count_ones( )
endfunction

function __integer_count_leading_ones( readonly value )
	return ( !value ).count_leading_zeros( )
endfunction

function __integer_count_trailing_ones( readonly value )
	return ( !value ).count_trailing_zeros( )
endfunction

' Shifts.  The wrapped ones take the count modulo the width, and the others
' need it to be from 0 to less than the width
declare function __integer_shl_wrapped intrinsic "shl_wrapped" ( value, count )
declare function __integer_shr_wrapped intrinsic "shr_wrapped" ( value, count )

function __integer_shl_checked( readonly value, readonly count )
	return value << count
endfunction

function __integer_shl_overflowing( value, count as Int64 )
	alias Kind = std.refl.typeof( value )
	return std.Overflowing( of Kind )( value.shl_wrapped( count ), count < 0 or count >= std.refl.bits( Kind ) )
endfunction

function __integer_try_shl( value, count as Int64 )
	alias Kind = std.refl.typeof( value )
	if count < 0 or count >= std.refl.bits( Kind ) then
		return Optional( of Kind )( )
	endif
	return std.some( value.shl_wrapped( count ) )
endfunction

function __integer_shr_checked( readonly value, readonly count )
	return value >> count
endfunction

function __integer_shr_overflowing( value, count as Int64 )
	alias Kind = std.refl.typeof( value )
	return std.Overflowing( of Kind )( value.shr_wrapped( count ), count < 0 or count >= std.refl.bits( Kind ) )
endfunction

function __integer_try_shr( value, count as Int64 )
	alias Kind = std.refl.typeof( value )
	if count < 0 or count >= std.refl.bits( Kind ) then
		return Optional( of Kind )( )
	endif
	return std.some( value.shr_wrapped( count ) )
endfunction

' The logarithm of base 2, rounded down, of a number more than 0
function __integer_ilog2( value )
	if __AnyLane( value <= 0 ) then
		precondition_violation( "number is not more than 0" )
	endif
	' The leading zeros of a 1 are one less than the width
	alias Kind = std.refl.typeof( value )
	return Kind( 1 ).count_leading_zeros( ) - value.count_leading_zeros( )
endfunction

function __integer_try_ilog2( value ) as Optional( of Int64 )
	if value <= 0 then
		return Optional( of Int64 )( )
	endif
	return std.some( value.ilog2( ) )
endfunction

function __integer_is_power_of_two( value )
	return value.count_ones( ) = 1
endfunction

' The smallest power of 2 that is not less.  1 for a 0
function __integer_next_power_of_two( readonly value )
	alias Kind = std.refl.typeof( value )
	var below = std.simd.select( value <= 1, Kind( 1 ), value.sub_wrapped( Kind( 1 ) ) )
	' Doubling the power of 2 that is below it is what may not fit
	return std.simd.select( value <= 1, Kind( 1 ), ( Kind( 1 ) << below.ilog2( ) ) * 2 )
endfunction

function __integer_try_next_power_of_two( value )
	alias Kind = std.refl.typeof( value )
	if value > Kind.Max / 2 + 1 then
		return Optional( of Kind )( )
	endif
	return std.some( value.next_power_of_two( ) )
endfunction

' The functions of the integer types: Int32.try_from( n ) is a call of
' __integer_try_from( Int32, n ), and so on

' The lowest bits of from, or all of them and more that keep its value
declare function __integer_keep_bits intrinsic "keep_bits" ( from, into mutable )

function __integer_from_wrapped( T as Type const, readonly from ) as T
	var result as T
	__integer_keep_bits( from, result )
	return result
endfunction

function __integer_from_overflowing( T as Type const, readonly from ) as std.Overflowing( of T )
	var result = T.from_wrapped( from )
	var back = from
	__integer_keep_bits( result, back )
	' The same bits are another number when only one of them has a sign
	return std.Overflowing( of T )( result, back <> from or ( result < 0 ) <> ( from < 0 ) )
endfunction

function __integer_from_checked( T as Type const, readonly from ) as T
	return from as T
endfunction

function __integer_from_saturated( T as Type const, readonly from ) as T
	var result = T.from_overflowing( from )
	if not result.overflowed then
		return result.value
	elseif from < 0 then
		return T.Min
	endif
	return T.Max
endfunction

' The same of vectors, whose types do not have Min and Max
function __vector_from_saturated( T as Type const, readonly from ) as T
	var result = T.from_wrapped( from )
	var back = from
	__integer_keep_bits( result, back )
	alias Lane = std.refl.typeof( result[0] )
	var limit = std.simd.select( from < 0, T( Lane.Min ), T( Lane.Max ) )
	return std.simd.select( back <> from or ( result < 0 ) <> ( from < 0 ), limit, result )
endfunction

function __integer_try_from( T as Type const, readonly from ) as Optional( of T )
	var result = T.from_overflowing( from )
	if result.overflowed then
		return Optional( of T )( )
	endif
	return std.some( result.value )
endfunction

' The integer whose bytes start at bytes[start], from the lowest or the highest
function __integer_from_bytes_le( T as Type const, readonly bytes as Byte[], start as Int64 = 0 ) as T
	const count = std.refl.bits( T ) / 8
	if start < 0 or start > bytes.size( ) or bytes.size( ) - start < count then
		precondition_violation( "not enough bytes" )
	endif
	var result as T
	for n = 0 to count
		result = result.shl_wrapped( 8 ) | T.from_wrapped( bytes[start + count - 1 - n] as UInt8 )
	next
	return result
endfunction

function __integer_from_bytes_be( T as Type const, readonly bytes as Byte[], start as Int64 = 0 ) as T
	const count = std.refl.bits( T ) / 8
	if start < 0 or start > bytes.size( ) or bytes.size( ) - start < count then
		precondition_violation( "not enough bytes" )
	endif
	var result as T
	for n = 0 to count
		result = result.shl_wrapped( 8 ) | T.from_wrapped( bytes[start + n] as UInt8 )
	next
	return result
endfunction

' The bytes of an integer, from the lowest or the highest
function __integer_to_bytes_le( value )
	const count = std.refl.bits( std.refl.typeof( value ) ) / 8
	var result as Byte[const count]
	for n = 0 to count
		result[n] = UInt8.from_wrapped( value.shr_wrapped( n * 8 ) ) as Byte
	next
	return result
endfunction

function __integer_to_bytes_be( value )
	const count = std.refl.bits( std.refl.typeof( value ) ) / 8
	var result as Byte[const count]
	for n = 0 to count
		result[count - 1 - n] = UInt8.from_wrapped( value.shr_wrapped( n * 8 ) ) as Byte
	next
	return result
endfunction

function __enum_try_from( E as Type const, readonly value ) as Optional( of E )
	alias U = std.refl.underlying_type( E )
	var converted = U.try_from( value )
	if not converted.has_value( ) then
		return Optional( of E )( )
	endif
	var raw = converted.value( )
	foreach item in std.refl.enumerators( E )
		if ( item.value as U ) = raw then
			return Optional( of E )( item.value )
		endif
	next
	return Optional( of E )( )
endfunction

namespace std
	' The T with the same bits as value, which has the same size.  Both are types
	' that are only their bits: numbers, Booleans, enums and so on, vectors, and
	' fixed arrays and classes of those with nothing private.  Padding in value
	' counts as zeros.  Bits that are not a T, such as a Boolean that is 2, are a
	' precondition violation
	declare function bit_cast intrinsic "bit_cast" ( T as Type const, value ) as T

	' The T whose bytes, as in memory, are at bytes[start] on.  They need not be
	' aligned.  Too few bytes are a precondition violation
	declare function read_as intrinsic "read_as" ( T as Type const, bytes as Byte[], start as Int64 = 0 ) as T

	' The text whose UTF-8 is the bytes, or nothing when they are not valid UTF-8
	function try_decode_utf8( readonly bytes as Byte[] ) as Optional( of String )
		var text = ""
		if text.__Decode( bytes ) then
			return Optional( of String )( text )
		endif
		return Optional( of String )( )
	endfunction

	' Puts the bytes of value, as in memory, at bytes[start] on, which must exist
	declare function write_as intrinsic "write_as" ( value, bytes as Byte[] mutable, start as Int64 = 0 )
endnamespace
