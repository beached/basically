' PROVIDES: std.BigInt
' import std.bigint: std.BigInt, a signed integer of any size.
' Text is base 10

' The types that a std.BigInt can be made from, and be used with
function __IsBigSource( T as Type const ) as Boolean
	return __IsWhole( T ) or T is Int128 or T is UInt128
endfunction

' The magnitude of a signed value
function __BigMagnitudeOf( value as Int128 ) as UInt128
	if value < ( 0 as Int128 ) then
		' The lowest value has no positive Int128, but value + 1 does
		return ( -( value + ( 1 as Int128 ) ) ) as UInt128 + ( 1 as UInt128 )
	endif
	return value as UInt128
endfunction

' A magnitude is limbs of 64 bits, the lowest first, with no zeros at the top,
' so zero has none.
'
' The functions that work on magnitudes allocate nothing for what they give:
' they write it into a buffer of the caller's, which has to be long enough, and
' return how many limbs of it are used.  An input cannot be in that buffer

' How many of the first count limbs there are without the zeros at the top
function __BigLength( readonly limbs, count as Int64 ) as Int64
	var length = count
	while length > 0
		if limbs[length - 1] <> 0u then
			break
		endif
		length -= 1
	wend
	return length
endfunction

' -1, 0 or 1 as lhs is less than, equal to or more than rhs
function __BigCompare( readonly lhs as UInt64[], readonly rhs as UInt64[] ) as Int32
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

function __BigAdd( out as MutableView( of UInt64[] ), readonly lhs as UInt64[], readonly rhs as UInt64[] ) as Int64
	readonly var size = std.math.max( lhs.size( ), rhs.size( ) )
	var carry = 0u
	for at = 0 to size
		var sum = carry as UInt128
		if at < lhs.size( ) then
			sum += lhs[at] as UInt128
		endif
		if at < rhs.size( ) then
			sum += rhs[at] as UInt128
		endif
		out[at] = UInt64.from_wrapped( sum )
		carry = UInt64.from_wrapped( sum >> 64 )
	next
	if carry <> 0u then
		out[size] = carry
		return size + 1
	endif
	return size
endfunction

' lhs - rhs, where lhs is at least rhs.  out has room for as many as lhs
function __BigSubtract( out as MutableView( of UInt64[] ), readonly lhs as UInt64[], readonly rhs as UInt64[] ) as Int64
	var borrow = false
	for at = 0 to lhs.size( )
		var other = 0u
		if at < rhs.size( ) then
			other = rhs[at]
		endif
		readonly var difference = lhs[at].sub_borrowing( other, borrow )
		out[at] = difference.value
		borrow = difference.borrow
	next
	return __BigLength( out, lhs.size( ) )
endfunction

' Adds count limbs of source, from sourceFrom on, into target at at, carrying as
' far as it goes
function __BigAddAt( target as MutableView( of UInt64[] ), at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	var carry = 0u
	for i = 0 to count
		readonly var sum = ( target[at + i] as UInt128 ) + ( source[sourceFrom + i] as UInt128 ) + ( carry as UInt128 )
		target[at + i] = UInt64.from_wrapped( sum )
		carry = UInt64.from_wrapped( sum >> 64 )
	next
	var k = at + count
	while carry <> 0u
		target[k] = target[k].add_wrapped( 1u )
		if target[k] <> 0u then
			carry = 0u
		endif
		k += 1
	wend
endfunction

' Below this many limbs, Karatsuba is slower than multiplying each limb of one
' by each of the other.  It must be at least 4, so that the halves get shorter
function __BigKaratsubaCutoff( ) as Int64
	if std.target.has( "avx512ifma" ) then
		return 257
	elseif std.target.arch = "x86_64" and std.target.has( "adx" ) then
		return 64
	endif
	return 32
endfunction

const __BigKaratsubaFrom = __BigKaratsubaCutoff( )

' Whether a row of limbs is multiplied by one limb in assembly.  x86-64 needs
' MULX, and ADCX and ADOX for two carry chains at once
function __BigHasRowAssembly( ) as Boolean
	if std.target.arch = "x86_64" then
		return std.target.has( "adx" ) and std.target.has( "bmi2" )
	endif
	return std.target.arch = "aarch64"
endfunction

const __BigRowAssembly = __BigHasRowAssembly( )
' Shorter rows are quicker in the plain loop, which has less to set up
const __BigRowAssemblyFrom = 12

' Adds source * factor into the count limbs at target, and gives what does not
' fit, a limb above them.  Only when __BigRowAssembly
unsafe function __BigMulAddRow( target as Handle, source as Handle, count as Int64, factor as UInt64 ) as UInt64
	if std.target.arch = "x86_64" then
		if std.target.has( "adx" ) and std.target.has( "bmi2" ) then
			' MULX leaves the flags alone, so ADCX can carry the high half of
			' one product into the next in CF, while ADOX adds the target in OF.
			' LEA and JRCXZ count without touching either
			var carry = 0u
			var output = target
			var input = source
			var rest = count % 4
			asm "xorl %eax, %eax\n2:\n\tjrcxz 3f\n\tmulxq ($2), %r8, %r9\n\tadcxq %rax, %r8\n\tadoxq ($1), %r8\n\tmovq %r8, ($1)\n\tmovq %r9, %rax\n\tleaq 8($2), $2\n\tleaq 8($1), $1\n\tleaq -1(%rcx), %rcx\n\tjmp 2b\n3:\n\tmovq $8, %rcx\n4:\n\tjrcxz 5f\n\tmulxq ($2), %r8, %r9\n\tadcxq %rax, %r8\n\tadoxq ($1), %r8\n\tmovq %r8, ($1)\n\tmulxq 8($2), %r10, %rax\n\tadcxq %r9, %r10\n\tadoxq 8($1), %r10\n\tmovq %r10, 8($1)\n\tmulxq 16($2), %r8, %r9\n\tadcxq %rax, %r8\n\tadoxq 16($1), %r8\n\tmovq %r8, 16($1)\n\tmulxq 24($2), %r10, %rax\n\tadcxq %r9, %r10\n\tadoxq 24($1), %r10\n\tmovq %r10, 24($1)\n\tleaq 32($2), $2\n\tleaq 32($1), $1\n\tleaq -1(%rcx), %rcx\n\tjmp 4b\n5:\n\tmovl $$0, %r8d\n\tadcxq %r8, %rax\n\tadoxq %r8, %rax" outputs( carry = "=&{rax}", output = "=&r", input = "=&r", rest = "=&{rcx}" ) inputs( "1" = target, "2" = source, "3" = count % 4, "{rdx}" = factor, "r" = count / 4 ) clobbers( "r8", "r9", "r10", "cc", "memory" )
			return carry
		endif
	elseif std.target.arch = "aarch64" then
		' One carry flag, so the two additions of each limb are one after the
		' other.  Counting with SUB and CBNZ leaves the flags alone
		var carry = 0u
		var output = target
		var input = source
		var left = count
		asm "mov $0, xzr\n\tcbz $3, 3f\n2:\n\tldr x9, [$2], #8\n\tmul x10, x9, $7\n\tumulh x11, x9, $7\n\tadds x10, x10, $0\n\tadc x11, x11, xzr\n\tldr x12, [$1]\n\tadds x10, x10, x12\n\tadc $0, x11, xzr\n\tstr x10, [$1], #8\n\tsub $3, $3, #1\n\tcbnz $3, 2b\n3:" outputs( carry = "=&r", output = "=&r", input = "=&r", left = "=&r" ) inputs( "1" = target, "2" = source, "3" = count, "r" = factor ) clobbers( "x9", "x10", "x11", "x12", "cc", "memory" )
		return carry
	endif
	return 0u
endfunction

' AVX-512 IFMA multiplies eight pairs of 52-bit numbers at once, and adds the
' low or the high 52 bits of each product to a sum.  Without it these two are
' never called, but are still compiled
declare function __BigMadd52LowOf intrinsic "llvm.x86.avx512.vpmadd52l.uq.512" ( sums as std.simd.UInt64x8, x as std.simd.UInt64x8, y as std.simd.UInt64x8 ) as std.simd.UInt64x8
declare function __BigMadd52HighOf intrinsic "llvm.x86.avx512.vpmadd52h.uq.512" ( sums as std.simd.UInt64x8, x as std.simd.UInt64x8, y as std.simd.UInt64x8 ) as std.simd.UInt64x8

unsafe function __BigMadd52Low( readonly sums as std.simd.UInt64x8, readonly x as std.simd.UInt64x8, readonly y as std.simd.UInt64x8 ) as std.simd.UInt64x8
	if std.target.has( "avx512ifma" ) then
		return __BigMadd52LowOf( sums, x, y )
	endif
	return sums
endfunction

unsafe function __BigMadd52High( readonly sums as std.simd.UInt64x8, readonly x as std.simd.UInt64x8, readonly y as std.simd.UInt64x8 ) as std.simd.UInt64x8
	if std.target.has( "avx512ifma" ) then
		return __BigMadd52HighOf( sums, x, y )
	endif
	return sums
endfunction

' Whether the IFMA kernel is used, and from and to how many limbs.  Its digits
' are on the stack, which is filled with zeros first, so short numbers have
' buffers of their own that cost less
const __BigIfma = std.target.has( "avx512ifma" )
const __BigIfmaFrom = 12
const __BigIfmaShortUpTo = 64
const __BigIfmaShortDigits = 80
const __BigIfmaUpTo = 256
const __BigIfmaDigits = 320
const __BigMask52 = 4503599627370495u

' 52-bit digits to and from 64-bit limbs, 16 digits and 13 limbs a time
function __BigPackEight( readonly low as std.simd.UInt64x8, readonly high as std.simd.UInt64x8, readonly shift as std.simd.UInt64x8 ) as std.simd.UInt64x8
	' A digit is the bits of one limb from shift up, and of the next below that
	readonly var above = ( high << 1 ) << ( std.simd.UInt64x8( 63u ) - shift )
	return ( ( low >> shift ) | above ) & std.simd.UInt64x8( 4503599627370495u )
endfunction

' The limbs of source as 52-bit digits, into digits from at on, a multiple of 16
' of them, those past the number being 0.  Gives how many the number has
function __BigToDigits52( readonly digits as MutableView( of UInt64[] ), at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 ) as Int64
	readonly var size = ( count * 64 + 51 ) / 52
	readonly var first_shift = std.simd.UInt64x8( 0u, 52u, 40u, 28u, 16u, 4u, 56u, 44u )
	readonly var second_shift = std.simd.UInt64x8( 32u, 20u, 8u, 60u, 48u, 36u, 24u, 12u )
	var limb = 0
	var digit = at
	while limb < count
		' The second eight digits start half way into the seventh limb
		readonly var first = std.simd.load_partial( std.simd.UInt64x8, source, sourceFrom + limb, std.math.min( count - limb, 8 ) )
		var second = std.simd.UInt64x8( 0u )
		if limb + 6 < count then
			second = std.simd.load_partial( std.simd.UInt64x8, source, sourceFrom + limb + 6, std.math.min( count - limb - 6, 8 ) )
		endif
		std.simd.store( __BigPackEight( std.simd.shuffle( first, 0, 0, 1, 2, 3, 4, 4, 5 ), std.simd.shuffle( first, 1, 1, 2, 3, 4, 5, 5, 6 ), first_shift ), digits, digit )
		std.simd.store( __BigPackEight( std.simd.shuffle( second, 0, 1, 2, 2, 3, 4, 5, 6 ), std.simd.shuffle( second, 1, 2, 3, 3, 4, 5, 6, 7 ), second_shift ), digits, digit + 8 )
		limb += 13
		digit += 16
	wend
	return size
endfunction

' Each limb is the bits of a digit from shift up, and of the two above it
function __BigUnpackEight( readonly low as std.simd.UInt64x8, readonly middle as std.simd.UInt64x8, readonly high as std.simd.UInt64x8, readonly shift as std.simd.UInt64x8 ) as std.simd.UInt64x8
	readonly var up = std.simd.UInt64x8( 52u ) - shift
	' The third can be 64 or more up, so it is moved in two steps
	return ( low >> shift ) | ( middle << up ) | ( ( high << 52 ) << up )
endfunction

' The number whose 52-bit digits are in digits, into all the limbs of result.
' digits has 16 to read from each multiple of 16 that is used
function __BigFromDigits52( result as MutableView( of UInt64[] ), readonly digits as MutableView( of UInt64[] ) )
	readonly var first_shift = std.simd.UInt64x8( 0u, 12u, 24u, 36u, 48u, 8u, 20u, 32u )
	readonly var second_shift = std.simd.UInt64x8( 44u, 4u, 16u, 28u, 40u, 0u, 0u, 0u )
	readonly var total = result.size( )
	var limb = 0
	var digit = 0
	while limb < total
		readonly var a = std.simd.UInt64x8( digits, digit )
		readonly var b = std.simd.UInt64x8( digits, digit + 8 )
		readonly var first = __BigUnpackEight( std.simd.shuffle( a, b, 0, 1, 2, 3, 4, 6, 7, 8 ), std.simd.shuffle( a, b, 1, 2, 3, 4, 5, 7, 8, 9 ), std.simd.shuffle( a, b, 2, 3, 4, 5, 6, 8, 9, 10 ), first_shift )
		readonly var second = __BigUnpackEight( std.simd.shuffle( a, b, 9, 11, 12, 13, 14, 15, 15, 15 ), std.simd.shuffle( a, b, 10, 12, 13, 14, 15, 15, 15, 15 ), std.simd.shuffle( a, b, 11, 13, 14, 15, 15, 15, 15, 15 ), second_shift )
		if limb + 16 <= total then
			std.simd.store( first, result, limb )
			std.simd.store( second, result, limb + 8 )
		else
			var rest as UInt64[const 16]
			std.simd.store( first, rest.mutable_view( ), 0 )
			std.simd.store( second, rest.mutable_view( ), 8 )
			for i = 0 to std.math.min( total - limb, 13 )
				result[limb + i] = rest[i]
			next
		endif
		limb += 13
		digit += 16
	wend
endfunction

' The product of two ranges, neither longer than __BigIfmaUpTo, into result,
' which has room for both.  Each column of the product of the 52-bit digits is summed without
' carrying, 16 columns at a time, and then carried into the next
unsafe function __BigMultiplyIfmaIn( readonly x as MutableView( of UInt64[] ), readonly y as MutableView( of UInt64[] ), readonly out as MutableView( of UInt64[] ), result as MutableView( of UInt64[] ), readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	readonly var n = __BigToDigits52( x, 0, lhs, lhsFrom, lhsCount )
	readonly var m = __BigToDigits52( y, 16, rhs, rhsFrom, rhsCount )
	readonly var columns = n + m
	readonly var zero = std.simd.UInt64x8( 0u )
	readonly var one = std.simd.UInt64x8( 1u )
	readonly var mask = std.simd.UInt64x8( __BigMask52 )
	var high_before = zero
	var carry_before = zero
	var bit = 0u
	var column = 0
	while column < columns
		var low0 = zero
		var low1 = zero
		var high0 = zero
		var high1 = zero
		for i = std.math.max( column - ( m - 1 ), 0 ) to std.math.min( column + 16, n )
			readonly var digit = std.simd.UInt64x8( x[i] )
			readonly var first = std.simd.UInt64x8( y, 16 + column - i )
			readonly var second = std.simd.UInt64x8( y, 24 + column - i )
			low0 = __BigMadd52Low( low0, digit, first )
			high0 = __BigMadd52High( high0, digit, first )
			low1 = __BigMadd52Low( low1, digit, second )
			high1 = __BigMadd52High( high1, digit, second )
		next
		' The high half of a product belongs to the column above
		var sums = low0 + std.simd.shuffle( high_before, high0, 7, 8, 9, 10, 11, 12, 13, 14 )
		var carries = sums >> 52
		var t = ( sums & mask ) + std.simd.shuffle( carry_before, carries, 7, 8, 9, 10, 11, 12, 13, 14 )
		' What is left to carry is one bit, which the masks take across the lanes
		var generate = std.simd.bits( t > mask )
		var propagate = std.simd.bits( t = mask )
		var into = ( ( ( generate << 1 ) | bit ) + propagate ) ^ propagate
		t += std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, zero )
		bit = ( into >> 8 ) & 1u
		std.simd.store( t & mask, out, column )

		sums = low1 + std.simd.shuffle( high0, high1, 7, 8, 9, 10, 11, 12, 13, 14 )
		carry_before = sums >> 52
		t = ( sums & mask ) + std.simd.shuffle( carries, carry_before, 7, 8, 9, 10, 11, 12, 13, 14 )
		generate = std.simd.bits( t > mask )
		propagate = std.simd.bits( t = mask )
		into = ( ( ( generate << 1 ) | bit ) + propagate ) ^ propagate
		t += std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, zero )
		bit = ( into >> 8 ) & 1u
		std.simd.store( t & mask, out, column + 8 )
		high_before = high1
		column += 16
	wend
	__BigFromDigits52( result.mutable_view( 0, lhsCount + rhsCount ), out )
endfunction

' Each of the two ranges has at most __BigIfmaUpTo limbs
unsafe function __BigMultiplyIfma( readonly result as MutableView( of UInt64[] ), readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	' y has 16 zeros on each side, which the columns at the ends read
	if std.math.max( lhsCount, rhsCount ) <= __BigIfmaShortUpTo then
		var x as UInt64[const __BigIfmaShortDigits]
		var y as UInt64[const __BigIfmaShortDigits + 32]
		var out as UInt64[const 2 * __BigIfmaShortDigits + 16]
		__BigMultiplyIfmaIn( x.mutable_view( ), y.mutable_view( ), out.mutable_view( ), result, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
		return
	endif
	var x as UInt64[const __BigIfmaDigits]
	var y as UInt64[const __BigIfmaDigits + 32]
	var out as UInt64[const 2 * __BigIfmaDigits + 16]
	__BigMultiplyIfmaIn( x.mutable_view( ), y.mutable_view( ), out.mutable_view( ), result, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
endfunction

' The square of a range, into result, which has room for twice it.  The product
' of two different digits is in a column twice, so it is made once and the sums
' are doubled, and then the square of each digit is added
unsafe function __BigSquareIfmaIn( readonly y as MutableView( of UInt64[] ), readonly out as MutableView( of UInt64[] ), result as MutableView( of UInt64[] ), readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	readonly var n = __BigToDigits52( y, 16, source, sourceFrom, count )
	readonly var columns = 2 * n
	readonly var zero = std.simd.UInt64x8( 0u )
	readonly var one = std.simd.UInt64x8( 1u )
	readonly var mask = std.simd.UInt64x8( __BigMask52 )
	var high_before = zero
	var carry_before = zero
	var bit = 0u
	var column = 0
	while column < columns
		var low0 = zero
		var low1 = zero
		var high0 = zero
		var high1 = zero
		' The digits below every one they meet in these 16 columns
		readonly var from = std.math.max( column - ( n - 1 ), 0 )
		readonly var whole = std.math.min( ( column + 1 ) / 2, n )
		for i = from to whole
			readonly var digit = std.simd.UInt64x8( y[16 + i] )
			readonly var first = std.simd.UInt64x8( y, 16 + column - i )
			readonly var second = std.simd.UInt64x8( y, 24 + column - i )
			low0 = __BigMadd52Low( low0, digit, first )
			high0 = __BigMadd52High( high0, digit, first )
			low1 = __BigMadd52Low( low1, digit, second )
			high1 = __BigMadd52High( high1, digit, second )
		next
		' Those that only meet a digit above them in the later columns
		for i = std.math.max( from, whole ) to std.math.min( ( column + 14 ) / 2 + 1, n )
			readonly var digit = std.simd.UInt64x8( y[16 + i] )
			readonly var lanes = 65535u << ( 2 * i - column + 1 )
			readonly var first = std.simd.select( std.simd.from_bits( std.simd.Booleanx8, lanes & 255u ), std.simd.UInt64x8( y, 16 + column - i ), zero )
			readonly var second = std.simd.select( std.simd.from_bits( std.simd.Booleanx8, ( lanes >> 8 ) & 255u ), std.simd.UInt64x8( y, 24 + column - i ), zero )
			low0 = __BigMadd52Low( low0, digit, first )
			high0 = __BigMadd52High( high0, digit, first )
			low1 = __BigMadd52Low( low1, digit, second )
			high1 = __BigMadd52High( high1, digit, second )
		next
		' Digit k squared is in column 2 * k, an even one
		readonly var middle = std.simd.UInt64x8( y, 16 + column / 2 )
		readonly var square_low = __BigMadd52Low( zero, middle, middle )
		readonly var square_high = __BigMadd52High( zero, middle, middle )
		low0 = low0 + low0 + std.simd.shuffle( square_low, zero, 0, 8, 1, 8, 2, 8, 3, 8 )
		low1 = low1 + low1 + std.simd.shuffle( square_low, zero, 4, 8, 5, 8, 6, 8, 7, 8 )
		high0 = high0 + high0 + std.simd.shuffle( square_high, zero, 0, 8, 1, 8, 2, 8, 3, 8 )
		high1 = high1 + high1 + std.simd.shuffle( square_high, zero, 4, 8, 5, 8, 6, 8, 7, 8 )
		' The high half of a product belongs to the column above
		var sums = low0 + std.simd.shuffle( high_before, high0, 7, 8, 9, 10, 11, 12, 13, 14 )
		var carries = sums >> 52
		var t = ( sums & mask ) + std.simd.shuffle( carry_before, carries, 7, 8, 9, 10, 11, 12, 13, 14 )
		' What is left to carry is one bit, which the masks take across the lanes
		var generate = std.simd.bits( t > mask )
		var propagate = std.simd.bits( t = mask )
		var into = ( ( ( generate << 1 ) | bit ) + propagate ) ^ propagate
		t += std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, zero )
		bit = ( into >> 8 ) & 1u
		std.simd.store( t & mask, out, column )

		sums = low1 + std.simd.shuffle( high0, high1, 7, 8, 9, 10, 11, 12, 13, 14 )
		carry_before = sums >> 52
		t = ( sums & mask ) + std.simd.shuffle( carries, carry_before, 7, 8, 9, 10, 11, 12, 13, 14 )
		generate = std.simd.bits( t > mask )
		propagate = std.simd.bits( t = mask )
		into = ( ( ( generate << 1 ) | bit ) + propagate ) ^ propagate
		t += std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, zero )
		bit = ( into >> 8 ) & 1u
		std.simd.store( t & mask, out, column + 8 )
		high_before = high1
		column += 16
	wend
	__BigFromDigits52( result.mutable_view( 0, 2 * count ), out )
endfunction

' The range has at most __BigIfmaUpTo limbs
unsafe function __BigSquareIfma( readonly result as MutableView( of UInt64[] ), readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	if count <= __BigIfmaShortUpTo then
		var y as UInt64[const __BigIfmaShortDigits + 32]
		var out as UInt64[const 2 * __BigIfmaShortDigits + 16]
		__BigSquareIfmaIn( y.mutable_view( ), out.mutable_view( ), result, source, sourceFrom, count )
		return
	endif
	var y as UInt64[const __BigIfmaDigits + 32]
	var out as UInt64[const 2 * __BigIfmaDigits + 16]
	__BigSquareIfmaIn( y.mutable_view( ), out.mutable_view( ), result, source, sourceFrom, count )
endfunction

' Multiplies each limb of a range of lhs by each of a range of rhs, into the
' zeros of result at at
unsafe function __BigMultiplyBasic( target as Handle, at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), lhsCount + rhsCount )
	if __BigIfma and std.math.min( lhsCount, rhsCount ) >= __BigIfmaFrom and std.math.max( lhsCount, rhsCount ) <= __BigIfmaUpTo then
		__BigMultiplyIfma( result, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
		return
	endif
	for i = 0 to lhsCount
		var carry = 0u
		if __BigRowAssembly and rhsCount >= __BigRowAssemblyFrom then
			carry = __BigMulAddRow( std.sys.offset( target, ( at + i ) * 8 ), std.sys.offset( std.sys.handle_of( rhs ), rhsFrom * 8 ), rhsCount, lhs[lhsFrom + i] )
		else
			' Just the limbs that this one adds to
			readonly var factor = lhs[lhsFrom + i] as UInt128
			var row = result.mutable_view( i, rhsCount )
			for j = 0 to row.size( )
				' At most ( 2 ** 64 - 1 ) ** 2 + 2 * ( 2 ** 64 - 1 ), which just fits
				readonly var sum = factor * ( rhs[rhsFrom + j] as UInt128 ) + ( row[j] as UInt128 ) + ( carry as UInt128 )
				row[j] = UInt64.from_wrapped( sum )
				carry = UInt64.from_wrapped( sum >> 64 )
			next
		endif
		result[i + rhsCount] = carry
	next
endfunction

' Toom-3 cuts each number into three parts, the coefficients of a polynomial in
' x = 2 ** ( 64 * part ), and takes five multiplications of a third of the size,
' where Karatsuba takes three of half the size twice, which is nine.  The
' product is a polynomial with five coefficients, found from its values at 0, 1,
' -1, 2 and infinity
' Its additions and divisions cost more than Karatsuba's, so it pays only from
' the length where the smaller multiplications make up for them.  The faster a
' multiplication of short numbers, the longer that is
function __BigToomCutoff( ) as Int64
	if std.target.has( "avx512ifma" ) then
		return 800
	elseif std.target.arch = "x86_64" and std.target.has( "adx" ) then
		return 300
	endif
	return 200
endfunction

function __BigSquareToomCutoff( ) as Int64
	if std.target.has( "avx512ifma" ) then
		return 1100
	elseif std.target.arch = "x86_64" and std.target.has( "adx" ) then
		return 400
	endif
	return 200
endfunction

const __BigToomFrom = __BigToomCutoff( )
const __BigSquareToomFrom = __BigSquareToomCutoff( )

' limbs shifted up by bits, from 1 to 63, within its length
function __BigShiftUp( limbs as MutableView( of UInt64[] ), bits as UInt64 )
	var below = 0u
	for i = 0 to limbs.size( )
		readonly var limb = limbs[i]
		limbs[i] = ( limb << bits ) | below
		below = limb >> ( 64u - bits )
	next
endfunction

' Half of limbs, which is even
function __BigHalve( limbs as MutableView( of UInt64[] ) )
	readonly var size = limbs.size( )
	for i = 0 to size - 1
		limbs[i] = ( limbs[i] >> 1 ) | ( limbs[i + 1] << 63 )
	next
	limbs[size - 1] = limbs[size - 1] >> 1
endfunction

' A third of limbs, which three divides.  Multiplying by the inverse of 3 gives
' each limb of the quotient, and what that limb times 3 has above the limb is
' still to be taken from those above
function __BigDivideByThree( limbs as MutableView( of UInt64[] ) )
	var borrow = 0u
	for i = 0 to limbs.size( )
		readonly var limb = limbs[i]
		readonly var rest = limb.sub_wrapped( borrow )
		readonly var quotient = rest.mul_wrapped( 12297829382473034411u )
		limbs[i] = quotient
		borrow = 0u
		if limb < rest then
			borrow = 1u
		endif
		if quotient > 6148914691236517205u then
			borrow += 1u
		endif
		if quotient > 12297829382473034410u then
			borrow += 1u
		endif
	next
endfunction

' The values at 1, -1 and 2 of a number cut into three parts, the first two of
' part limbs and the last of top.  Gives whether the value at -1 is negative,
' and at_minus its magnitude
function __BigToomValues( readonly source as UInt64[], from as Int64, part as Int64, top as Int64, at_one as UInt64[] mutable, at_minus as UInt64[] mutable, at_two as UInt64[] mutable ) as Boolean
	var outer = UInt64[part + 1]
	__BigAddAt( outer.mutable_view( ), 0, source, from, part )
	__BigAddAt( outer.mutable_view( ), 0, source, from + 2 * part, top )
	var middle = UInt64[part + 1]
	__BigAddAt( middle.mutable_view( ), 0, source, from + part, part )

	__BigAddAt( at_one.mutable_view( ), 0, outer, 0, part + 1 )
	__BigAddAt( at_one.mutable_view( ), 0, middle, 0, part + 1 )

	readonly var negative = __BigCompare( outer, middle ) < 0
	if negative then
		__BigAddAt( at_minus.mutable_view( ), 0, middle, 0, part + 1 )
		__BigSubtractAt( at_minus.mutable_view( ), outer, 0, part + 1 )
	else
		__BigAddAt( at_minus.mutable_view( ), 0, outer, 0, part + 1 )
		__BigSubtractAt( at_minus.mutable_view( ), middle, 0, part + 1 )
	endif

	' ( 2 * high + middle ) * 2 + low
	__BigAddAt( at_two.mutable_view( ), 0, source, from + 2 * part, top )
	__BigShiftUp( at_two.mutable_view( ), 1u )
	__BigAddAt( at_two.mutable_view( ), 0, middle, 0, part + 1 )
	__BigShiftUp( at_two.mutable_view( ), 1u )
	__BigAddAt( at_two.mutable_view( ), 0, source, from, part )
	return negative
endfunction

' The product of two ranges of count limbs, into the 2 * count zeros of the
' result at at.  With square, the two are the same range
unsafe function __BigToom( target as Handle, at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, readonly rhs as UInt64[], rhsFrom as Int64, count as Int64, square as Boolean )
	readonly var part = ( count + 2 ) / 3
	readonly var top = count - 2 * part
	readonly var width = 2 * part + 2

	var lhs_one = UInt64[part + 1]
	var lhs_minus = UInt64[part + 1]
	var lhs_two = UInt64[part + 1]
	var negative = __BigToomValues( lhs, lhsFrom, part, top, lhs_one, lhs_minus, lhs_two )

	var at_one = UInt64[width]
	var at_minus = UInt64[width]
	var at_two = UInt64[width]
	' The values at 0 and at infinity are the lowest and highest coefficients,
	' which are where they belong in the result
	if square then
		' A square is never negative
		negative = false
		__BigSquareInto( target, at, lhs, lhsFrom, part )
		__BigSquareInto( target, at + 4 * part, lhs, lhsFrom + 2 * part, top )
		__BigSquareInto( std.sys.handle_to( at_one ), 0, lhs_one, 0, part + 1 )
		__BigSquareInto( std.sys.handle_to( at_minus ), 0, lhs_minus, 0, part + 1 )
		__BigSquareInto( std.sys.handle_to( at_two ), 0, lhs_two, 0, part + 1 )
	else
		var rhs_one = UInt64[part + 1]
		var rhs_minus = UInt64[part + 1]
		var rhs_two = UInt64[part + 1]
		if __BigToomValues( rhs, rhsFrom, part, top, rhs_one, rhs_minus, rhs_two ) then
			negative = not negative
		endif
		__BigKaratsuba( target, at, lhs, lhsFrom, rhs, rhsFrom, part )
		__BigKaratsuba( target, at + 4 * part, lhs, lhsFrom + 2 * part, rhs, rhsFrom + 2 * part, top )
		__BigKaratsuba( std.sys.handle_to( at_one ), 0, lhs_one, 0, rhs_one, 0, part + 1 )
		__BigKaratsuba( std.sys.handle_to( at_minus ), 0, lhs_minus, 0, rhs_minus, 0, part + 1 )
		__BigKaratsuba( std.sys.handle_to( at_two ), 0, lhs_two, 0, rhs_two, 0, part + 1 )
	endif

	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), 2 * count )
	scope
		' c0 and c4, the lowest and highest parts of the product.  Keeping a
		' std.sys.view in a variable copies it, which is not needed here, as they
		' are only read before anything is added into the result, but costs little
		' beside the multiplications
		readonly var lowest = std.sys.view( UInt64, std.sys.offset( target, at * 8 ), 2 * part )
		readonly var highest = std.sys.view( UInt64, std.sys.offset( target, ( at + 4 * part ) * 8 ), 2 * top )

		' c1 + c3 = ( v( 1 ) - v( -1 ) ) / 2
		var odd = UInt64[width]
		__BigAddAt( odd.mutable_view( ), 0, at_one, 0, width )
		' c2 = ( v( 1 ) + v( -1 ) ) / 2 - c0 - c4, in at_one
		if negative then
			__BigAddAt( odd.mutable_view( ), 0, at_minus, 0, width )
			__BigSubtractAt( at_one.mutable_view( ), at_minus, 0, width )
		else
			__BigSubtractAt( odd.mutable_view( ), at_minus, 0, width )
			__BigAddAt( at_one.mutable_view( ), 0, at_minus, 0, width )
		endif
		__BigHalve( odd.mutable_view( ) )
		__BigHalve( at_one.mutable_view( ) )
		__BigSubtractAt( at_one.mutable_view( ), lowest, 0, 2 * part )
		__BigSubtractAt( at_one.mutable_view( ), highest, 0, 2 * top )

		' v( 2 ) - c0 - 4 * ( c2 + 4 * c4 ) = 2 * ( c1 + 4 * c3 )
		var known = UInt64[width]
		for i = 0 to 2 * top
			known[i] = highest[i]
		next
		__BigShiftUp( known.mutable_view( ), 2u )
		__BigAddAt( known.mutable_view( ), 0, at_one, 0, width )
		__BigShiftUp( known.mutable_view( ), 2u )
		__BigSubtractAt( at_two.mutable_view( ), lowest, 0, 2 * part )
		__BigSubtractAt( at_two.mutable_view( ), known, 0, width )
		__BigHalve( at_two.mutable_view( ) )
		' c3 = ( ( c1 + 4 * c3 ) - ( c1 + c3 ) ) / 3, and then c1
		__BigSubtractAt( at_two.mutable_view( ), odd, 0, width )
		__BigDivideByThree( at_two.mutable_view( ) )
		__BigSubtractAt( odd.mutable_view( ), at_two, 0, width )

		' The limbs beyond the end of the result are zeros
		__BigAddAt( result, part, odd, 0, std.math.min( width, 2 * count - part ) )
		__BigAddAt( result, 2 * part, at_one, 0, std.math.min( width, 2 * count - 2 * part ) )
		__BigAddAt( result, 3 * part, at_two, 0, std.math.min( width, 2 * count - 3 * part ) )
	endscope
endfunction

' Karatsuba's multiplication of two ranges of count limbs, into the 2 * count
' zeros of result at at.  With each number as a high and a low half, it takes
' three multiplications of half the size instead of four, as
' low * high + high * low is
' ( low + high ) * ( low + high ) - low * low - high * high
unsafe function __BigKaratsuba( target as Handle, at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, readonly rhs as UInt64[], rhsFrom as Int64, count as Int64 )
	if count >= __BigToomFrom then
		__BigToom( target, at, lhs, lhsFrom, rhs, rhsFrom, count, false )
		return
	endif
	if count < __BigKaratsubaFrom then
		__BigMultiplyBasic( target, at, lhs, lhsFrom, count, rhs, rhsFrom, count )
		return
	endif
	readonly var low = count / 2
	readonly var high = count - low
	__BigKaratsuba( target, at, lhs, lhsFrom, rhs, rhsFrom, low )
	__BigKaratsuba( target, at + 2 * low, lhs, lhsFrom + low, rhs, rhsFrom + low, high )

	var lhsSum = UInt64[high + 1]
	__BigAddAt( lhsSum.mutable_view( ), 0, lhs, lhsFrom + low, high )
	__BigAddAt( lhsSum.mutable_view( ), 0, lhs, lhsFrom, low )
	var rhsSum = UInt64[high + 1]
	__BigAddAt( rhsSum.mutable_view( ), 0, rhs, rhsFrom + low, high )
	__BigAddAt( rhsSum.mutable_view( ), 0, rhs, rhsFrom, low )

	var middle = UInt64[2 * high + 2]
	__BigKaratsuba( std.sys.handle_to( middle ), 0, lhsSum, 0, rhsSum, 0, high + 1 )
	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), 2 * count )
	__BigSubtractAt( middle.mutable_view( ), result, 0, 2 * low )
	__BigSubtractAt( middle.mutable_view( ), result, 2 * low, 2 * high )
	' The limbs of middle that are beyond the end of the result are zeros
	__BigAddAt( result, low, middle, 0, std.math.min( middle.size( ), 2 * count - low ) )
endfunction

' Takes count limbs of source, from sourceFrom on, from target, which is at
' least as much
function __BigSubtractAt( target as MutableView( of UInt64[] ), readonly source, sourceFrom as Int64, count as Int64 )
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
unsafe function __BigMultiplyInto( target as Handle, at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	if lhsCount > rhsCount then
		__BigMultiplyInto( target, at, rhs, rhsFrom, rhsCount, lhs, lhsFrom, lhsCount )
		return
	endif
	if lhsCount < __BigKaratsubaFrom then
		__BigMultiplyBasic( target, at, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
		return
	endif
	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), lhsCount + rhsCount )
	var done = 0
	while done < rhsCount
		readonly var size = std.math.min( lhsCount, rhsCount - done )
		var piece = UInt64[lhsCount + size]
		if size = lhsCount then
			__BigKaratsuba( std.sys.handle_to( piece ), 0, lhs, lhsFrom, rhs, rhsFrom + done, size )
		else
			__BigMultiplyInto( std.sys.handle_to( piece ), 0, lhs, lhsFrom, lhsCount, rhs, rhsFrom + done, size )
		endif
		__BigAddAt( result, done, piece, 0, piece.size( ) )
		done += size
	wend
endfunction

' Squaring takes about half the limb products of a multiplication, as each pair
' of different limbs is there twice.  Below this many limbs, Karatsuba is slower
' than doing that limb by limb.  It must be at least 4
function __BigSquareCutoff( ) as Int64
	if std.target.has( "avx512ifma" ) then
		return 257
	elseif std.target.arch = "x86_64" and std.target.has( "adx" ) then
		return 96
	endif
	return 64
endfunction

const __BigSquareKaratsubaFrom = __BigSquareCutoff( )
' Shorter ones are squared quicker a limb at a time
const __BigIfmaSquareFrom = 12

' The square of a range of count limbs, into the 2 * count zeros of result at at
unsafe function __BigSquareBasic( target as Handle, at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), 2 * count )
	if __BigIfma and count >= __BigIfmaSquareFrom and count <= __BigIfmaUpTo then
		__BigSquareIfma( result, source, sourceFrom, count )
		return
	endif
	' Each limb times those above it
	for i = 0 to count - 1
		readonly var size = count - i - 1
		var carry = 0u
		if __BigRowAssembly and size >= __BigRowAssemblyFrom then
			carry = __BigMulAddRow( std.sys.offset( target, ( at + 2 * i + 1 ) * 8 ), std.sys.offset( std.sys.handle_of( source ), ( sourceFrom + i + 1 ) * 8 ), size, source[sourceFrom + i] )
		else
			readonly var factor = source[sourceFrom + i]
			var row = result.mutable_view( 2 * i + 1, size )
			for j = 0 to row.size( )
				readonly var product = factor.mul_carrying( source[sourceFrom + i + 1 + j], row[j], carry )
				row[j] = product.value
				carry = product.carry
			next
		endif
		result[i + count] = carry
	next
	' Twice that, and the square of each limb
	var shifted = 0u
	var carry = false
	for i = 0 to count
		readonly var limb = source[sourceFrom + i]
		readonly var square = limb.mul_carrying( limb, 0u, 0u )
		readonly var low = result[2 * i]
		readonly var high = result[2 * i + 1]
		readonly var lower = ( ( low << 1 ) | shifted ).add_carrying( square.value, carry )
		result[2 * i] = lower.value
		readonly var upper = ( ( high << 1 ) | ( low >> 63 ) ).add_carrying( square.carry, lower.carry )
		result[2 * i + 1] = upper.value
		carry = upper.carry
		shifted = high >> 63
	next
endfunction

' Karatsuba's squaring of a range, into the 2 * count zeros of result at at
unsafe function __BigSquareInto( target as Handle, at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	if count >= __BigSquareToomFrom then
		__BigToom( target, at, source, sourceFrom, source, sourceFrom, count, true )
		return
	endif
	if count < __BigSquareKaratsubaFrom then
		__BigSquareBasic( target, at, source, sourceFrom, count )
		return
	endif
	readonly var low = count / 2
	readonly var high = count - low
	__BigSquareInto( target, at, source, sourceFrom, low )
	__BigSquareInto( target, at + 2 * low, source, sourceFrom + low, high )

	var sum = UInt64[high + 1]
	__BigAddAt( sum.mutable_view( ), 0, source, sourceFrom + low, high )
	__BigAddAt( sum.mutable_view( ), 0, source, sourceFrom, low )

	var middle = UInt64[2 * high + 2]
	__BigSquareInto( std.sys.handle_to( middle ), 0, sum, 0, high + 1 )
	var result = std.sys.mutable_view( UInt64, std.sys.offset( target, at * 8 ), 2 * count )
	__BigSubtractAt( middle.mutable_view( ), result, 0, 2 * low )
	__BigSubtractAt( middle.mutable_view( ), result, 2 * low, 2 * high )
	__BigAddAt( result, low, middle, 0, std.math.min( middle.size( ), 2 * count - low ) )
endfunction

' out has room for as many limbs as lhs and rhs together
unsafe function __BigMultiply( target as Handle, readonly lhs as UInt64[], readonly rhs as UInt64[] ) as Int64
	if lhs.size( ) = 0 or rhs.size( ) = 0 then
		return 0
	endif
	readonly var size = lhs.size( ) + rhs.size( )
	var out = std.sys.mutable_view( UInt64, target, size )
	for i = 0 to size
		out[i] = 0u
	next
	' Comparing stops at the first limb from the top that differs
	if lhs.size( ) = rhs.size( ) and __BigCompare( lhs, rhs ) = 0 then
		__BigSquareInto( target, 0, lhs, 0, lhs.size( ) )
	else
		__BigMultiplyInto( target, 0, lhs, 0, lhs.size( ), rhs, 0, rhs.size( ) )
	endif
	return __BigLength( out, size )
endfunction

' limbs * factor + addend, in place.  Gives what does not fit, a limb above them
function __BigMultiplyAdd( limbs as MutableView( of UInt64[] ), factor as UInt64, addend as UInt64 ) as UInt64
	var carry = addend
	for i = 0 to limbs.size( )
		readonly var product = limbs[i].mul_carrying( factor, 0u, carry )
		limbs[i] = product.value
		carry = product.carry
	next
	return carry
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

' The remainder of limbs divided by one limb, which is not zero
function __BigRemainderOf( readonly limbs as UInt64[], divisor as UInt64 ) as UInt64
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
		remainder = __BigDivideLimb( remainder, low, normal, reciprocal ).remainder
		at -= 1
	wend
	return remainder >> shift
endfunction

' For dividing by two limbs, high and low, the highest bit of high being 1:
' the limb that stands for one over them, as __BigReciprocal does for one
function __BigReciprocalTwo( high as UInt64, low as UInt64 ) as UInt64
	var v = __BigReciprocal( high )
	var p = high.mul_wrapped( v ).add_wrapped( low )
	if p < low then
		v = v.sub_wrapped( 1u )
		if p >= high then
			v = v.sub_wrapped( 1u )
			p = p.sub_wrapped( high )
		endif
		p = p.sub_wrapped( high )
	endif
	readonly var t = ( v as UInt128 ) * ( low as UInt128 )
	readonly var above = UInt64.from_wrapped( t >> 64 )
	p = p.add_wrapped( above )
	if p < above then
		v = v.sub_wrapped( 1u )
		if p > high or ( p = high and UInt64.from_wrapped( t ) >= low ) then
			v = v.sub_wrapped( 1u )
		endif
	endif
	return v
endfunction

class __BigTwoDivision
	var quotient = 0u
	var rest = 0 as UInt128

	function __BigTwoDivision( q as UInt64, r as UInt128 )
		quotient = q
		rest = r
	endfunction
endclass

' ( left * 2 ** 64 + next_limb ) divided by divisor, whose highest bit is 1 and
' which is more than left.  high and low are its limbs.  The quotient limb is
' estimated with the reciprocal and put right at most twice (Moller and
' Granlund's division of three limbs by two)
function __BigDivideThree( left as UInt128, next_limb as UInt64, divisor as UInt128, high as UInt64, low as UInt64, reciprocal as UInt64 ) as __BigTwoDivision
	readonly var upper = UInt64.from_wrapped( left >> 64 )
	readonly var estimate = ( ( reciprocal as UInt128 ) * ( upper as UInt128 ) ).add_wrapped( left )
	var q = UInt64.from_wrapped( estimate >> 64 )
	readonly var first = UInt64.from_wrapped( left ).sub_wrapped( q.mul_wrapped( high ) )
	var rest = ( ( first as UInt128 ) << 64 ) | ( next_limb as UInt128 )
	rest = rest.sub_wrapped( ( low as UInt128 ) * ( q as UInt128 ) ).sub_wrapped( divisor )
	q = q.add_wrapped( 1u )
	if UInt64.from_wrapped( rest >> 64 ) >= UInt64.from_wrapped( estimate ) then
		q = q.sub_wrapped( 1u )
		rest = rest.add_wrapped( divisor )
	endif
	if rest >= divisor then
		q = q.add_wrapped( 1u )
		rest = rest.sub_wrapped( divisor )
	endif
	return __BigTwoDivision( q, rest )
endfunction

' Divides dividend by two limbs, the higher of which is not 0, and gives the
' remainder.  As many limbs of the quotient are written as quotient has room
' for: all of them, or none when only the remainder is wanted
function __BigDivideByTwo( quotient as MutableView( of UInt64[] ), readonly dividend as UInt64[], divisor as UInt128 ) as UInt128
	readonly var shift = UInt64.from_wrapped( divisor >> 64 ).count_leading_zeros( ) as Int64
	readonly var normal = divisor.shl_wrapped( shift )
	readonly var high = UInt64.from_wrapped( normal >> 64 )
	readonly var low = UInt64.from_wrapped( normal )
	readonly var reciprocal = __BigReciprocalTwo( high, low )
	readonly var size = dividend.size( )
	' What is left so far, two limbs that are less than the divisor
	var left = 0 as UInt128
	if size > 0 then
		left = __BigBitsFromBelow( dividend[size - 1], shift ) as UInt128
	endif
	var at = size - 1
	while at >= 0
		var next_limb = dividend[at] << shift
		if at > 0 then
			next_limb = next_limb | __BigBitsFromBelow( dividend[at - 1], shift )
		endif
		readonly var division = __BigDivideThree( left, next_limb, normal, high, low, reciprocal )
		left = division.rest
		if at < quotient.size( ) then
			quotient[at] = division.quotient
		endif
		at -= 1
	wend
	return left >> shift
endfunction

' Divides limbs by one limb, which is not zero, in place.  Gives the remainder
function __BigDivideInPlace( limbs as MutableView( of UInt64[] ), divisor as UInt64 ) as UInt64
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
	return remainder >> shift
endfunction

' How many limbs a division gave
class __BigLengths
	readonly var quotient = 0
	readonly var remainder = 0

	function __BigLengths( quotient as Int64, remainder as Int64 )
		self.quotient = quotient
		self.remainder = remainder
	endfunction
endclass

' A quotient shorter than this is worked out a limb at a time
const __BigDivideRecursiveFrom = 24

' Long and recursive division work on the dividend where it is, in rest, with a
' divisor d whose highest bit is 1.  A window of count + size limbs of rest,
' from at, is divided by the count limbs of d from "from" on, which are always
' the highest ones of d.  size limbs of the quotient go into q from q_at on, the
' count limbs at at become the remainder, and the result is the 1 above the
' quotient when the window was that large

' Takes count limbs of source, from sourceFrom on, from those of target at at.
' Gives the borrow from the limb above them, which is left alone
function __BigSubtractRange( target as MutableView( of UInt64[] ), at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 ) as UInt64
	var borrow = false
	for i = 0 to count
		readonly var difference = target[at + i].sub_borrowing( source[sourceFrom + i], borrow )
		target[at + i] = difference.value
		borrow = difference.borrow
	next
	if borrow then
		return 1u
	endif
	return 0u
endfunction

' Adds, and gives the carry into the limb above, which is left alone
function __BigAddRange( target as MutableView( of UInt64[] ), at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 ) as UInt64
	var carry = false
	for i = 0 to count
		readonly var sum = target[at + i].add_carrying( source[sourceFrom + i], carry )
		target[at + i] = sum.value
		carry = sum.carry
	next
	if carry then
		return 1u
	endif
	return 0u
endfunction

' Takes factor times source from target, which is as long, and gives what is
' still to take from the limb above
function __BigSubtractRow( target as MutableView( of UInt64[] ), readonly source as View( of UInt64[] ), factor as UInt64 ) as UInt64
	var borrow = 0u
	for i = 0 to target.size( )
		readonly var product = ( factor as UInt128 ) * ( source[i] as UInt128 ) + ( borrow as UInt128 )
		readonly var low = UInt64.from_wrapped( product )
		borrow = UInt64.from_wrapped( product >> 64 )
		if target[i] < low then
			borrow += 1u
		endif
		target[i] = target[i].sub_wrapped( low )
	next
	return borrow
endfunction

' Long division, a quotient limb at a time, each from the highest three limbs
' of what is left and the highest two of the divisor, which is at most 1 too
' large
function __BigDivideBasic( q as UInt64[] mutable, q_at as Int64, rest as UInt64[] mutable, at as Int64, readonly d as UInt64[], from as Int64, count as Int64, size as Int64, reciprocal as UInt64 ) as UInt64
	var above = 0u
	var large = true
	var i = count - 1
	while i >= 0
		if rest[at + size + i] <> d[from + i] then
			large = rest[at + size + i] > d[from + i]
			break
		endif
		i -= 1
	wend
	if large then
		_ = __BigSubtractRange( rest.mutable_view( ), at + size, d, from, count )
		above = 1u
	endif
	readonly var high = d[from + count - 1]
	readonly var low = d[from + count - 2]
	readonly var two = ( ( high as UInt128 ) << 64 ) | ( low as UInt128 )
	var j = size - 1
	while j >= 0
		readonly var window = at + j
		readonly var top = ( ( rest[window + count] as UInt128 ) << 64 ) | ( rest[window + count - 1] as UInt128 )
		var estimate = UInt64.Max
		' What is left of the highest limbs, when the estimate is from them
		var left = 0 as UInt128
		readonly var from_two = top < two
		var length = count
		if from_two then
			readonly var division = __BigDivideThree( top, rest[window + count - 2], two, high, low, reciprocal )
			estimate = division.quotient
			left = division.rest
			' Those two limbs of the divisor are taken care of
			length = count - 2
		endif
		readonly var borrow = __BigSubtractRow( rest.mutable_view( window, length ), d.view( from, length ), estimate )
		var negative = false
		if from_two then
			negative = left < ( borrow as UInt128 )
			left = left.sub_wrapped( borrow as UInt128 )
			rest[window + count - 2] = UInt64.from_wrapped( left )
			rest[window + count - 1] = UInt64.from_wrapped( left >> 64 )
		else
			negative = rest[window + count] < borrow
		endif
		if negative then
			' It was 1 too large, which is rare: add one divisor back
			estimate -= 1u
			_ = __BigAddRange( rest.mutable_view( ), window, d, from, count )
		endif
		rest[window + count] = 0u
		q[q_at + j] = estimate
		j -= 1
	wend
	return above
endfunction

' The same by halves (Burnikel and Ziegler's division).  A quotient as long as
' the divisor is worked out a half at a time.  A shorter one is found from as
' many of the highest limbs of the divisor, and then what it and the limbs below
' them come to is taken off, which leaves it at most 2 too large
function __BigDivideStep( q as UInt64[] mutable, q_at as Int64, rest as UInt64[] mutable, at as Int64, readonly d as UInt64[], from as Int64, count as Int64, size as Int64, reciprocal as UInt64 ) as UInt64
	if size < __BigDivideRecursiveFrom then
		return __BigDivideBasic( q, q_at, rest, at, d, from, count, size, reciprocal )
	endif
	if size = count then
		readonly var lower = count / 2
		readonly var above = __BigDivideStep( q, q_at + lower, rest, at + lower, d, from, count, count - lower, reciprocal )
		' What is left is less than the divisor, so nothing is above this half
		_ = __BigDivideStep( q, q_at, rest, at, d, from, count, lower, reciprocal )
		return above
	endif
	readonly var below = count - size
	var above = __BigDivideStep( q, q_at, rest, at + below, d, from + below, size, size, reciprocal )
	var product = UInt64[count]
	__BigMultiplyQuotient( product, q, q_at, size, d, from, below )
	var borrow = __BigSubtractRange( rest.mutable_view( ), at, product, 0, count )
	if above <> 0u then
		borrow += __BigSubtractRange( rest.mutable_view( ), at + size, d, from, below )
	endif
	while borrow <> 0u
		var i = 0
		while i < size
			readonly var limb = q[q_at + i]
			q[q_at + i] = limb.sub_wrapped( 1u )
			if limb <> 0u then
				break
			endif
			i += 1
		wend
		if i = size then
			above -= 1u
		endif
		borrow -= __BigAddRange( rest.mutable_view( ), at, d, from, count )
	wend
	return above
endfunction

unsafe function __BigMultiplyQuotient( product as UInt64[] mutable, readonly q as UInt64[], q_at as Int64, size as Int64, readonly d as UInt64[], from as Int64, count as Int64 )
	__BigMultiplyInto( std.sys.handle_to( product ), 0, q, q_at, size, d, from, count )
endfunction

' Divides by three limbs or more.  dividend is at least divisor
function __BigDivideLong( quotient as MutableView( of UInt64[] ), remainder as MutableView( of UInt64[] ), readonly dividend as UInt64[], readonly divisor as UInt64[] ) as __BigLengths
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

	readonly var reciprocal = __BigReciprocalTwo( d[count - 1], d[count - 2] )
	' The quotient in pieces as long as the divisor, from the top, where the
	' highest is what is over.  Above the bits shifted out there is nothing, so
	' no piece has a 1 above it
	readonly var total = size - count + 1
	var q = UInt64[total]
	var piece = total % count
	if piece = 0 then
		piece = count
	endif
	var at = total - piece
	while at >= 0
		_ = __BigDivideStep( q, at, rest, at, d, 0, count, piece, reciprocal )
		piece = count
		at -= count
	wend

	for i = 0 to total
		quotient[i] = q[i]
	next
	for i = 0 to count
		readonly var above = rest[i + 1]
		remainder[i] = ( rest[i] >> shift ) | ( ( above << 1 ) << ( 63 - shift ) )
	next
	return __BigLengths( __BigLength( quotient, total ), __BigLength( remainder, count ) )
endfunction

' The quotient, rounded toward zero, and remainder of dividend by divisor, which
' is not zero.  With n and m limbs in them, quotient has room for n - m + 1,
' none when that is less than 0, and remainder for m
function __BigDivide( quotient as MutableView( of UInt64[] ), remainder as MutableView( of UInt64[] ), readonly dividend as UInt64[], readonly divisor as UInt64[] ) as __BigLengths
	readonly var size = dividend.size( )
	if __BigCompare( dividend, divisor ) < 0 then
		for i = 0 to size
			remainder[i] = dividend[i]
		next
		return __BigLengths( 0, size )
	elseif divisor.size( ) = 1 then
		for i = 0 to size
			quotient[i] = dividend[i]
		next
		readonly var rest = __BigDivideInPlace( quotient.mutable_view( 0, size ), divisor[0] )
		remainder[0] = rest
		return __BigLengths( __BigLength( quotient, size ), __BigLength( remainder, 1 ) )
	elseif divisor.size( ) = 2 then
		readonly var two = ( ( divisor[1] as UInt128 ) << 64 ) | ( divisor[0] as UInt128 )
		' The quotient has a limb less than the dividend
		readonly var rest = __BigDivideByTwo( quotient.mutable_view( 0, size - 1 ), dividend, two )
		remainder[0] = UInt64.from_wrapped( rest )
		remainder[1] = UInt64.from_wrapped( rest >> 64 )
		return __BigLengths( __BigLength( quotient, size - 1 ), __BigLength( remainder, 2 ) )
	endif
	return __BigDivideLong( quotient, remainder, dividend, divisor )
endfunction

' The bit operations are of numbers as two's complement, a negative one having
' ones without end above its highest limb

' The lowest limbs of a number in two's complement, as many as out has
function __BigToBits( out as MutableView( of UInt64[] ), readonly magnitude as UInt64[], negative as Boolean )
	' -magnitude is !( magnitude - 1 )
	var borrow = 0u
	if negative then
		borrow = 1u
	endif
	for i = 0 to out.size( )
		var limb = 0u
		if i < magnitude.size( ) then
			limb = magnitude[i]
		endif
		if negative then
			out[i] = !( limb.sub_wrapped( borrow ) )
			if limb >= borrow then
				borrow = 0u
			endif
		else
			out[i] = limb
		endif
	next
endfunction

' Turns the two's complement of a negative number into its magnitude, in place
function __BigNegateBits( bits as MutableView( of UInt64[] ) )
	var carry = 1u
	for i = 0 to bits.size( )
		readonly var limb = !( bits[i] )
		bits[i] = limb.add_wrapped( carry )
		if bits[i] >= limb then
			carry = 0u
		endif
	next
endfunction

' out has room for the limbs of magnitude, count / 64 more, and one more
function __BigShiftLeft( out as MutableView( of UInt64[] ), readonly magnitude as UInt64[], count as Int64 ) as Int64
	readonly var size = magnitude.size( )
	if size = 0 then
		return 0
	endif
	readonly var limbs = count >> 6
	readonly var bits = count & 63
	for i = 0 to limbs
		out[i] = 0u
	next
	var below = 0u
	for i = 0 to size
		out[i + limbs] = ( magnitude[i] << bits ) | __BigBitsFromBelow( below, bits )
		below = magnitude[i]
	next
	out[size + limbs] = __BigBitsFromBelow( below, bits )
	return __BigLength( out, size + limbs + 1 )
endfunction

' Rounds toward zero.  lost is set when a 1 bit was shifted out.  out has room
' for the limbs of magnitude less count / 64
function __BigShiftRight( out as MutableView( of UInt64[] ), readonly magnitude as UInt64[], count as Int64, lost as Boolean mutable ) as Int64
	readonly var limbs = std.math.min( count >> 6, magnitude.size( ) )
	readonly var bits = count & 63
	lost = false
	for i = 0 to limbs
		if magnitude[i] <> 0u then
			lost = true
		endif
	next
	readonly var size = magnitude.size( ) - limbs
	for i = 0 to size
		var limb = magnitude[i + limbs] >> bits
		if i + 1 < size then
			limb = limb | ( ( magnitude[i + limbs + 1] << 1 ) << ( 63 - bits ) )
		endif
		out[i] = limb
	next
	if size > 0 and ( magnitude[limbs] & ( ( 1u << bits ) - 1u ) ) <> 0u then
		lost = true
	endif
	return __BigLength( out, size )
endfunction

' Adds 1 to the first count limbs, in place.  There has to be room for one more
function __BigIncrement( limbs as MutableView( of UInt64[] ), count as Int64 ) as Int64
	for i = 0 to count
		limbs[i] = limbs[i].add_wrapped( 1u )
		if limbs[i] <> 0u then
			return count
		endif
	next
	limbs[count] = 1u
	return count + 1
endfunction

' Where the limbs are on the heap
class __BigHeap layout c
	private var memory as Handle

	unsafe function data( ) as Handle
		return memory
	endfunction

	unsafe function set_data( data as Handle )
		memory = data
	endfunction
endclass

' The one limb of a small number, or where the limbs of a larger one are
class __BigStore layout union
	var inline as UInt64[const 1]
	var heap as __BigHeap
endclass

' The most limbs that a result is worked out in without the heap
const __BigScratch = 4

' Montgomery's reduction divides by R = 2 ** ( 64 * size ) instead of by an odd
' modulus of size limbs, which takes multiplications only.  A number x is kept
' as x * R % modulus, as the reduced product of two of those is again one

' -1 / low % 2 ** 64, for low odd.  Each step doubles how many bits are right
function __BigMontgomeryFactor( low as UInt64 ) as UInt64
	var inverse = low
	for i = 0 to 5
		inverse = inverse.mul_wrapped( 2u.sub_wrapped( low.mul_wrapped( inverse ) ) )
	next
	return 0u.sub_wrapped( inverse )
endfunction

' out = product / R % modulus.  product has 2 * size limbs, is less than
' modulus * R, and is used up
unsafe function __BigReduce( out as MutableView( of UInt64[] ), product as UInt64[] mutable, readonly modulus as UInt64[], factor as UInt64 )
	readonly var size = modulus.size( )
	' What the sum has beyond the limb that the last step carried into
	var above = false
	for i = 0 to size
		' Adding this multiple of modulus makes limb i zero
		readonly var limb = product[i].mul_wrapped( factor )
		var carry = 0u
		if __BigRowAssembly and size >= __BigRowAssemblyFrom then
			carry = __BigMulAddRow( std.sys.offset( std.sys.handle_to( product ), i * 8 ), std.sys.handle_of( modulus ), size, limb )
		else
			var row = product.mutable_view( i, size )
			for j = 0 to row.size( )
				readonly var term = limb.mul_carrying( modulus[j], row[j], carry )
				row[j] = term.value
				carry = term.carry
			next
		endif
		readonly var sum = product[i + size].add_carrying( carry, above )
		product[i + size] = sum.value
		above = sum.carry
	next
	' The high half is less than 2 * modulus
	var large = above
	if not large then
		large = true
		var i = size - 1
		while i >= 0
			if product[size + i] <> modulus[i] then
				large = product[size + i] > modulus[i]
				break
			endif
			i -= 1
		wend
	endif
	var borrow = false
	for i = 0 to size
		var taken = 0u
		if large then
			taken = modulus[i]
		endif
		readonly var difference = product[size + i].sub_borrowing( taken, borrow )
		out[i] = difference.value
		borrow = difference.borrow
	next
endfunction

' x = x * x / R % modulus, using product, of 2 * size limbs
unsafe function __BigMontgomerySquare( x as UInt64[] mutable, product as UInt64[] mutable, readonly modulus as UInt64[], factor as UInt64 )
	for i = 0 to product.size( )
		product[i] = 0u
	next
	__BigSquareInto( std.sys.handle_to( product ), 0, x, 0, modulus.size( ) )
	__BigReduce( x.mutable_view( ), product, modulus, factor )
endfunction

' x = x * y / R % modulus, with y the limbs of values from yFrom on
unsafe function __BigMontgomeryMultiply( x as UInt64[] mutable, readonly values as UInt64[], yFrom as Int64, product as UInt64[] mutable, readonly modulus as UInt64[], factor as UInt64 )
	for i = 0 to product.size( )
		product[i] = 0u
	next
	__BigMultiplyInto( std.sys.handle_to( product ), 0, x, 0, modulus.size( ), values, yFrom, modulus.size( ) )
	__BigReduce( x.mutable_view( ), product, modulus, factor )
endfunction

' How many bits of an exponent to take at a time.  A wider window needs fewer
' multiplications, but more of them ahead of time
function __BigWindow( bits as Int64 ) as Int64
	if bits <= 24 then
		return 1
	elseif bits <= 80 then
		return 3
	elseif bits <= 240 then
		return 4
	elseif bits <= 768 then
		return 5
	endif
	return 6
endfunction

' Printing.  A number's decimal digits are kept here eight at a time, as limbs
' of radix 10 ** 8.  For a number of up to 64 limbs they are a matrix times the
' 32 bit chunks of the number: weight i of column j is decimal limb j of
' 2 ** ( 32 * i ).  The columns are added up eight at a time, a tile, with the
' eight sums in the lanes of a vector, and then carried from one to the next, so
' there is no division of the number itself
const __BigTenToThe8 = 100000000u
const __BigMatrixRows = 128
const __BigMatrixColumns = 155
const __BigTiles = ( __BigMatrixColumns + 7 ) / 8
' Below this many limbs, dividing by 10 ** 19 is as fast
const __BigMatrixFrom = 4

' Every weight, a row of __BigMatrixColumns decimal limbs for each chunk
function __BigBuildRows( ) as UInt32[]
	var rows = UInt32[__BigMatrixRows * __BigMatrixColumns]
	var power = UInt64[__BigMatrixColumns + 1]
	power[0] = 1u
	var size = 1
	for i = 0 to __BigMatrixRows
		for j = 0 to size
			rows[i * __BigMatrixColumns + j] = power[j] as UInt32
		next
		var carry = 0u
		var j = 0
		while j < size or carry <> 0u
			readonly var value = power[j] * 4294967296u + carry
			power[j] = value % __BigTenToThe8
			carry = value / __BigTenToThe8
			j += 1
		wend
		size = j
	next
	return rows
endfunction

' The first row that each column has a weight in, __BigMatrixRows when none
function __BigBuildFirstRows( ) as Int32[]
	readonly var rows = __BigBuildRows( )
	var first = Int32[__BigMatrixColumns]
	for j = 0 to __BigMatrixColumns
		var i = 0
		while i < __BigMatrixRows and rows[i * __BigMatrixColumns + j] = 0u
			i += 1
		wend
		first[j] = i as Int32
	next
	return first
endfunction

' How many decimal limbs n chunks can need, as many as 2 ** ( 32 * n ) has
function __BigBuildSizes( ) as Int32[]
	readonly var rows = __BigBuildRows( )
	var sizes = Int32[__BigMatrixRows + 1]
	for n = 1 to __BigMatrixRows
		var size = __BigMatrixColumns
		while rows[n * __BigMatrixColumns + size - 1] = 0u
			size -= 1
		wend
		sizes[n] = size as Int32
	next
	' One past the last row, so it is not in rows
	sizes[__BigMatrixRows] = __BigMatrixColumns as Int32
	return sizes
endfunction

' Where each tile starts in __BigWeights, and then where the last one ends.  A
' tile starts at the first row of its first column, as the columns after it have
' no weights above that
function __BigBuildStarts( ) as Int32[]
	readonly var first = __BigBuildFirstRows( )
	var starts = Int32[__BigTiles + 1]
	for t = 0 to __BigTiles
		starts[t + 1] = starts[t] + ( __BigMatrixRows as Int32 - first[t * 8] ) * 8
	next
	return starts
endfunction

' The weights by tiles, a row of eight columns after another, without the rows of
' zeros above each tile.  Columns beyond the last one are zeros
function __BigBuildWeights( ) as UInt32[]
	readonly var rows = __BigBuildRows( )
	readonly var first = __BigBuildFirstRows( )
	var weights as UInt32[]
	for t = 0 to __BigTiles
		for i = first[t * 8] as Int64 to __BigMatrixRows
			for j = t * 8 to t * 8 + 8
				var weight = 0u as UInt32
				if j < __BigMatrixColumns then
					weight = rows[i * __BigMatrixColumns + j]
				endif
				weights.append( weight )
			next
		next
	next
	return weights
endfunction

const __BigWeights = __BigBuildWeights( )
const __BigTileStarts = __BigBuildStarts( )
const __BigFirstRows = __BigBuildFirstRows( )
const __BigDecimalSizes = __BigBuildSizes( )

' The columns of tile times the chunks, from row first up to last.  Both sides of
' each product are 32 bits, which the widening of the weights and the mask of
' the chunk tell the compiler, so that it multiplies 32 by 32 bits
function __BigTile( tile as Int64, readonly chunks as UInt64[], first as Int64, last as Int64 ) as std.simd.UInt64x8
	var sums = std.simd.UInt64x8( 0u )
	readonly var top = __BigFirstRows[tile * 8] as Int64
	readonly var from = std.math.max( first, top )
	var at = __BigTileStarts[tile] as Int64 + ( from - top ) * 8
	var others = std.simd.UInt64x8( 0u )
	var i = from
	' Four rows each time round, into two sums that do not wait for each other
	while i + 4 <= last
		sums = sums.add_wrapped( ( std.simd.UInt32x8( __BigWeights, at ) as std.simd.UInt64x8 ).mul_wrapped( std.simd.UInt64x8( chunks[i] & 4294967295u ) ) )
		others = others.add_wrapped( ( std.simd.UInt32x8( __BigWeights, at + 8 ) as std.simd.UInt64x8 ).mul_wrapped( std.simd.UInt64x8( chunks[i + 1] & 4294967295u ) ) )
		sums = sums.add_wrapped( ( std.simd.UInt32x8( __BigWeights, at + 16 ) as std.simd.UInt64x8 ).mul_wrapped( std.simd.UInt64x8( chunks[i + 2] & 4294967295u ) ) )
		others = others.add_wrapped( ( std.simd.UInt32x8( __BigWeights, at + 24 ) as std.simd.UInt64x8 ).mul_wrapped( std.simd.UInt64x8( chunks[i + 3] & 4294967295u ) ) )
		at += 32
		i += 4
	wend
	while i < last
		sums = sums.add_wrapped( ( std.simd.UInt32x8( __BigWeights, at ) as std.simd.UInt64x8 ).mul_wrapped( std.simd.UInt64x8( chunks[i] & 4294967295u ) ) )
		at += 8
		i += 1
	wend
	return sums.add_wrapped( others )
endfunction

' The upper 64 bits of each lane of x times 0xABCC77118461CF, from the 32 bit
' halves of both
function __BigMulHigh( readonly x as std.simd.UInt64x8 ) as std.simd.UInt64x8
	readonly var mask = std.simd.UInt64x8( 4294967295u )
	readonly var factorLow = std.simd.UInt64x8( 293888463u )
	readonly var factorHigh = std.simd.UInt64x8( 11258999u )
	readonly var low = x & mask
	readonly var high = x >> 32
	readonly var first = high.mul_wrapped( factorLow ).add_wrapped( low.mul_wrapped( factorLow ) >> 32 )
	readonly var second = low.mul_wrapped( factorHigh ).add_wrapped( first & mask )
	return high.mul_wrapped( factorHigh ).add_wrapped( first >> 32 ).add_wrapped( second >> 32 )
endfunction

' The decimal limbs of the chunks into out, which has __BigDecimalSizes[n] of
' them for n chunks.  A column's sum is split, eight columns at a time, into
' three digits of its own column and the two above, which leaves a carry that is
' only a few compares and subtractions.  A sum fits in a UInt64 for 83 chunks,
' and above that the rows are added in two parts, each of which fits.
'
' The divisions by 10 ** 8 are multiplications: x / 10 ** 8 is the upper half of
' ( x >> 8 ) * ceil( 2 ** 74 / 390625 ), shifted right by 10, and for the
' quotient q, which is below 2 ** 38, q / 10 ** 8 is
' ( ( q >> 8 ) * ceil( 2 ** 49 / 390625 ) ) >> 49.  Both are exact
function __BigToDecimal( out as MutableView( of UInt64[] ), readonly chunks as UInt64[] )
	readonly var n = chunks.size( )
	var parts = 1
	var rows = n
	if n > 83 then
		parts = 2
		rows = 64
	endif
	readonly var base = std.simd.UInt64x8( 100000000u )
	' The digits that the eight columns below have for this eight and the next
	var below1 = std.simd.UInt64x8( 0u )
	var below2 = std.simd.UInt64x8( 0u )
	var carry = 0u
	var at = 0
	for tile = 0 to ( out.size( ) + 7 ) / 8
		var digit0 = std.simd.UInt64x8( 0u )
		var digit1 = std.simd.UInt64x8( 0u )
		var digit2 = std.simd.UInt64x8( 0u )
		for part = 0 to parts
			var first = 0
			var last = rows
			if part = 1 then
				first = rows
				last = n
			endif
			readonly var sums = __BigTile( tile, chunks, first, last )
			readonly var up = __BigMulHigh( sums >> 8 ) >> 10
			readonly var top = ( up >> 8 ).mul_wrapped( std.simd.UInt64x8( 1441151881u ) ) >> 49
			digit0 = digit0.add_wrapped( sums.sub_wrapped( up.mul_wrapped( base ) ) )
			digit1 = digit1.add_wrapped( up.sub_wrapped( top.mul_wrapped( base ) ) )
			digit2 = digit2.add_wrapped( top )
		next
		readonly var column = digit0.add_wrapped( std.simd.shuffle( below1, digit1, 7, 8, 9, 10, 11, 12, 13, 14 ) ).add_wrapped( std.simd.shuffle( below2, digit2, 6, 7, 8, 9, 10, 11, 12, 13 ) )
		below1 = digit1
		below2 = digit2
		for lane = 0 to std.math.min( 8, out.size( ) - at )
			var value = column[lane] + carry
			carry = 0u
			while value >= __BigTenToThe8
				value -= __BigTenToThe8
				carry += 1u
			wend
			out[at + lane] = value
		next
		at += 8
	next
endfunction

' The eight digits of a number below 10 ** 8, one in each byte with the first in
' the lowest, so that storing it writes them in order on a little endian
' machine.  The number is split into two halves of four digits, those into
' pairs, and those into digits, all halves and pairs at once
function __BigEightDigits( value as UInt64 ) as UInt64
	var x = ( value / 10000u ) | ( ( value % 10000u ) << 32 )
	var q = ( ( x * 10486u ) >> 20 ) & 545460846719u
	x = q | ( ( x - q * 100u ) << 16 )
	q = ( ( x * 103u ) >> 10 ) & 4222189076152335u
	x = q | ( ( x - q * 10u ) << 8 )
	return x | 3472328296227680304u
endfunction

function __BigDigitCount( value as UInt64 ) as Int64
	var digits = 1
	var rest = value
	while rest >= 10u
		rest /= 10u
		digits += 1
	wend
	return digits
endfunction

' The last count digits of value, to the count bytes at at
unsafe function __BigWriteDigits( data as Handle, at as Int64, value as UInt64, count as Int64 )
	var rest = value
	var i = count - 1
	while i >= 0
		std.sys.store( std.sys.offset( data, at + i ), ( rest % 10u + 48u ) as UInt8 )
		rest /= 10u
		i -= 1
	wend
endfunction

' The decimal limbs of count binary limbs from from on, up to 64 of them, into
' out, which has room for __BigMatrixColumns.  Gives how many there are without
' zeros at the top
unsafe function __BigMatrixDecimal( readonly limbs as UInt64[], from as Int64, count as Int64, out as MutableView( of UInt64[] ) ) as Int64
	var chunks as UInt64[const __BigMatrixRows]
	var n = 0
	for i = from to from + count
		chunks[n] = limbs[i] & 4294967295u
		chunks[n + 1] = limbs[i] >> 32
		n += 2
	next
	while n > 0 and chunks[n - 1] = 0u
		n -= 1
	wend
	if n = 0 then
		return 0
	endif
	var used = __BigDecimalSizes[n] as Int64
	__BigToDecimal( out.mutable_view( 0, used ), std.sys.view( UInt64, std.sys.handle_of( chunks ), n ) )
	while out[used - 1] = 0u
		used -= 1
	wend
	return used
endfunction

' Above 64 limbs a number is split at 64 * 2 ** t limbs, both parts are printed,
' and the upper one is multiplied by 2 ** ( 64 * 64 * 2 ** t ) in decimal and
' added to the lower one.  So there is only multiplication, in radix 10 ** 8,
' with Karatsuba's method above this many limbs
const __BigDecimalKaratsubaFrom = 320
' Toom's method with three parts from this many
const __BigDecimalToomFrom = 1600

' Adding and subtracting go eight limbs at a time.  A lane either makes a
' carry, or passes on the one it gets, and one integer addition of those two
' masks finds the carry into every lane at once: bit i of into is the carry into
' lane i, and bit 8 the carry out of the eight

' Adds count decimal limbs of source, from sourceFrom on, into target at at
function __BigDecimalAddAt( target as MutableView( of UInt64[] ), at as Int64, readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	readonly var radix = std.simd.UInt64x8( __BigTenToThe8 )
	readonly var full = std.simd.UInt64x8( __BigTenToThe8 - 1u )
	readonly var one = std.simd.UInt64x8( 1u )
	readonly var none = std.simd.UInt64x8( 0u )
	var carry = 0u
	var i = 0
	while i + 8 <= count
		readonly var sums = std.simd.UInt64x8( target, at + i ).add_wrapped( std.simd.UInt64x8( source, sourceFrom + i ) )
		readonly var makes = std.simd.bits( sums >= radix )
		readonly var passes = std.simd.bits( sums = full )
		readonly var into = ( ( makes << 1 ) | carry ).add_wrapped( passes ) ^ passes
		readonly var values = sums.add_wrapped( std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, none ) )
		std.simd.store( values.sub_wrapped( std.simd.select( values >= radix, radix, none ) ), target, at + i )
		carry = ( into >> 8 ) & 1u
		i += 8
	wend
	while i < count
		var sum = target[at + i] + source[sourceFrom + i] + carry
		carry = 0u
		if sum >= __BigTenToThe8 then
			sum -= __BigTenToThe8
			carry = 1u
		endif
		target[at + i] = sum
		i += 1
	wend
	var k = at + count
	while carry <> 0u
		if target[k] = __BigTenToThe8 - 1u then
			target[k] = 0u
			k += 1
		else
			target[k] += 1u
			carry = 0u
		endif
	wend
endfunction

' Takes count decimal limbs of source from target, which is at least as much.
' A lane that ends below zero has its top bit set
function __BigDecimalSubtractAt( target as MutableView( of UInt64[] ), readonly source, sourceFrom as Int64, count as Int64 )
	readonly var radix = std.simd.UInt64x8( __BigTenToThe8 )
	readonly var one = std.simd.UInt64x8( 1u )
	readonly var none = std.simd.UInt64x8( 0u )
	var borrow = 0u
	var i = 0
	while i + 8 <= count
		readonly var left = std.simd.UInt64x8( target, i )
		readonly var right = std.simd.UInt64x8( source, sourceFrom + i )
		readonly var makes = std.simd.bits( left < right )
		readonly var passes = std.simd.bits( left = right )
		readonly var into = ( ( makes << 1 ) | borrow ).add_wrapped( passes ) ^ passes
		readonly var values = left.sub_wrapped( right ).sub_wrapped( std.simd.select( std.simd.from_bits( std.simd.Booleanx8, into ), one, none ) )
		std.simd.store( values.add_wrapped( std.simd.select( ( values >> 63 ) = one, radix, none ) ), target, i )
		borrow = ( into >> 8 ) & 1u
		i += 8
	wend
	while i < count
		readonly var taken = source[sourceFrom + i] + borrow
		var limb = target[i]
		borrow = 0u
		if limb < taken then
			limb += __BigTenToThe8
			borrow = 1u
		endif
		target[i] = limb - taken
		i += 1
	wend
	while borrow <> 0u
		if target[i] = 0u then
			target[i] = __BigTenToThe8 - 1u
			i += 1
		else
			target[i] -= 1u
			borrow = 0u
		endif
	wend
endfunction

' Stores the eight column sums of a tile at at, up to end
function __BigDecimalStore( readonly sums as std.simd.UInt64x8, result as MutableView( of UInt64[] ), at as Int64, end as Int64 )
	if at + 8 <= end then
		std.simd.store( sums, result, at )
		return
	endif
	for lane = 0 to end - at
		result[at + lane] = sums[lane]
	next
endfunction

' The product of two ranges into the zeros of result at at, the first of them
' the shorter and below __BigDecimalKaratsubaFrom limbs.  The products of a
' column are added up without carrying, which up to 1800 of them can be, 24
' columns at a time in three vectors, and then carried once.  Both sides of each
' product are below 2 ** 32, which the masks say
function __BigDecimalBasic( result as MutableView( of UInt64[] ), at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	' The shorter one with 24 zeros either side, so that no column has to check
	' where it starts or ends
	var padded as UInt64[const __BigDecimalKaratsubaFrom + 48]
	for j = 0 to lhsCount
		padded[24 + j] = lhs[lhsFrom + j]
	next
	readonly var low = std.simd.UInt64x8( 4294967295u )
	readonly var end = at + lhsCount + rhsCount
	var k = 0
	while k < lhsCount + rhsCount - 1
		var first = std.simd.UInt64x8( 0u )
		var second = std.simd.UInt64x8( 0u )
		var third = std.simd.UInt64x8( 0u )
		for i = std.math.max( 0, k - lhsCount + 1 ) to std.math.min( rhsCount, k + 24 )
			readonly var factor = std.simd.UInt64x8( rhs[rhsFrom + i] ) & low
			readonly var from = k - i + 24
			first = first.add_wrapped( ( std.simd.UInt64x8( padded, from ) & low ).mul_wrapped( factor ) )
			second = second.add_wrapped( ( std.simd.UInt64x8( padded, from + 8 ) & low ).mul_wrapped( factor ) )
			third = third.add_wrapped( ( std.simd.UInt64x8( padded, from + 16 ) & low ).mul_wrapped( factor ) )
		next
		__BigDecimalStore( first, result, at + k, end )
		__BigDecimalStore( second, result, at + k + 8, end )
		__BigDecimalStore( third, result, at + k + 16, end )
		k += 24
	wend
	var carry = 0u
	for j = at to end
		readonly var value = result[j] + carry
		result[j] = value % __BigTenToThe8
		carry = value / __BigTenToThe8
	next
endfunction

' Karatsuba's multiplication of two ranges of count limbs, as __BigKaratsuba
function __BigDecimalKaratsuba( readonly result as MutableView( of UInt64[] ), at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, readonly rhs as UInt64[], rhsFrom as Int64, count as Int64 )
	readonly var low = count / 2
	readonly var high = count - low
	__BigDecimalSame( result, at, lhs, lhsFrom, rhs, rhsFrom, low )
	__BigDecimalSame( result, at + 2 * low, lhs, lhsFrom + low, rhs, rhsFrom + low, high )

	var lhsSum = UInt64[high + 1]
	__BigDecimalAddAt( lhsSum.mutable_view( ), 0, lhs, lhsFrom + low, high )
	__BigDecimalAddAt( lhsSum.mutable_view( ), 0, lhs, lhsFrom, low )
	var rhsSum = UInt64[high + 1]
	__BigDecimalAddAt( rhsSum.mutable_view( ), 0, rhs, rhsFrom + low, high )
	__BigDecimalAddAt( rhsSum.mutable_view( ), 0, rhs, rhsFrom, low )

	var middle = UInt64[2 * high + 2]
	__BigDecimalSame( middle.mutable_view( ), 0, lhsSum, 0, rhsSum, 0, high + 1 )
	__BigDecimalSubtractAt( middle.mutable_view( ), result, at, 2 * low )
	__BigDecimalSubtractAt( middle.mutable_view( ), result, at + 2 * low, 2 * high )
	__BigDecimalAddAt( result, at + low, middle, 0, std.math.min( middle.size( ), 2 * count - low ) )
endfunction

' The product of two ranges of count limbs into the zeros of result at at, by
' whichever method is quickest for that many
function __BigDecimalSame( readonly result as MutableView( of UInt64[] ), at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, readonly rhs as UInt64[], rhsFrom as Int64, count as Int64 )
	if count < __BigDecimalKaratsubaFrom then
		__BigDecimalBasic( result, at, lhs, lhsFrom, count, rhs, rhsFrom, count )
	elseif count < __BigDecimalToomFrom then
		__BigDecimalKaratsuba( result, at, lhs, lhsFrom, rhs, rhsFrom, count )
	else
		__BigDecimalToom( result, at, lhs, lhsFrom, rhs, rhsFrom, count, false )
	endif
endfunction

' Toom's method with three parts.  A number a0 + a1 * R + a2 * R ** 2, with R
' being D ** k, is a polynomial in R, and the product of two of them is one of
' degree four.  Its five coefficients follow from its values at 0, 1, -1, 2 and
' infinity, each a product a third of the size, so there are five products in
' place of nine.  Every step of finding the coefficients stays at zero or above,
' so only the value at -1 has a sign

' A number's values at 1, -1 and 2
class __BigDecimalValues
	var one as UInt64[]
	var minus as UInt64[]
	var negative = false
	var two as UInt64[]
endclass

' Whether left is below right, both of count limbs
function __BigDecimalIsBelow( readonly left as UInt64[], readonly right as UInt64[], count as Int64 ) as Boolean
	var i = count - 1
	while i >= 0
		if left[i] <> right[i] then
			return left[i] < right[i]
		endif
		i -= 1
	wend
	return false
endfunction

function __BigDecimalEvaluate( readonly x as UInt64[], from as Int64, k as Int64, top as Int64 ) as __BigDecimalValues
	var values = __BigDecimalValues( )
	var outer = UInt64[k + 1]
	__BigDecimalCopy( outer.mutable_view( ), x, from, k )
	__BigDecimalAddAt( outer.mutable_view( ), 0, x, from + 2 * k, top )
	var middle = UInt64[k + 1]
	__BigDecimalCopy( middle.mutable_view( ), x, from + k, k )

	var one = UInt64[k + 1]
	__BigDecimalCopy( one.mutable_view( ), outer, 0, k + 1 )
	__BigDecimalAddAt( one.mutable_view( ), 0, middle, 0, k + 1 )
	values.one = one

	if __BigDecimalIsBelow( outer, middle, k + 1 ) then
		__BigDecimalSubtractAt( middle.mutable_view( ), outer, 0, k + 1 )
		values.minus = middle
		values.negative = true
	else
		__BigDecimalSubtractAt( outer.mutable_view( ), middle, 0, k + 1 )
		values.minus = outer
	endif

	var two = UInt64[k + 1]
	var carry = 0u
	for i = 0 to k + 1
		var value = carry
		if i < k then
			value += x[from + i] + 2u * x[from + k + i]
		endif
		if i < top then
			value += 4u * x[from + 2 * k + i]
		endif
		carry = value / __BigTenToThe8
		two[i] = value - carry * __BigTenToThe8
	next
	values.two = two
	return values
endfunction

' Half of an even number.  A limb gets half of its own and, when the limb above
' is odd, half of the radix, so no limb waits for another
function __BigDecimalHalve( limbs as MutableView( of UInt64[] ) )
	readonly var size = limbs.size( )
	for i = 0 to size - 1
		limbs[i] = ( limbs[i] >> 1 ) + ( limbs[i + 1] & 1u ) * ( __BigTenToThe8 / 2u )
	next
	if size > 0 then
		limbs[size - 1] >>= 1
	endif
endfunction

' A third of a number that three divides.  The radix is one more than a
' multiple of three, so what the limbs above a limb leave over is the sum of
' their own remainders, and no limb waits for the division of another: eight are
' divided at once.  ( x * 2863311531 ) >> 33 is x / 3 for every x below 2 ** 32
function __BigDecimalThird( limbs as MutableView( of UInt64[] ) )
	readonly var third = std.simd.UInt64x8( 2863311531u )
	readonly var three = std.simd.UInt64x8( 3u )
	readonly var radix = std.simd.UInt64x8( __BigTenToThe8 )
	readonly var none = std.simd.UInt64x8( 0u )
	' What is left over above the limbs still to do
	var remainder = 0u
	var i = limbs.size( )
	while i >= 8
		i -= 8
		readonly var values = std.simd.UInt64x8( limbs, i )
		readonly var own = values.sub_wrapped( ( values.mul_wrapped( third ) >> 33 ).mul_wrapped( three ) )
		' Lane n gets the remainders of the lanes above it
		var above = std.simd.shuffle( own, none, 1, 2, 3, 4, 5, 6, 7, 8 )
		above = above.add_wrapped( std.simd.shuffle( above, none, 1, 2, 3, 4, 5, 6, 7, 8 ) )
		above = above.add_wrapped( std.simd.shuffle( above, none, 2, 3, 4, 5, 6, 7, 8, 9 ) )
		above = above.add_wrapped( std.simd.shuffle( above, none, 4, 5, 6, 7, 8, 9, 10, 11 ) )
		var over = above.add_wrapped( std.simd.UInt64x8( remainder ) )
		' Below 10, so this takes it below 3
		over = over.sub_wrapped( ( over.mul_wrapped( third ) >> 33 ).mul_wrapped( three ) )
		readonly var whole = over.mul_wrapped( radix ).add_wrapped( values )
		std.simd.store( whole.mul_wrapped( third ) >> 33, limbs, i )
		remainder = ( over[0] + own[0] ) % 3u
	wend
	while i > 0
		i -= 1
		readonly var value = remainder * __BigTenToThe8 + limbs[i]
		limbs[i] = value / 3u
		remainder = value % 3u
	wend
endfunction

' Copies count limbs of source, from sourceFrom on, to the start of target
function __BigDecimalCopy( target as MutableView( of UInt64[] ), readonly source as UInt64[], sourceFrom as Int64, count as Int64 )
	for i = 0 to count
		target[i] = source[sourceFrom + i]
	next
endfunction

' The product, or with square the square of the first, whose range the second is
function __BigDecimalToom( readonly result as MutableView( of UInt64[] ), at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, readonly rhs as UInt64[], rhsFrom as Int64, count as Int64, square as Boolean )
	readonly var k = ( count + 2 ) / 3
	readonly var top = count - 2 * k
	readonly var width = 2 * k + 2

	var atZero = UInt64[2 * k]
	var atInfinity = UInt64[2 * top]
	var atOne = UInt64[width]
	var atMinus = UInt64[width]
	var atTwo = UInt64[width]
	var negative = false

	readonly var a = __BigDecimalEvaluate( lhs, lhsFrom, k, top )
	if square then
		__BigDecimalSquareInto( atZero.mutable_view( ), 0, lhs, lhsFrom, k )
		__BigDecimalSquareInto( atInfinity.mutable_view( ), 0, lhs, lhsFrom + 2 * k, top )
		__BigDecimalSquareInto( atOne.mutable_view( ), 0, a.one, 0, k + 1 )
		__BigDecimalSquareInto( atMinus.mutable_view( ), 0, a.minus, 0, k + 1 )
		__BigDecimalSquareInto( atTwo.mutable_view( ), 0, a.two, 0, k + 1 )
	else
		readonly var b = __BigDecimalEvaluate( rhs, rhsFrom, k, top )
		__BigDecimalSame( atZero.mutable_view( ), 0, lhs, lhsFrom, rhs, rhsFrom, k )
		__BigDecimalSame( atInfinity.mutable_view( ), 0, lhs, lhsFrom + 2 * k, rhs, rhsFrom + 2 * k, top )
		__BigDecimalSame( atOne.mutable_view( ), 0, a.one, 0, b.one, 0, k + 1 )
		__BigDecimalSame( atMinus.mutable_view( ), 0, a.minus, 0, b.minus, 0, k + 1 )
		__BigDecimalSame( atTwo.mutable_view( ), 0, a.two, 0, b.two, 0, k + 1 )
		negative = a.negative <> b.negative
	endif

	' odd = c1 + c3 and even = c0 + c2 + c4, half the difference and half the
	' sum of the values at 1 and -1
	var sum = UInt64[width]
	__BigDecimalCopy( sum.mutable_view( ), atOne, 0, width )
	__BigDecimalAddAt( sum.mutable_view( ), 0, atMinus, 0, width )
	var difference = UInt64[width]
	__BigDecimalCopy( difference.mutable_view( ), atOne, 0, width )
	__BigDecimalSubtractAt( difference.mutable_view( ), atMinus, 0, width )
	__BigDecimalHalve( sum.mutable_view( ) )
	__BigDecimalHalve( difference.mutable_view( ) )
	var even = sum
	var odd = difference
	if negative then
		even = difference
		odd = sum
	endif

	' c2 = even - c0 - c4
	__BigDecimalSubtractAt( even.mutable_view( ), atZero, 0, 2 * k )
	__BigDecimalSubtractAt( even.mutable_view( ), atInfinity, 0, 2 * top )

	' ( value at 2 - c0 - 4 c2 - 16 c4 ) / 2 = c1 + 4 c3, so less c1 + c3 it is
	' three times c3
	__BigDecimalSubtractAt( atTwo.mutable_view( ), atZero, 0, 2 * k )
	' less four times c2 + 4 c4
	var scaled = UInt64[width]
	__BigDecimalCopy( scaled.mutable_view( ), atInfinity, 0, 2 * top )
	for times = 0 to 2
		var twice = UInt64[width]
		__BigDecimalCopy( twice.mutable_view( ), scaled, 0, width )
		__BigDecimalAddAt( scaled.mutable_view( ), 0, twice, 0, width )
	next
	__BigDecimalAddAt( scaled.mutable_view( ), 0, even, 0, width )
	for times = 0 to 4
		__BigDecimalSubtractAt( atTwo.mutable_view( ), scaled, 0, width )
	next
	__BigDecimalHalve( atTwo.mutable_view( ) )
	__BigDecimalSubtractAt( atTwo.mutable_view( ), odd, 0, width )
	__BigDecimalThird( atTwo.mutable_view( ) )
	__BigDecimalSubtractAt( odd.mutable_view( ), atTwo, 0, width )

	' The coefficients at their places.  Their limbs beyond the end are zeros
	__BigDecimalAddAt( result, at, atZero, 0, 2 * k )
	__BigDecimalAddAt( result, at + 4 * k, atInfinity, 0, 2 * top )
	__BigDecimalAddAt( result, at + k, odd, 0, std.math.min( width, 2 * count - k ) )
	__BigDecimalAddAt( result, at + 2 * k, even, 0, std.math.min( width, 2 * count - 2 * k ) )
	__BigDecimalAddAt( result, at + 3 * k, atTwo, 0, std.math.min( width, 2 * count - 3 * k ) )
endfunction

' Which lane each lane of a vector is
function __BigBuildLanes( ) as UInt64[]
	var lanes = UInt64[8]
	for i = 0 to 8
		lanes[i] = i as UInt64
	next
	return lanes
endfunction

const __BigLanes = __BigBuildLanes( )

' The square of count limbs from from on into the zeros of result at at, below
' __BigDecimalKaratsubaFrom limbs.  Column k is twice the products x[i] * x[k - i]
' with i below k - i, and the square of x[k / 2], so only half the rows are
' needed.  Those near the middle of a tile count in some lanes only
function __BigDecimalSquareBasic( result as MutableView( of UInt64[] ), at as Int64, readonly x as UInt64[], from as Int64, count as Int64 )
	var padded as UInt64[const __BigDecimalKaratsubaFrom + 48]
	for j = 0 to count
		padded[24 + j] = x[from + j]
	next
	readonly var low = std.simd.UInt64x8( 4294967295u )
	readonly var none = std.simd.UInt64x8( 0u )
	readonly var lanes = std.simd.UInt64x8( __BigLanes, 0 )
	readonly var end = at + 2 * count
	var k = 0
	while k < 2 * count - 1
		var first = none
		var second = none
		var third = none
		var firstSquare = none
		var secondSquare = none
		var thirdSquare = none
		var i = std.math.max( 0, k - count + 1 )
		' Rows below the middle of every column of the tile
		while 2 * i < k
			readonly var factor = std.simd.UInt64x8( x[from + i] ) & low
			readonly var j = k - i + 24
			first = first.add_wrapped( ( std.simd.UInt64x8( padded, j ) & low ).mul_wrapped( factor ) )
			second = second.add_wrapped( ( std.simd.UInt64x8( padded, j + 8 ) & low ).mul_wrapped( factor ) )
			third = third.add_wrapped( ( std.simd.UInt64x8( padded, j + 16 ) & low ).mul_wrapped( factor ) )
			i += 1
		wend
		' Rows at the middle of some column: lane n of the vector at offset t is
		' column k + t + n, which counts row i twice when 2 * i < k + t + n, and
		' once when they are equal
		while i < count and 2 * i <= k + 23
			readonly var factor = std.simd.UInt64x8( x[from + i] ) & low
			readonly var j = k - i + 24
			readonly var middle = 2 * i - k
			readonly var one = ( std.simd.UInt64x8( padded, j ) & low ).mul_wrapped( factor )
			readonly var two = ( std.simd.UInt64x8( padded, j + 8 ) & low ).mul_wrapped( factor )
			readonly var three = ( std.simd.UInt64x8( padded, j + 16 ) & low ).mul_wrapped( factor )
			readonly var column0 = lanes
			readonly var column1 = lanes.add_wrapped( std.simd.UInt64x8( 8u ) )
			readonly var column2 = lanes.add_wrapped( std.simd.UInt64x8( 16u ) )
			if middle >= 0 then
				readonly var here = std.simd.UInt64x8( middle as UInt64 )
				first = first.add_wrapped( std.simd.select( column0 > here, one, none ) )
				second = second.add_wrapped( std.simd.select( column1 > here, two, none ) )
				third = third.add_wrapped( std.simd.select( column2 > here, three, none ) )
				firstSquare = firstSquare.add_wrapped( std.simd.select( column0 = here, one, none ) )
				secondSquare = secondSquare.add_wrapped( std.simd.select( column1 = here, two, none ) )
				thirdSquare = thirdSquare.add_wrapped( std.simd.select( column2 = here, three, none ) )
			endif
			i += 1
		wend
		__BigDecimalStore( first.add_wrapped( first ).add_wrapped( firstSquare ), result, at + k, end )
		__BigDecimalStore( second.add_wrapped( second ).add_wrapped( secondSquare ), result, at + k + 8, end )
		__BigDecimalStore( third.add_wrapped( third ).add_wrapped( thirdSquare ), result, at + k + 16, end )
		k += 24
	wend
	var carry = 0u
	for j = at to end
		readonly var value = result[j] + carry
		result[j] = value % __BigTenToThe8
		carry = value / __BigTenToThe8
	next
endfunction

' The square of count limbs into the zeros of result at at
function __BigDecimalSquareInto( readonly result as MutableView( of UInt64[] ), at as Int64, readonly x as UInt64[], from as Int64, count as Int64 )
	if count < __BigDecimalKaratsubaFrom then
		__BigDecimalSquareBasic( result, at, x, from, count )
		return
	endif
	if count >= __BigDecimalToomFrom then
		__BigDecimalToom( result, at, x, from, x, from, count, true )
		return
	endif
	' Karatsuba's method, with three squares
	readonly var low = count / 2
	readonly var high = count - low
	__BigDecimalSquareInto( result, at, x, from, low )
	__BigDecimalSquareInto( result, at + 2 * low, x, from + low, high )
	var sum = UInt64[high + 1]
	__BigDecimalAddAt( sum.mutable_view( ), 0, x, from + low, high )
	__BigDecimalAddAt( sum.mutable_view( ), 0, x, from, low )
	var middle = UInt64[2 * high + 2]
	__BigDecimalSquareInto( middle.mutable_view( ), 0, sum, 0, high + 1 )
	__BigDecimalSubtractAt( middle.mutable_view( ), result, at, 2 * low )
	__BigDecimalSubtractAt( middle.mutable_view( ), result, at + 2 * low, 2 * high )
	__BigDecimalAddAt( result, at + low, middle, 0, std.math.min( middle.size( ), 2 * count - low ) )
endfunction

' The product of two ranges, neither empty, into the zeros of result at at, the
' longer one in pieces the size of the shorter one
function __BigDecimalMultiplyInto( readonly result as MutableView( of UInt64[] ), at as Int64, readonly lhs as UInt64[], lhsFrom as Int64, lhsCount as Int64, readonly rhs as UInt64[], rhsFrom as Int64, rhsCount as Int64 )
	if lhsCount > rhsCount then
		__BigDecimalMultiplyInto( result, at, rhs, rhsFrom, rhsCount, lhs, lhsFrom, lhsCount )
		return
	endif
	if lhsCount < __BigDecimalKaratsubaFrom then
		__BigDecimalBasic( result, at, lhs, lhsFrom, lhsCount, rhs, rhsFrom, rhsCount )
		return
	endif
	var done = 0
	while done < rhsCount
		readonly var size = std.math.min( lhsCount, rhsCount - done )
		var piece = UInt64[lhsCount + size]
		if size = lhsCount then
			__BigDecimalSame( piece.mutable_view( ), 0, lhs, lhsFrom, rhs, rhsFrom + done, size )
		else
			__BigDecimalMultiplyInto( piece.mutable_view( ), 0, lhs, lhsFrom, lhsCount, rhs, rhsFrom + done, size )
		endif
		__BigDecimalAddAt( result, at + done, piece, 0, piece.size( ) )
		done += size
	wend
endfunction

' The product of two numbers in decimal limbs, with room limbs to spare
function __BigDecimalMultiply( readonly lhs as UInt64[], readonly rhs as UInt64[], room as Int64 ) as UInt64[]
	var result = UInt64[lhs.size( ) + rhs.size( ) + room]
	__BigDecimalMultiplyInto( result.mutable_view( ), 0, lhs, 0, lhs.size( ), rhs, 0, rhs.size( ) )
	return result
endfunction

' Takes the zeros off the top
function __BigDecimalTrim( limbs as UInt64[] mutable )
	while limbs.size( ) > 0 and limbs[limbs.size( ) - 1] = 0u
		_ = limbs.pop( )
	wend
endfunction

' The decimal limbs of 2 ** 4096, which is where the first split is
function __BigBuildPower( ) as UInt64[]
	var power as UInt64[]
	power.append( 1u )
	for i = 0 to 4096
		var carry = 0u
		for j = 0 to power.size( )
			readonly var value = power[j] * 2u + carry
			power[j] = value % __BigTenToThe8
			carry = value / __BigTenToThe8
		next
		if carry <> 0u then
			power.append( carry )
		endif
	next
	return power
endfunction

const __BigPower4096 = __BigBuildPower( )

' The decimal limbs of count binary limbs from from on.  powers[t] is
' 2 ** ( 4096 * 2 ** t ) in decimal limbs
unsafe function __BigDecimalOf( readonly limbs as UInt64[], from as Int64, count as Int64, readonly powers as UInt64[][] ) as UInt64[]
	if count <= 64 then
		var out = UInt64[__BigMatrixColumns]
		readonly var used = __BigMatrixDecimal( limbs, from, count, out.mutable_view( ) )
		while out.size( ) > used
			_ = out.pop( )
		wend
		return out
	endif
	var t = 0
	while ( 128 << t ) < count
		t += 1
	wend
	readonly var split = 64 << t
	var low = __BigDecimalOf( limbs, from, split, powers )
	readonly var high = __BigDecimalOf( limbs, from + split, count - split, powers )
	if high.size( ) = 0 then
		return low
	endif
	var result = __BigDecimalMultiply( high, powers[t], 1 )
	__BigDecimalAddAt( result.mutable_view( ), 0, low, 0, low.size( ) )
	__BigDecimalTrim( result )
	return result
endfunction

' Reading.  The digits are first put into chunks of 19, each a UInt64, and a
' long number is split into two runs of chunks: its value is
' high * 10 ** s + low, s being the digits of the low run, which is
' ( ( high * 5 ** s ) << s ) + low.  So only multiplying is needed, and by a
' number 30% shorter than 10 ** s.  The powers of 5 that are needed come by
' squaring this one, of this many chunks
const __BigParseSplitFrom = 128
' Up to this many chunks are read one at a time, which is quicker than splitting
' while the multiply is what it is.  A faster multiply pays sooner
function __BigParseCutoff( ) as Int64
	if std.target.has( "avx512ifma" ) then
		return 256
	elseif std.target.arch = "x86_64" and std.target.has( "adx" ) then
		return 256
	endif
	return 1024
endfunction

const __BigParseBasicUpTo = __BigParseCutoff( )
' 5 ** 19, the largest power of 5 to the 19 that a limb holds
const __BigFiveTo19 = 19073486328125u

' 5 ** ( 19 * __BigParseSplitFrom ), which is where the first power is
function __BigBuildParsePower( ) as UInt64[]
	var power as UInt64[]
	power.append( 1u )
	for i = 0 to __BigParseSplitFrom
		var carry = 0u
		for j = 0 to power.size( )
			readonly var product = power[j].mul_carrying( __BigFiveTo19, 0u, carry )
			power[j] = product.value
			carry = product.carry
		next
		if carry <> 0u then
			power.append( carry )
		endif
	next
	return power
endfunction

const __BigParsePower = __BigBuildParsePower( )

' The value of count chunks from from on, lowest first, one chunk at a time
function __BigParseBasic( readonly chunks as UInt64[], from as Int64, count as Int64 ) as UInt64[]
	' Each chunk adds at most one limb
	var result = UInt64[count]
	var used = 0
	var i = count - 1
	while i >= 0
		readonly var carry = __BigMultiplyAdd( result.mutable_view( 0, used ), 10000000000000000000u, chunks[from + i] )
		if carry <> 0u then
			result[used] = carry
			used += 1
		endif
		i -= 1
	wend
	while result.size( ) > used
		_ = result.pop( )
	wend
	return result
endfunction

' The value of count chunks from from on.  powers[t] is
' 5 ** ( 19 * __BigParseSplitFrom * 2 ** t )
unsafe function __BigParseOf( readonly chunks as UInt64[], from as Int64, count as Int64, readonly powers as UInt64[][] ) as UInt64[]
	if count <= __BigParseBasicUpTo then
		return __BigParseBasic( chunks, from, count )
	endif
	var t = 0
	while ( ( __BigParseSplitFrom * 2 ) << t ) < count
		t += 1
	wend
	readonly var split = __BigParseSplitFrom << t
	readonly var low = __BigParseOf( chunks, from, split, powers )
	readonly var high = __BigParseOf( chunks, from + split, count - split, powers )
	if high.size( ) = 0 then
		return low
	endif

	var product = UInt64[high.size( ) + powers[t].size( )]
	readonly var length = __BigMultiply( std.sys.handle_to( product ), high, powers[t] )
	' Shifted left by the digits of the low run, which the low run is below
	readonly var shift = split * 19
	readonly var whole = shift / 64
	readonly var bits = shift % 64
	var result = UInt64[length + whole + 2]
	for i = 0 to length
		result[i + whole] |= product[i] << bits
		if bits <> 0 then
			result[i + whole + 1] = product[i] >> ( 64 - bits )
		endif
	next
	__BigAddAt( result.mutable_view( ), 0, low, 0, low.size( ) )
	while result.size( ) > 0 and result[result.size( ) - 1] = 0u
		_ = result.pop( )
	wend
	return result
endfunction

' The value of the chunks, lowest first
unsafe function __BigParse( readonly chunks as UInt64[] ) as UInt64[]
	var powers as UInt64[][]
	if chunks.size( ) > __BigParseBasicUpTo then
		var first = UInt64[__BigParsePower.size( )]
		for i = 0 to first.size( )
			first[i] = __BigParsePower[i]
		next
		powers.append( first )
		while ( __BigParseSplitFrom << powers.size( ) ) < chunks.size( )
			readonly var last = powers.size( ) - 1
			var square = UInt64[2 * powers[last].size( )]
			__BigSquareInto( std.sys.handle_to( square ), 0, powers[last], 0, powers[last].size( ) )
			while square[square.size( ) - 1] = 0u
				_ = square.pop( )
			wend
			powers.append( square )
		wend
	endif
	return __BigParseOf( chunks, 0, chunks.size( ), powers )
endfunction

' A number's decimal digits, ready to be written: used limbs of width digits
' each, lowest first, of which only the top one can be short
class __BigDecimalText
	var limbs as UInt64[]
	var used = 0
	' 8 for limbs of radix 10 ** 8, or 19
	var width = 8
	var negative = false

	' How many characters there are
	function size( ) as Int64
		var sign = 0
		if negative then
			sign = 1
		endif
		return sign + __BigDigitCount( limbs[used - 1] ) + ( used - 1 ) * width
	endfunction

	' Writes size( ) bytes at data
	unsafe function write( data as Handle )
		var at = 0
		if negative then
			std.sys.store( data, 45 as UInt8 )
			at = 1
		endif
		readonly var head = __BigDigitCount( limbs[used - 1] )
		__BigWriteDigits( data, at, limbs[used - 1], head )
		at += head
		var k = used - 2
		if width = 8 then
			while k >= 0
				std.sys.store( std.sys.offset( data, at ), __BigEightDigits( limbs[k] ) )
				at += 8
				k -= 1
			wend
			return
		endif
		while k >= 0
			readonly var part = limbs[k]
			__BigWriteDigits( data, at, part / 10000000000000000u, 3 )
			std.sys.store( std.sys.offset( data, at + 3 ), __BigEightDigits( part / __BigTenToThe8 % __BigTenToThe8 ) )
			std.sys.store( std.sys.offset( data, at + 11 ), __BigEightDigits( part % __BigTenToThe8 ) )
			at += 19
			k -= 1
		wend
	endfunction
endclass

namespace std
	' What BigInt.div_rem gives
	class DivRem( of T )
		var quotient as T
		var remainder as T
	endclass

	' It is 16 bytes.  A number of one limb is in the object, and a longer one on
	' the heap, which only this object has, so it can go to another task
	class BigInt unsafe sendable
		' How many limbs the magnitude has, negated for a negative number
		private var count = 0 as Int32
		' How many limbs there is room for on the heap, 0 when the number is in
		' the object, as it always is with less than two
		private var room = 0 as Int32
		private var store as __BigStore

		function BigInt( )
		endfunction

		unsafe function BigInt( of T )( readonly value as T ) where __IsBigSource( T )
			var rest = 0 as UInt128
			var minus = false
			if T is UInt128 then
				rest = value as UInt128
			else
				readonly var wide = value as Int128
				minus = wide < ( 0 as Int128 )
				if minus then
					' The lowest value has no positive Int128, but wide + 1 does
					rest = ( -( wide + ( 1 as Int128 ) ) ) as UInt128 + ( 1 as UInt128 )
				else
					rest = wide as UInt128
				endif
			endif
			var limbs as UInt64[const 2]
			limbs[0] = UInt64.from_wrapped( rest )
			limbs[1] = UInt64.from_wrapped( rest >> 64 )
			var length = 0
			if limbs[1] <> 0u then
				length = 2
			elseif limbs[0] <> 0u then
				length = 1
			endif
			__Finish( std.sys.handle_to( limbs ), length, minus )
		endfunction

		unsafe function BigInt( readonly other as std.BigInt )
			count = other.count
			if other.room = 0 then
				store.inline[0] = other.store.inline[0]
				return
			endif
			readonly var data = __Allocate( other.__Size( ) )
			copy_to_handle( std.sys.view( UInt64, other.store.heap.data( ), other.__Size( ) ), data )
		endfunction

		unsafe function ~BigInt( )
			if room <> 0 then
				__Free( store.heap.data( ) )
			endif
		endfunction

		' How many limbs the magnitude has
		function __Size( ) as Int64
			if count < 0 then
				return -( count as Int64 )
			endif
			return count as Int64
		endfunction

		' Where the limbs are, until the number changes or ends
		unsafe function __Data( ) as Handle
			if room = 0 then
				return std.sys.handle_of( store.inline )
			endif
			return store.heap.data( )
		endfunction

		private unsafe function __Limb( at as Int64 ) as UInt64
			return std.sys.view( UInt64, __Data( ), __Size( ) )[at]
		endfunction

		' Room on the heap for capacity limbs, of an object that has none there
		private unsafe function __Allocate( capacity as Int64 ) as Handle
			pre( capacity <= Int32.Max as Int64, "the BigInt is too large" )
			readonly var data = __Malloc( capacity as UInt64 * 8u )
			if is_null( data ) then
				precondition_violation( "out of memory" )
			endif
			store.heap.set_data( data )
			room = capacity as Int32
			return data
		endfunction

		' Where to work out a result of up to capacity limbs, in a new number.
		' One that is short is worked out in scratch, as it may fit in the object
		private unsafe function __Output( capacity as Int64, scratch as UInt64[const __BigScratch] mutable ) as Handle
			if capacity <= __BigScratch then
				return std.sys.handle_to( scratch )
			endif
			return __Allocate( capacity )
		endfunction

		' Makes this the number whose magnitude is the first length limbs at
		' data, which is what __Output gave, or memory of its own
		private unsafe function __Finish( data as Handle, length as Int64, minus as Boolean )
			if length <= 1 then
				var limb = 0u
				if length = 1 then
					limb = std.sys.view( UInt64, data, 1 )[0]
				endif
				if room <> 0 then
					__Free( store.heap.data( ) )
					room = 0
				endif
				store.inline[0] = limb
			elseif room = 0 then
				readonly var heap = __Allocate( length )
				copy_to_handle( std.sys.view( UInt64, data, length ), heap )
			endif
			count = length as Int32
			if minus then
				count = -count
			endif
		endfunction

		' Room for capacity limbs on the heap, for a number that is already there.
		' It grows by at least half, so that adding to a total over and over does
		' not move it each time
		private unsafe function __Reserve( capacity as Int64 )
			pre( capacity <= Int32.Max as Int64, "the BigInt is too large" )
			if capacity <= room then
				return
			endif
			readonly var larger = std.math.max( capacity, std.math.min( room as Int64 + room as Int64 / 2, Int32.Max as Int64 ) )
			readonly var old = store.heap.data( )
			readonly var data = __Allocate( larger )
			copy_to_handle( std.sys.view( UInt64, old, __Size( ) ), data )
			__Free( old )
		endfunction

		' The in place forms of add, subtract and multiply.  Each is false, having
		' changed nothing, when the result has to be a new number.  other is never
		' self: the compiler gives an operator a copy when both sides are the same

		unsafe function __TryAddInPlace( readonly other as std.BigInt, other_negative as Boolean ) as Boolean
			if room = 0 then
				return false
			endif
			readonly var minus = count < 0
			if minus = other_negative then
				readonly var size = __Size( )
				readonly var capacity = std.math.max( size, other.__Size( ) ) + 1
				__Reserve( capacity )
				var limbs = std.sys.mutable_view( UInt64, store.heap.data( ), capacity )
				for i = size to capacity
					limbs[i] = 0u
				next
				__BigAddAt( limbs, 0, std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), 0, other.__Size( ) )
				__Finish( store.heap.data( ), __BigLength( std.sys.view( UInt64, store.heap.data( ), capacity ), capacity ), minus )
				return true
			endif
			' The larger magnitude is taken from, so it has to be this one
			if __BigCompare( std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) ) < 0 then
				return false
			endif
			readonly var size = __Size( )
			__BigSubtractAt( std.sys.mutable_view( UInt64, store.heap.data( ), size ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), 0, other.__Size( ) )
			readonly var length = __BigLength( std.sys.view( UInt64, store.heap.data( ), size ), size )
			__Finish( store.heap.data( ), length, minus and length > 0 )
			return true
		endfunction

		' Only for a factor of one limb, as a longer one cannot be done in place
		unsafe function __TryMultiplyInPlace( readonly other as std.BigInt ) as Boolean
			if room = 0 or other.__Size( ) <> 1 then
				return false
			endif
			readonly var minus = ( count < 0 ) <> ( other.count < 0 )
			readonly var factor = other.__Limb( 0 )
			readonly var size = __Size( )
			__Reserve( size + 1 )
			readonly var carry = __BigMultiplyAdd( std.sys.mutable_view( UInt64, store.heap.data( ), size ), factor, 0u )
			var length = size
			if carry <> 0u then
				var limbs = std.sys.mutable_view( UInt64, store.heap.data( ), size + 1 )
				limbs[size] = carry
				length += 1
			endif
			__Finish( store.heap.data( ), length, minus )
			return true
		endfunction

		function is_positive( ) as Boolean
			return count > 0
		endfunction

		function is_negative( ) as Boolean
			return count < 0
		endfunction

		' -1, 0 or 1 as the number is negative, zero or positive
		function signum( ) as std.BigInt
			if count < 0 then
				return std.BigInt( -1 )
			elseif count > 0 then
				return std.BigInt( 1 )
			endif
			return std.BigInt( )
		endfunction

		function abs( ) as std.BigInt
			var result = std.BigInt( self )
			if result.count < 0 then
				result.count = -result.count
			endif
			return result
		endfunction

		' The distance between two numbers
		function abs_diff( readonly other as std.BigInt ) as std.BigInt
			var result = __Plus( other, not other.is_negative( ) )
			if result.count < 0 then
				result.count = -result.count
			endif
			return result
		endfunction

		' To the power of exponent, which is not negative.  0 ** 0 is 1
		function pow( exponent as Int64 ) as std.BigInt
			pre( exponent >= 0, "negative exponent" )
			var result = std.BigInt( 1 )
			var power = std.BigInt( self )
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
		unsafe function div_euclid( readonly other as std.BigInt ) as std.BigInt
			pre( other.signum( ) <> 0, "division by zero" )
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			if remainder.is_negative( ) then
				if other.is_negative( ) then
					return quotient.__Add( std.BigInt( 1 ) )
				endif
				return quotient.__Subtract( std.BigInt( 1 ) )
			endif
			return quotient
		endfunction

		unsafe function rem_euclid( readonly other as std.BigInt ) as std.BigInt
			pre( other.signum( ) <> 0, "division by zero" )
			readonly var remainder = __Remainder( other )
			if remainder.is_negative( ) then
				if other.is_negative( ) then
					return remainder.__Subtract( other )
				endif
				return remainder.__Add( other )
			endif
			return remainder
		endfunction

		' The quotient of /, and the remainder of %, from one division
		unsafe function div_rem( readonly other as std.BigInt ) as std.DivRem( of std.BigInt )
			pre( other.count <> 0, "division by zero" )
			var result as std.DivRem( of std.BigInt )
			__DivideInto( other, result.quotient, result.remainder )
			return result
		endfunction

		unsafe function div_rem( of T )( readonly other as T ) as std.DivRem( of std.BigInt ) where __IsBigSource( T )
			return div_rem( std.BigInt( other ) )
		endfunction

		' Nothing when other is zero
		function try_div( readonly other as std.BigInt ) as Optional( of std.BigInt )
			if other.count = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( __Divide( other ) )
		endfunction

		' Nothing when other is zero
		function try_rem( readonly other as std.BigInt ) as Optional( of std.BigInt )
			if other.count = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( __Remainder( other ) )
		endfunction

		' Nothing when other is zero
		function try_div_euclid( readonly other as std.BigInt ) as Optional( of std.BigInt )
			if other.count = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( div_euclid( other ) )
		endfunction

		' Nothing when other is zero
		function try_rem_euclid( readonly other as std.BigInt ) as Optional( of std.BigInt )
			if other.count = 0 then
				return Optional( of std.BigInt )( )
			endif
			return std.some( rem_euclid( other ) )
		endfunction

		unsafe function div_euclid( of T )( readonly other as T ) as std.BigInt where __IsBigSource( T )
			return div_euclid( std.BigInt( other ) )
		endfunction

		unsafe function rem_euclid( of T )( readonly other as T ) as std.BigInt where __IsBigSource( T )
			return rem_euclid( std.BigInt( other ) )
		endfunction

		function try_div( of T )( readonly other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_div( std.BigInt( other ) )
		endfunction

		function try_rem( of T )( readonly other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_rem( std.BigInt( other ) )
		endfunction

		function try_div_euclid( of T )( readonly other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_div_euclid( std.BigInt( other ) )
		endfunction

		function try_rem_euclid( of T )( readonly other as T ) as Optional( of std.BigInt ) where __IsBigSource( T )
			return try_rem_euclid( std.BigInt( other ) )
		endfunction

		' How many bits are 1.  A negative number has them without end, so it is a
		' precondition violation
		unsafe function count_ones( ) as Int64
			pre( count >= 0, "a negative BigInt has 1 bits without end" )
			var total = 0
			for i = 0 to __Size( )
				total += __Limb( i ).count_ones( ) as Int64
			next
			return total
		endfunction

		' How many bits are 0 below the lowest 1.  Zero has no 1, so it is a
		' precondition violation
		unsafe function count_trailing_zeros( ) as Int64
			pre( count <> 0, "zero has 0 bits without end" )
			var at = 0
			while __Limb( at ) = 0u
				at += 1
			wend
			return at * 64 + __Limb( at ).count_trailing_zeros( ) as Int64
		endfunction

		' The logarithm of base 2, rounded down, which is the position of the
		' highest 1 bit.  A number that is not more than 0 is a precondition
		' violation
		unsafe function ilog2( ) as Int64
			pre( count > 0, "ilog2 needs a number more than 0" )
			readonly var top = __Size( ) - 1
			return top * 64 + 63 - __Limb( top ).count_leading_zeros( ) as Int64
		endfunction

		' Nothing when the number is not more than 0
		unsafe function try_ilog2( ) as Optional( of Int64 )
			if count <= 0 then
				return Optional( of Int64 )( )
			endif
			return std.some( ilog2( ) )
		endfunction

		unsafe function is_power_of_two( ) as Boolean
			if count <= 0 then
				return false
			endif
			readonly var top = __Size( ) - 1
			for i = 0 to top
				if __Limb( i ) <> 0u then
					return false
				endif
			next
			return __Limb( top ).is_power_of_two( )
		endfunction

		' The smallest power of 2 that is not less, which is 1 for any number
		' below 1
		unsafe function next_power_of_two( ) as std.BigInt
			if count <= 0 then
				return std.BigInt( 1 )
			endif
			var bits = ilog2( )
			if not is_power_of_two( ) then
				bits += 1
			endif
			return std.BigInt( 1 ).__ShiftLeft( bits )
		endfunction

		unsafe function __ShiftLeft( bits as Int64 ) as std.BigInt
			pre( bits >= 0, "negative shift count" )
			var result as std.BigInt
			if count = 0 then
				return result
			endif
			var scratch as UInt64[const __BigScratch]
			readonly var capacity = __Size( ) + ( bits >> 6 ) + 1
			readonly var data = result.__Output( capacity, scratch )
			readonly var length = __BigShiftLeft( std.sys.mutable_view( UInt64, data, capacity ), std.sys.view( UInt64, __Data( ), __Size( ) ), bits )
			result.__Finish( data, length, count < 0 )
			return result
		endfunction

		' Rounds down, as for the other integers
		unsafe function __ShiftRight( bits as Int64 ) as std.BigInt
			pre( bits >= 0, "negative shift count" )
			var lost = false
			var result as std.BigInt
			var scratch as UInt64[const __BigScratch]
			' With a limb for rounding a negative number down
			readonly var capacity = __Size( ) - std.math.min( bits >> 6, __Size( ) ) + 1
			readonly var data = result.__Output( capacity, scratch )
			var length = __BigShiftRight( std.sys.mutable_view( UInt64, data, capacity ), std.sys.view( UInt64, __Data( ), __Size( ) ), bits, lost )
			if count < 0 and lost then
				length = __BigIncrement( std.sys.mutable_view( UInt64, data, capacity ), length )
			endif
			result.__Finish( data, length, count < 0 )
			return result
		endfunction

		unsafe function __And( readonly other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( __Size( ), other.__Size( ) ) + 1
			var bits = UInt64[size]
			__BigToBits( bits.mutable_view( ), std.sys.view( UInt64, __Data( ), __Size( ) ), count < 0 )
			var more = UInt64[size]
			__BigToBits( more.mutable_view( ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), other.count < 0 )
			for i = 0 to size
				bits[i] = bits[i] & more[i]
			next
			return __FromBits( bits )
		endfunction

		unsafe function __Or( readonly other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( __Size( ), other.__Size( ) ) + 1
			var bits = UInt64[size]
			__BigToBits( bits.mutable_view( ), std.sys.view( UInt64, __Data( ), __Size( ) ), count < 0 )
			var more = UInt64[size]
			__BigToBits( more.mutable_view( ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), other.count < 0 )
			for i = 0 to size
				bits[i] = bits[i] | more[i]
			next
			return __FromBits( bits )
		endfunction

		unsafe function __Xor( readonly other as std.BigInt ) as std.BigInt
			' A limb more than either has, which is only the sign
			readonly var size = std.math.max( __Size( ), other.__Size( ) ) + 1
			var bits = UInt64[size]
			__BigToBits( bits.mutable_view( ), std.sys.view( UInt64, __Data( ), __Size( ) ), count < 0 )
			var more = UInt64[size]
			__BigToBits( more.mutable_view( ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), other.count < 0 )
			for i = 0 to size
				bits[i] = bits[i] ^ more[i]
			next
			return __FromBits( bits )
		endfunction

		' ( self ** exponent ) rem_euclid modulus, without making the whole power.
		' exponent cannot be negative, and modulus has to be more than zero
		unsafe function pow_mod( readonly exponent as std.BigInt, readonly modulus as std.BigInt ) as std.BigInt
			pre( not exponent.is_negative( ), "negative exponent" )
			pre( modulus.is_positive( ), "the modulus must be more than zero" )
			if ( modulus.__Limb( 0 ) & 1u ) <> 0u and exponent.count <> 0 then
				return __PowModOdd( exponent, modulus )
			endif
			' 0 when modulus is 1
			var result = std.BigInt( 1 ).__Remainder( modulus )
			readonly var base = rem_euclid( modulus )
			' From the highest bit of the exponent down
			var limb = exponent.__Size( ) - 1
			while limb >= 0
				var bit = 63
				while bit >= 0
					result = result.__Multiply( result ).__Remainder( modulus )
					if ( ( exponent.__Limb( limb ) >> bit ) & 1u ) <> 0u then
						result = result.__Multiply( base ).__Remainder( modulus )
					endif
					bit -= 1
				wend
				limb -= 1
			wend
			return result
		endfunction

		' The limbs of this, which is from 0 up to 2 ** ( 64 * size ), with zeros
		' above them
		private unsafe function __Padded( size as Int64 ) as UInt64[]
			var limbs = UInt64[size]
			for i = 0 to __Size( )
				limbs[i] = __Limb( i )
			next
			return limbs
		endfunction

		' pow_mod for an odd modulus and an exponent that is more than zero, with
		' a sliding window over the exponent
		private unsafe function __PowModOdd( readonly exponent as std.BigInt, readonly modulus as std.BigInt ) as std.BigInt
			readonly var size = modulus.__Size( )
			readonly var limbs = modulus.__Padded( size )
			readonly var factor = __BigMontgomeryFactor( limbs[0] )
			var product = UInt64[2 * size]

			var top = exponent.__Size( ) - 1
			readonly var bits = top * 64 + 64 - exponent.__Limb( top ).count_leading_zeros( ) as Int64
			readonly var window = __BigWindow( bits )

			' The odd powers of the base up to 2 ** window - 1, one after another
			var x = rem_euclid( modulus ).__ShiftLeft( 64 * size ).__Remainder( modulus ).__Padded( size )
			var powers = UInt64[( 1 << ( window - 1 ) ) * size]
			for i = 0 to size
				powers[i] = x[i]
			next
			if window > 1 then
				__BigMontgomerySquare( x, product, limbs, factor )
				var next_power = UInt64[size]
				for i = 0 to size
					next_power[i] = powers[i]
				next
				for k = 1 to 1 << ( window - 1 )
					__BigMontgomeryMultiply( next_power, x, 0, product, limbs, factor )
					for i = 0 to size
						powers[k * size + i] = next_power[i]
					next
				next
			endif

			' One, which is R % modulus
			x = std.BigInt( 1 ).__ShiftLeft( 64 * size ).__Remainder( modulus ).__Padded( size )
			var at = bits - 1
			while at >= 0
				if ( ( exponent.__Limb( at >> 6 ) >> ( at & 63 ) ) & 1u ) = 0u then
					__BigMontgomerySquare( x, product, limbs, factor )
					at -= 1
					continue
				endif
				' The longest run of up to window bits from here that ends in a 1
				var low = std.math.max( at - window + 1, 0 )
				while ( ( exponent.__Limb( low >> 6 ) >> ( low & 63 ) ) & 1u ) = 0u
					low += 1
				wend
				var value = 0
				while at >= low
					value = value * 2 + ( ( exponent.__Limb( at >> 6 ) >> ( at & 63 ) ) & 1u ) as Int64
					__BigMontgomerySquare( x, product, limbs, factor )
					at -= 1
				wend
				__BigMontgomeryMultiply( x, powers, value / 2 * size, product, limbs, factor )
			wend

			' Dividing by R once more gives the number itself
			for i = 0 to 2 * size
				product[i] = 0u
			next
			for i = 0 to size
				product[i] = x[i]
			next
			__BigReduce( x.mutable_view( ), product, limbs, factor )
			var result as std.BigInt
			result.__Finish( std.sys.handle_to( x ), __BigLength( x, size ), false )
			return result
		endfunction

		function pow_mod( of E, M )( readonly exponent as E, readonly modulus as M ) as std.BigInt where __IsBigSource( E ) and __IsBigSource( M )
			return pow_mod( std.BigInt( exponent ), std.BigInt( modulus ) )
		endfunction

		function pow_mod( of E )( readonly exponent as E, readonly modulus as std.BigInt ) as std.BigInt where __IsBigSource( E )
			return pow_mod( std.BigInt( exponent ), modulus )
		endfunction

		function pow_mod( of M )( readonly exponent as std.BigInt, readonly modulus as M ) as std.BigInt where __IsBigSource( M )
			return pow_mod( exponent, std.BigInt( modulus ) )
		endfunction

		' The operators are outside the class, so these are what they call

		unsafe function __Compare( readonly other as std.BigInt ) as Int32
			if ( count < 0 ) <> ( other.count < 0 ) then
				if count < 0 then
					return -1
				endif
				return 1
			endif
			if count < 0 then
				return __BigCompare( std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), std.sys.view( UInt64, __Data( ), __Size( ) ) )
			endif
			return __BigCompare( std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) )
		endfunction

		function __Negated( ) as std.BigInt
			var result = std.BigInt( self )
			result.count = -result.count
			return result
		endfunction

		function __Add( readonly other as std.BigInt ) as std.BigInt
			return __Plus( other, other.is_negative( ) )
		endfunction

		function __Subtract( readonly other as std.BigInt ) as std.BigInt
			return __Plus( other, not other.is_negative( ) )
		endfunction

		unsafe function __Multiply( readonly other as std.BigInt ) as std.BigInt
			var result as std.BigInt
			if count = 0 or other.count = 0 then
				return result
			endif
			var scratch as UInt64[const __BigScratch]
			readonly var capacity = __Size( ) + other.__Size( )
			readonly var data = result.__Output( capacity, scratch )
			readonly var length = __BigMultiply( data, std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) )
			result.__Finish( data, length, ( count < 0 ) <> ( other.count < 0 ) )
			return result
		endfunction

		unsafe function __Divide( readonly other as std.BigInt ) as std.BigInt
			pre( other.count <> 0, "division by zero" )
			if other.__Size( ) <= 2 then
				return __DivideByShort( other.__Low( ), other.count < 0 )
			endif
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			return quotient
		endfunction

		' By a number of one or two limbs, given as its magnitude and sign, which
		' needs no BigInt to be made of an integer
		unsafe function __DivideByShort( divisor as UInt128, minus as Boolean ) as std.BigInt
			pre( divisor <> UInt128( 0 ), "division by zero" )
			readonly var size = __Size( )
			var result as std.BigInt
			var scratch as UInt64[const __BigScratch]
			readonly var data = result.__Output( size, scratch )
			var out = std.sys.mutable_view( UInt64, data, size )
			' The limbs are read through a view where each is needed, as a variable
			' holding one is a copy of them
			var length = 0
			if divisor.is_power_of_two( ) then
				' A shift of the magnitude, which rounds toward zero as division does
				var lost = false
				length = __BigShiftRight( out, std.sys.view( UInt64, __Data( ), size ), divisor.count_trailing_zeros( ) as Int64, lost )
			else
				if UInt64.from_wrapped( divisor >> 64 ) = 0u then
					if size > 0 then
						copy_to_handle( std.sys.view( UInt64, __Data( ), size ), data )
					endif
					_ = __BigDivideInPlace( out, UInt64.from_wrapped( divisor ) )
				else
					_ = __BigDivideByTwo( out, std.sys.view( UInt64, __Data( ), size ), divisor )
				endif
				length = __BigLength( std.sys.view( UInt64, data, size ), size )
			endif
			result.__Finish( data, length, length > 0 and ( ( count < 0 ) <> minus ) )
			return result
		endfunction

		' No quotient is worked out to be thrown away
		unsafe function __RemainderByShort( divisor as UInt128 ) as std.BigInt
			pre( divisor <> UInt128( 0 ), "division by zero" )
			var rest = 0 as UInt128
			if divisor.is_power_of_two( ) then
				' The lowest bits, however long the number is
				rest = __Low( ) & ( divisor - UInt128( 1 ) )
			elseif UInt64.from_wrapped( divisor >> 64 ) = 0u then
				rest = __BigRemainderOf( std.sys.view( UInt64, __Data( ), __Size( ) ), UInt64.from_wrapped( divisor ) ) as UInt128
			else
				var none as UInt64[const 1]
				rest = __BigDivideByTwo( none.mutable_view( 0, 0 ), std.sys.view( UInt64, __Data( ), __Size( ) ), divisor )
			endif
			var out as UInt64[const 2]
			out[0] = UInt64.from_wrapped( rest )
			out[1] = UInt64.from_wrapped( rest >> 64 )
			var length = 0
			if out[1] <> 0u then
				length = 2
			elseif out[0] <> 0u then
				length = 1
			endif
			' The remainder has the sign of what is divided
			var result as std.BigInt
			result.__Finish( std.sys.handle_of( out ), length, length > 0 and count < 0 )
			return result
		endfunction

		unsafe function __Remainder( readonly other as std.BigInt ) as std.BigInt
			pre( other.count <> 0, "division by zero" )
			if other.__Size( ) <= 2 then
				return __RemainderByShort( other.__Low( ) )
			endif
			var quotient as std.BigInt
			var remainder as std.BigInt
			__DivideInto( other, quotient, remainder )
			return remainder
		endfunction

		' Rounds toward zero, so the remainder has the sign of this number
		private unsafe function __DivideInto( readonly other as std.BigInt, quotient as std.BigInt mutable, remainder as std.BigInt mutable )
			var quotient_scratch as UInt64[const __BigScratch]
			var remainder_scratch as UInt64[const __BigScratch]
			readonly var quotient_capacity = std.math.max( __Size( ) - other.__Size( ) + 1, 0 )
			readonly var remainder_capacity = other.__Size( )
			readonly var quotient_data = quotient.__Output( quotient_capacity, quotient_scratch )
			readonly var remainder_data = remainder.__Output( remainder_capacity, remainder_scratch )
			readonly var lengths = __BigDivide( std.sys.mutable_view( UInt64, quotient_data, quotient_capacity ), std.sys.mutable_view( UInt64, remainder_data, remainder_capacity ), std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) )
			quotient.__Finish( quotient_data, lengths.quotient, ( count < 0 ) <> ( other.count < 0 ) )
			remainder.__Finish( remainder_data, lengths.remainder, count < 0 )
		endfunction

		private unsafe function __FromBits( bits as UInt64[] mutable ) as std.BigInt
			var result as std.BigInt
			readonly var minus = ( bits[bits.size( ) - 1] >> 63 ) <> 0u
			if minus then
				__BigNegateBits( bits.mutable_view( ) )
			endif
			readonly var length = __BigLength( bits, bits.size( ) )
			result.__Finish( std.sys.handle_to( bits ), length, minus )
			return result
		endfunction


		' Adds other's magnitude with the given sign
		private unsafe function __Plus( readonly other as std.BigInt, other_negative as Boolean ) as std.BigInt
			var result as std.BigInt
			var scratch as UInt64[const __BigScratch]
			var sign = count < 0
			var length = 0
			var data as Handle
			if sign = other_negative then
				readonly var capacity = std.math.max( __Size( ), other.__Size( ) ) + 1
				data = result.__Output( capacity, scratch )
				length = __BigAdd( std.sys.mutable_view( UInt64, data, capacity ), std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) )
			elseif __BigCompare( std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) ) >= 0 then
				data = result.__Output( __Size( ), scratch )
				length = __BigSubtract( std.sys.mutable_view( UInt64, data, __Size( ) ), std.sys.view( UInt64, __Data( ), __Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ) )
			else
				data = result.__Output( other.__Size( ), scratch )
				length = __BigSubtract( std.sys.mutable_view( UInt64, data, other.__Size( ) ), std.sys.view( UInt64, other.__Data( ), other.__Size( ) ), std.sys.view( UInt64, __Data( ), __Size( ) ) )
				sign = other_negative
			endif
			result.__Finish( data, length, sign and length > 0 )
			return result
		endfunction

		' Reads a number in base 10, with a - when it is negative, that starts at
		' units[start], as std.numeric.from_chars does.  One with more than
		' max_digits digits is out_of_range, as reading takes time that grows
		' faster than their number.  self is only changed when the number is parsed
		unsafe function from_chars( readonly units, start as Int64 = 0, max_digits as Int64 = 100000 ) as std.numeric.ParseResult
			pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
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
			' Up to 38 digits fit in two limbs, and need nothing allocated
			if last - first <= 38 then
				readonly var split = std.math.max( last - 19, first )
				var high = 0u
				for at = first to split
					high = high * 10u + ( ( units[at] as UInt8 ) - ( 48 as UInt8 ) ) as UInt64
				next
				var low = 0u
				for at = split to last
					low = low * 10u + ( ( units[at] as UInt8 ) - ( 48 as UInt8 ) ) as UInt64
				next
				readonly var value = ( high as UInt128 ) * ( 10000000000000000000u as UInt128 ) + ( low as UInt128 )
				var limbs as UInt64[const 2]
				limbs[0] = UInt64.from_wrapped( value )
				limbs[1] = UInt64.from_wrapped( value >> 64 )
				var used = 2
				if limbs[1] = 0u then
					used = 1
					if limbs[0] = 0u then
						used = 0
					endif
				endif
				if room <> 0 then
					__Free( store.heap.data( ) )
					room = 0
				endif
				__Finish( std.sys.handle_of( limbs ), used, minus and used > 0 )
				return std.numeric.ParseResult( last - start, std.numeric.ParseResult.parsed )
			endif
			' 19 digits at a time, as many as always fit in a UInt64, from the
			' end, so that only the highest chunk is short
			var chunks = UInt64[( last - first + 18 ) / 19]
			var end_of_chunk = last
			for i = 0 to chunks.size( )
				var part = 0u
				for at = std.math.max( end_of_chunk - 19, first ) to end_of_chunk
					part = part * 10u + ( ( units[at] as UInt8 ) - ( 48 as UInt8 ) ) as UInt64
				next
				chunks[i] = part
				end_of_chunk -= 19
			next
			readonly var result = __BigParse( chunks )
			' Leading zeros leave chunks that are not limbs
			readonly var used = __BigLength( result, result.size( ) )
			if room <> 0 then
				__Free( store.heap.data( ) )
				room = 0
			endif
			__Finish( std.sys.handle_of( result ), used, minus and used > 0 )
			return std.numeric.ParseResult( last - start, std.numeric.ParseResult.parsed )
		endfunction

		' Writes the number into units, from start on, as std.numeric.to_chars does.
		' Into an array the digits are written where they go, with no String in
		' between
		unsafe function to_chars( units mutable, start as Int64 = 0 ) as std.numeric.FormatResult
			pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
			' Up to two limbs are written as the built in integers are, which
			' allocates nothing
			if __Size( ) <= 2 then
				readonly var low = __Low( )
				if count >= 0 or low <= ( 1 as UInt128 ) << 127 then
					when std.refl.is_valid( std.sys.handle_of( units ) ) then
						return __WriteShort( std.sys.offset( std.sys.handle_to( units ), start ), units.size( ) - start, low )
					else
						return __WriteShort( std.sys.offset( units.__Data( ), start ), units.size( ) - start, low )
					endwhen
				endif
			endif
			readonly var text = __Digits( )
			readonly var size = text.size( )
			if size > units.size( ) - start then
				return std.numeric.FormatResult( 0, std.numeric.FormatResult.buffer_too_small )
			endif
			when std.refl.is_valid( std.sys.handle_of( units ) ) then
				text.write( std.sys.offset( std.sys.handle_of( units ), start ) )
			else
				' A view has no address to give, so its units are set one by one
				var bytes = UInt8[size]
				text.write( std.sys.handle_of( bytes ) )
				alias Unit = std.refl.typeof( units[0] )
				for i = 0 to size
					units[start + i] = bytes[i] as Unit
				next
			endwhen
			return std.numeric.FormatResult( size, std.numeric.FormatResult.written )
		endfunction

		' Writes a number whose magnitude is low, and which Int128 holds when it
		' is negative
		private unsafe function __WriteShort( target as Handle, capacity as Int64, low as UInt128 ) as std.numeric.FormatResult
			if count >= 0 then
				if __Size( ) <= 1 then
					return std.numeric.__WriteIntHandle( target, capacity, UInt64.from_wrapped( low ), 10 )
				endif
				return std.numeric.__WriteIntHandle( target, capacity, low, 10 )
			endif
			readonly var negated = ( 0 as UInt128 ).sub_wrapped( low )
			if low <= ( 1 as UInt128 ) << 63 then
				return std.numeric.__WriteIntHandle( target, capacity, Int64.from_wrapped( negated ), 10 )
			endif
			return std.numeric.__WriteIntHandle( target, capacity, Int128.from_wrapped( negated ), 10 )
		endfunction

		' The bytes of the number in two's complement, as few as hold it with its
		' sign, from the lowest or the highest.  Zero is one byte
		unsafe function to_bytes_le( ) as Byte[]
			return __ToBytes( false )
		endfunction

		unsafe function to_bytes_be( ) as Byte[]
			return __ToBytes( true )
		endfunction

		' The number whose two's complement the bytes are, of any length.  No
		' bytes are zero
		unsafe function from_bytes_le( readonly bytes )
			__FromBytes( bytes, false )
		endfunction

		unsafe function from_bytes_be( readonly bytes )
			__FromBytes( bytes, true )
		endfunction

		private unsafe function __ToBytes( from_highest as Boolean ) as Byte[]
			readonly var size = __Size( )
			' How many bits there are below the sign
			var bits = 0
			if size > 0 then
				readonly var top = __Limb( size - 1 )
				bits = size * 64 - top.count_leading_zeros( ) as Int64
				' A negative power of two fits in one bit less
				if count < 0 and top.is_power_of_two( ) and count_trailing_zeros( ) = bits - 1 then
					bits -= 1
				endif
			endif
			readonly var length = bits / 8 + 1
			var result = Byte[length]
			var borrow = 1u
			var limb = 0u
			for i = 0 to length
				if i % 8 = 0 then
					limb = 0u
					if i / 8 < size then
						limb = __Limb( i / 8 )
					endif
					' -magnitude is !( magnitude - 1 )
					if count < 0 then
						readonly var magnitude = limb
						limb = !( magnitude.sub_wrapped( borrow ) )
						if magnitude >= borrow then
							borrow = 0u
						endif
					endif
				endif
				var at = i
				if from_highest then
					at = length - 1 - i
				endif
				result[at] = UInt8.from_wrapped( limb >> ( 8 * ( i % 8 ) ) ) as Byte
			next
			return result
		endfunction

		private unsafe function __FromBytes( readonly bytes, from_highest as Boolean )
			readonly var length = bytes.size( )
			var minus = false
			if length > 0 then
				var highest = length - 1
				if from_highest then
					highest = 0
				endif
				minus = ( bytes[highest] as UInt8 ) >= ( 128 as UInt8 )
			endif
			' Two limbs need nothing allocated
			var small as UInt64[const 2]
			var limbs as UInt64[]
			readonly var size = ( length + 7 ) / 8
			if size > 2 then
				limbs = UInt64[size]
			endif
			var limb = 0u
			' A negative number has ones above its highest byte
			if minus then
				limb = UInt64.Max
			endif
			var i = size * 8 - 1
			while i >= 0
				if i < length then
					var at = i
					if from_highest then
						at = length - 1 - i
					endif
					limb = ( limb << 8 ) | ( bytes[at] as UInt8 ) as UInt64
				endif
				if i % 8 = 0 then
					if size > 2 then
						limbs[i / 8] = limb
					else
						small[i / 8] = limb
					endif
					limb = 0u
					if minus then
						limb = UInt64.Max
					endif
				endif
				i -= 1
			wend
			if size > 2 then
				__SetBits( limbs.mutable_view( ), minus )
			else
				__SetBits( small.mutable_view( 0, size ), minus )
			endif
		endfunction

		' Makes this the number whose two's complement bits are, which it changes
		private unsafe function __SetBits( readonly bits as MutableView( of UInt64[] ), minus as Boolean )
			if minus then
				__BigNegateBits( bits )
			endif
			var used = bits.size( )
			while used > 0
				if bits[used - 1] <> 0u then
					break
				endif
				used -= 1
			wend
			if room <> 0 then
				__Free( store.heap.data( ) )
				room = 0
			endif
			__Finish( bits.__Data( ), used, minus )
		endfunction

		' Equal numbers have equal hashes, so a BigInt can be a key
		unsafe function hash( ) as UInt64
			return std.hash( std.hash( std.sys.view( UInt64, __Data( ), __Size( ) ) ), count < 0 )
		endfunction

		' The number as a T, or nothing when a T cannot hold it
		unsafe function try_to( T as Type const ) as Optional( of T ) where __IsBigSource( T )
			if not __Fits( T ) then
				return Optional( of T )( )
			endif
			return std.some( __Value( T ) )
		endfunction

		private unsafe function __Low( ) as UInt128
			var low = 0 as UInt128
			if __Size( ) > 1 then
				low = ( __Limb( 1 ) as UInt128 ) << 64
			endif
			if __Size( ) > 0 then
				low = low | ( __Limb( 0 ) as UInt128 )
			endif
			return low
		endfunction

		private unsafe function __Fits( T as Type const ) as Boolean
			if __Size( ) > 2 then
				return false
			endif
			if count < 0 then
				if T.Min < ( 0 as T ) then
					' The magnitude of the lowest value, which has no positive T
					return __Low( ) <= ( -( ( T.Min as Int128 ) + ( 1 as Int128 ) ) ) as UInt128 + ( 1 as UInt128 )
				endif
				return false
			endif
			return __Low( ) <= T.Max as UInt128
		endfunction

		' The number as a T that holds it
		private unsafe function __Value( T as Type const ) as T
			if count < 0 then
				return ( -( ( __Low( ) - ( 1 as UInt128 ) ) as Int128 ) - ( 1 as Int128 ) ) as T
			endif
			return __Low( ) as T
		endfunction

		' A number that the type cannot hold is a precondition violation
		operator as Int8
			pre( __Fits( Int8 ), "the BigInt does not fit in an Int8" )
			return __Value( Int8 )
		endoperator

		operator as Int16
			pre( __Fits( Int16 ), "the BigInt does not fit in an Int16" )
			return __Value( Int16 )
		endoperator

		operator as Int32
			pre( __Fits( Int32 ), "the BigInt does not fit in an Int32" )
			return __Value( Int32 )
		endoperator

		operator as Int64
			pre( __Fits( Int64 ), "the BigInt does not fit in an Int64" )
			return __Value( Int64 )
		endoperator

		operator as Int128
			pre( __Fits( Int128 ), "the BigInt does not fit in an Int128" )
			return __Value( Int128 )
		endoperator

		operator as UInt8
			pre( __Fits( UInt8 ), "the BigInt does not fit in a UInt8" )
			return __Value( UInt8 )
		endoperator

		operator as UInt16
			pre( __Fits( UInt16 ), "the BigInt does not fit in a UInt16" )
			return __Value( UInt16 )
		endoperator

		operator as UInt32
			pre( __Fits( UInt32 ), "the BigInt does not fit in a UInt32" )
			return __Value( UInt32 )
		endoperator

		operator as UInt64
			pre( __Fits( UInt64 ), "the BigInt does not fit in a UInt64" )
			return __Value( UInt64 )
		endoperator

		operator as UInt128
			pre( __Fits( UInt128 ), "the BigInt does not fit in a UInt128" )
			return __Value( UInt128 )
		endoperator

		unsafe operator as String
			readonly var text = __Digits( )
			var result = String( )
			text.write( result.__FillAscii( text.size( ) ) )
			return result
		endoperator

		' The digits from the matrix, split first when this is longer than it takes
		private unsafe function __MatrixDigits( text as __BigDecimalText mutable )
			var binary = UInt64[__Size( )]
			for i = 0 to binary.size( )
				binary[i] = __Limb( i )
			next
			var limbs as UInt64[]
			var used = 0
			if binary.size( ) <= 64 then
				limbs = UInt64[__BigMatrixColumns]
				used = __BigMatrixDecimal( binary, 0, binary.size( ), limbs.mutable_view( ) )
			else
				var powers as UInt64[][]
				var first = UInt64[__BigPower4096.size( )]
				for i = 0 to first.size( )
					first[i] = __BigPower4096[i]
				next
				powers.append( first )
				while ( 64 << powers.size( ) ) < binary.size( )
					readonly var last = powers.size( ) - 1
					var square = UInt64[2 * powers[last].size( )]
					__BigDecimalSquareInto( square.mutable_view( ), 0, powers[last], 0, powers[last].size( ) )
					__BigDecimalTrim( square )
					powers.append( square )
				wend
				limbs = __BigDecimalOf( binary, 0, binary.size( ), powers )
				used = limbs.size( )
			endif

			text.limbs = limbs
			text.used = used
			text.width = 8
		endfunction

		' For short numbers: 19 digits at a time, by dividing by 10 ** 19 until
		' nothing is left
		private unsafe function __DivisionDigits( text as __BigDecimalText mutable )
			var rest = UInt64[__Size( )]
			for i = 0 to rest.size( )
				rest[i] = __Limb( i )
			next
			' A limb is less than 20 digits, so there is at most one part more
			' than there are limbs for every 63 of them
			var parts = UInt64[rest.size( ) + rest.size( ) / 63 + 1]
			var used = 0
			var left = rest.size( )
			while left > 0
				parts[used] = __BigDivideInPlace( rest.mutable_view( 0, left ), 10000000000000000000u )
				left = __BigLength( rest, left )
				used += 1
			wend

			text.limbs = parts
			text.used = used
			text.width = 19
		endfunction

		' The number's decimal digits, from which its text can be written
		private unsafe function __Digits( ) as __BigDecimalText
			var text = __BigDecimalText( )
			text.negative = count < 0
			if count = 0 then
				text.limbs = UInt64[1]
				text.used = 1
				text.width = 19
			elseif __Size( ) < __BigMatrixFrom then
				__DivisionDigits( text )
			else
				__MatrixDigits( text )
			endif
			return text
		endfunction
	endclass
endnamespace

operator -( readonly value as std.BigInt ) as std.BigInt
	return value.__Negated( )
endoperator

operator +( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Add( rhs )
endoperator

operator +( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Add( std.BigInt( rhs ) )
endoperator

operator +( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Add( rhs )
endoperator

operator -( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Subtract( rhs )
endoperator

operator -( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Subtract( std.BigInt( rhs ) )
endoperator

operator -( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Subtract( rhs )
endoperator

operator *( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Multiply( rhs )
endoperator

operator *( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Multiply( std.BigInt( rhs ) )
endoperator

operator *( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Multiply( rhs )
endoperator

' These replace the prelude's, which always build a new number, to reuse the
' room that the left side has

operator +=( lhs as std.BigInt mutable, readonly rhs as std.BigInt ) precedence 15
	if not lhs.__TryAddInPlace( rhs, rhs.is_negative( ) ) then
		lhs = lhs + rhs
	endif
endoperator

operator +=( of T )( lhs as std.BigInt mutable, readonly rhs as T ) precedence 15 where __IsBigSource( T )
	readonly var other = std.BigInt( rhs )
	if not lhs.__TryAddInPlace( other, other.is_negative( ) ) then
		lhs = lhs + other
	endif
endoperator

operator -=( lhs as std.BigInt mutable, readonly rhs as std.BigInt ) precedence 15
	if not lhs.__TryAddInPlace( rhs, not rhs.is_negative( ) ) then
		lhs = lhs - rhs
	endif
endoperator

operator -=( of T )( lhs as std.BigInt mutable, readonly rhs as T ) precedence 15 where __IsBigSource( T )
	readonly var other = std.BigInt( rhs )
	if not lhs.__TryAddInPlace( other, not other.is_negative( ) ) then
		lhs = lhs - other
	endif
endoperator

operator *=( lhs as std.BigInt mutable, readonly rhs as std.BigInt ) precedence 15
	if not lhs.__TryMultiplyInPlace( rhs ) then
		lhs = lhs * rhs
	endif
endoperator

operator *=( of T )( lhs as std.BigInt mutable, readonly rhs as T ) precedence 15 where __IsBigSource( T )
	readonly var other = std.BigInt( rhs )
	if not lhs.__TryMultiplyInPlace( other ) then
		lhs = lhs * other
	endif
endoperator

operator /( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Divide( rhs )
endoperator

operator /( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	when T is UInt128 then
		return lhs.__DivideByShort( rhs as UInt128, false )
	else
		readonly var wide = rhs as Int128
		return lhs.__DivideByShort( __BigMagnitudeOf( wide ), wide < ( 0 as Int128 ) )
	endwhen
endoperator

operator /( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Divide( rhs )
endoperator

operator %( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Remainder( rhs )
endoperator

operator %( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	when T is UInt128 then
		return lhs.__RemainderByShort( rhs as UInt128 )
	else
		return lhs.__RemainderByShort( __BigMagnitudeOf( rhs as Int128 ) )
	endwhen
endoperator

operator %( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Remainder( rhs )
endoperator

operator <<( readonly lhs as std.BigInt, count as Int64 ) as std.BigInt
	return lhs.__ShiftLeft( count )
endoperator

operator >>( readonly lhs as std.BigInt, count as Int64 ) as std.BigInt
	return lhs.__ShiftRight( count )
endoperator

' The same as -value - 1
operator !( readonly value as std.BigInt ) as std.BigInt
	return value.__Negated( ).__Subtract( std.BigInt( 1 ) )
endoperator

operator &( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__And( rhs )
endoperator

operator &( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__And( std.BigInt( rhs ) )
endoperator

operator &( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__And( rhs )
endoperator

operator |( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Or( rhs )
endoperator

operator |( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Or( std.BigInt( rhs ) )
endoperator

operator |( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Or( rhs )
endoperator

operator ^( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) as std.BigInt
	return lhs.__Xor( rhs )
endoperator

operator ^( of T )( readonly lhs as std.BigInt, readonly rhs as T ) as std.BigInt where __IsBigSource( T )
	return lhs.__Xor( std.BigInt( rhs ) )
endoperator

operator ^( of T )( readonly lhs as T, readonly rhs as std.BigInt ) as std.BigInt where __IsBigSource( T )
	return std.BigInt( lhs ).__Xor( rhs )
endoperator

operator <=>( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator <=>( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 9 as Int32 where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) )
endoperator

operator <=>( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 9 as Int32 where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs )
endoperator

operator =( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) = 0
endoperator

operator =( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) = 0
endoperator

operator =( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) = 0
endoperator

operator <>( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <> 0
endoperator

operator <>( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) <> 0
endoperator

operator <>( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) <> 0
endoperator

operator <( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) < 0
endoperator

operator <( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) < 0
endoperator

operator <=( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator <=( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) <= 0
endoperator

operator <=( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) <= 0
endoperator

operator >( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) > 0
endoperator

operator >( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) > 0
endoperator

operator >=( readonly lhs as std.BigInt, readonly rhs as std.BigInt ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator

operator >=( of T )( readonly lhs as std.BigInt, readonly rhs as T ) precedence 10 as Boolean where __IsBigSource( T )
	return lhs.__Compare( std.BigInt( rhs ) ) >= 0
endoperator

operator >=( of T )( readonly lhs as T, readonly rhs as std.BigInt ) precedence 10 as Boolean where __IsBigSource( T )
	return std.BigInt( lhs ).__Compare( rhs ) >= 0
endoperator

namespace std.math
	function min( readonly a as std.BigInt, readonly b as std.BigInt ) as std.BigInt
		if b < a then
			return b
		endif
		return a
	endfunction

	function max( readonly a as std.BigInt, readonly b as std.BigInt ) as std.BigInt
		if a < b then
			return b
		endif
		return a
	endfunction

	function abs( readonly value as std.BigInt ) as std.BigInt
		return value.abs( )
	endfunction

	' The largest number that divides both, which is not negative.  It is 0 when
	' both are
	function gcd( readonly a as std.BigInt, readonly b as std.BigInt ) as std.BigInt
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
	function lcm( readonly a as std.BigInt, readonly b as std.BigInt ) as std.BigInt
		if a = 0 or b = 0 then
			return std.BigInt( )
		endif
		return ( a / std.math.gcd( a, b ) * b ).abs( )
	endfunction
endnamespace
