' Basically prelude
' Parsed before user code.  As much of the language as possible is defined here,
' in Basically, rather than in the compiler.

operator +( value ) precedence 2
	return value
endoperator

' Integers wrap, as 0 - value does.  The sign of a float always flips, even for
' 0.0 and NaN
operator -( value ) precedence 2
	__Negate( value )
	return value
endoperator

declare function __Negate intrinsic "negate" ( value mutable )

' Whether a Handle is null.  A Handle is unsafe, so only UNSAFE functions can
' call it
declare function is_null intrinsic "is_null" ( h as Handle ) as Boolean

' Replaces the elements of into with count elements copied from the C memory
' at source, such as an int * a C function gives as a Handle.  The caller must
' make sure that source has count of them, which is why it takes a Handle.  A
' negative count, or a null source with elements, is a precondition violation
declare function copy_from_handle intrinsic "copy_from_handle" ( source as Handle, count as Int64, into mutable )

' Copies the elements of an array of the same types to memory, which can be where
' some of them are
declare function copy_to_handle intrinsic "copy_to_handle" ( values, dest as Handle )


declare function __HandleAddress intrinsic "handle_address" ( h as Handle ) as Int64
declare function __AddressHandle intrinsic "address_handle" ( address as Int64 ) as Handle

namespace std
	' Byte order for compile-time file reads and binary data
	enum Endian
		little
		big
		native
	endenum

	' While compiling, as in working out a CONST, message is a compile error.
	' When the program runs, a precondition violation
	declare function compile_error intrinsic "compile_error" ( message as String )
endnamespace

namespace std.compile
	' Reads a file at compile time and embeds its contents in read-only data as
	' a String or 1-D array of bytes, UTF-8 code units, or numbers.  String and
	' Char8[] must be valid UTF-8; use Byte[] for arbitrary bytes.  Multi-byte
	' numeric arrays take a std.Endian third argument and need a file size that
	' is a multiple of the element size
	declare function read_file intrinsic "compile_read_file" ( T as Type const, path as String ) as T
	declare function read_file intrinsic "compile_read_file" ( T as Type const, path as String, endian as std.Endian ) as T
endnamespace

namespace std.optimization
	' Immediately after VAR values = T[n].  The caller must write each element
	' from first up to but excluding limit before anything reads it.
	declare function will_write_promise intrinsic "will_write_promise" ( values mutable, first as Int64, limit as Int64 )
endnamespace

namespace std.refl
	' The compiler implements the reflection queries. alignof uses this helper
	' when the operand is a dynamic array value.
	declare function __buffer_alignment intrinsic "array_buffer_alignment" ( values ) as Int64
endnamespace

namespace std.target
	' The target's CPU and operating system, which the compiler fills in, such
	' as "x86_64", "aarch64" or "riscv64", and "linux", "macos" or "windows".
	' An IF or SWITCH on them is decided when compiling: both branches are
	' checked, and only the one taken is generated
	const arch = ""
	const os = ""

	' Whether this is a debug build, which checks std's Post conditions: -O0,
	' unless --check-std-post or --no-check-std-post says otherwise
	const is_debug = false

	' Whether the CPU being compiled for has a feature, such as "avx2" or
	' "neon".  It is a constant, so IF chooses code for the CPU when compiling
	declare function has intrinsic "target_has" ( feature as String ) as Boolean
endnamespace

namespace std.sys
	' Calls the operating system directly.  number is the system call's
	' number, which differs by operating system and CPU, and the arguments it
	' does not take can be left out.  It gives what the system call gives: on
	' Linux, a negative errno for an error.  It is an unsafe operation.  Linux
	' on x86-64, AArch64 and RISC-V has it; on other targets a program that
	' uses it does not compile
	declare function syscall intrinsic "syscall" ( number as Int64, a1 as Int64 = 0, a2 as Int64 = 0, a3 as Int64 = 0, a4 as Int64 = 0, a5 as Int64 = 0, a6 as Int64 = 0 ) as Int64

	' The address of the elements of an array of numbers, Booleans, Char8s,
	' Bytes, Handles or LAYOUT C classes, for a system call to read or write.
	' The array owns its elements first, so that they can be written to.  The
	' address is valid until the array changes size or ends.  It is an unsafe
	' operation
	declare function address intrinsic "array_address" ( values mutable ) as Int64

	' The address a Handle holds
	unsafe function address( h as Handle ) as Int64
		return __HandleAddress( h )
	endfunction

	' Where the elements of an array or fixed array are, such as a member of self.
	' It is valid until the array changes size, moves or ends.  Unlike address, it
	' does not change the array, whose elements can be constants, so writing there
	' is wrong.  handle_to is for that, and counts as changing the array
	declare function handle_of intrinsic "array_handle" ( values ) as Handle
	declare function handle_to intrinsic "array_handle" ( values mutable ) as Handle

	' The memory some bytes after what h refers to, or before it when negative
	declare function offset intrinsic "handle_offset" ( h as Handle, bytes as Int64 ) as Handle

	' Writes a number, Boolean, Char8, Byte, Handle or LAYOUT C object to memory
	declare function store intrinsic "handle_store" ( dest as Handle, value )

	' An array of the count Ts that are at from, without copying them, for as
	' long as it is a read-only argument, the group of a FOREACH, or what a
	' member function or [] is used on.  The compiler makes those itself, and
	' this is for the rest, which get a copy
	unsafe function view( T as Type const, from as Handle, count as Int64 ) as T[]
		var result as T[]
		copy_from_handle( from, count, result )
		return result
	endfunction

	' The same, of the first count elements of an array or fixed array
	unsafe function view( of T )( values as T[], count as Int64 ) as T[]
		Pre( count >= 0 and count <= values.size( ), "count is negative or more than the array has" )
		var result as T[]
		for i = 0 to count
			result.append( values[i] )
		next
		return result
	endfunction

	' A Handle holding an address, such as one a system call gives
	unsafe function to_handle( address as Int64 ) as Handle
		return __AddressHandle( address )
	endfunction
endnamespace

namespace std.math
	' The smaller and the larger of two numbers, or of each lane of two vectors.
	' For floating point, the result is NaN when either value is NaN
	declare function min intrinsic "min" ( a, b )
	declare function max intrinsic "max" ( a, b )

	' The magnitude of a signed number or each lane.  The minimum value of an
	' integer type stays itself, as negating it wraps
	declare function abs intrinsic "abs" ( value )

	' The square root, and rounding to a whole number: down, up, and to the
	' nearest with halves away from zero.  Floating point numbers and vectors of
	' them
	declare function sqrt intrinsic "sqrt" ( value )

	' A fast estimate of 1 / sqrt( value ), for Float32 and vectors of it.  It is
	' the CPU's own estimate on x86-64 and AArch64, so its digits differ between
	' CPUs: it is only good to about 8 to 12 bits, and is meant to be refined.
	' Other CPUs work out 1 / sqrt( value ).  0 gives infinity and a negative
	' number NaN
	declare function reciprocal_sqrt_estimate intrinsic "reciprocal_sqrt_estimate" ( value )
	declare function floor intrinsic "floor" ( value )
	declare function ceil intrinsic "ceil" ( value )
	declare function round intrinsic "round" ( value )

	' How many of the lowest bits are 0 before the first that is 1, which is its
	' position.  64 for a 0
	unsafe function count_trailing_zeros( bits as UInt64 ) as Int64
		return __TrailingZeros( bits, false ) as Int64
	endfunction

	' How many bits are 1
	unsafe function count_ones( bits as UInt64 ) as Int64
		return __PopCount( bits ) as Int64
	endfunction

	' The largest number that divides both, and the smallest that both divide.
	' They must be more than 0
	function gcd( a as Int64, b as Int64 ) as Int64
		Pre( a >= 1 and b >= 1, "number is not more than 0" )
		var larger = a
		var smaller = b
		while smaller <> 0
			var rest = larger % smaller
			larger = smaller
			smaller = rest
		wend
		return larger
	endfunction

	function lcm( a as Int64, b as Int64 ) as Int64
		Pre( a >= 1 and b >= 1, "number is not more than 0" )
		return a / std.math.gcd( a, b ) * b
	endfunction

	' a * b + c, rounded once
	declare function multiply_add intrinsic "multiply_add" ( a, b, c )
endnamespace

namespace std.simd
	' How many lanes a vector has
	declare function lanes intrinsic "lanes" ( values )

	' The lanes of a vector combined: added, multiplied, the smallest and the
	' largest.  Floating point lanes are added and multiplied in whatever order
	' is fastest for the target; to fix the order, combine the lanes yourself
	declare function sum intrinsic "reduce_add" ( values )
	declare function product intrinsic "reduce_mul" ( values )
	declare function smallest intrinsic "reduce_min" ( values )
	declare function largest intrinsic "reduce_max" ( values )

	' For each lane, the lane of when_true where the mask is TRUE, otherwise of
	' when_false.  With a Boolean, one of two values
	declare function select intrinsic "select" ( choice, when_true, when_false )

	' A vector of lanes taken from v, or from a then b, as numbered: a's lanes
	' first, then b's.  The lanes are constants, and there can be more or fewer
	' than v has, e.g. shuffle( v, 3, 2, 1, 0 ) reverses a Float32x4 and
	' shuffle( a, b, 0, 4 ) gives a Float32x2 of the first lane of each
	declare function shuffle intrinsic "shuffle" ( values )

	' Whether any lane, or every lane, of a mask is TRUE
	declare function any intrinsic "any" ( choice )
	declare function all intrinsic "all" ( choice )

	' The lanes of a mask as the bits of a number, 1 where one is TRUE.  Lane 0 is
	' the lowest bit
	declare function bits intrinsic "bits" ( choice )

	' Writes the lanes of a vector to values[index] on.  The elements must
	' exist: index to index + lanes( value ) - 1 must be valid indices
	declare function store intrinsic "store" ( value, values mutable, index as Int64 )
endnamespace

' The text of a vector, its lanes in brackets: (1.0, 2.0)
function __VectorText( values ) as String
	var text = "("
	for lane = 0 to std.simd.lanes( values )
		if lane > 0 then
			text = text + ", "
		endif
		text = text + values[lane] as String
	next
	return text + ")"
endfunction

' Exchanges two values, moving them, so it works for objects that cannot be
' copied
declare function swap intrinsic "swap" ( a mutable, b mutable )

' Moves the value out of value, which is left with the default value of its
' type, e.g. a null Handle or an empty array.  It moves out of what is never
' moved, such as a member variable or an element
function take( value mutable )
	alias Kind = std.refl.typeof( value )
	var result as Kind
	swap( result, value )
	return result
endfunction

' Integer exponentiation by squaring.  A negative exponent gives 0
operator **( base, exponent ) precedence 1
	alias Arithmetic = std.refl.typeof( base )
	if exponent < 0 then
		return Arithmetic()
	endif
	var result = Arithmetic( 1 )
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
endoperator

operator <=>( lhs, rhs ) precedence 9 as Int32
	if lhs < rhs then
		return -1
	elseif rhs < lhs then
		return 1
	endif
	return 0
endoperator

operator cmp( lhs, rhs ) precedence 9 as Int32
	return lhs <=> rhs
endoperator

' Compound assignment operators.  The typed ( of T ) overloads let an untyped
' literal on the right take lhs's type (e.g. UInt8 += 5); the untyped overloads
' handle mixed-type operations (e.g. String += Char, or user operators)
operator +=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs + rhs
endoperator
operator +=( lhs mutable, rhs ) precedence 15
	lhs = lhs + rhs
endoperator

operator -=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs - rhs
endoperator
operator -=( lhs mutable, rhs ) precedence 15
	lhs = lhs - rhs
endoperator

operator *=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs * rhs
endoperator
operator *=( lhs mutable, rhs ) precedence 15
	lhs = lhs * rhs
endoperator

operator /=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs / rhs
endoperator
operator /=( lhs mutable, rhs ) precedence 15
	lhs = lhs / rhs
endoperator

operator %=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs % rhs
endoperator
operator %=( lhs mutable, rhs ) precedence 15
	lhs = lhs % rhs
endoperator

operator **=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs ** rhs
endoperator
operator **=( lhs mutable, rhs ) precedence 15
	lhs = lhs ** rhs
endoperator

operator <<=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs << rhs
endoperator
operator <<=( lhs mutable, rhs ) precedence 15
	lhs = lhs << rhs
endoperator

operator >>=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs >> rhs
endoperator
operator >>=( lhs mutable, rhs ) precedence 15
	lhs = lhs >> rhs
endoperator

operator &=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs & rhs
endoperator
operator &=( lhs mutable, rhs ) precedence 15
	lhs = lhs & rhs
endoperator

operator ^=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs ^ rhs
endoperator
operator ^=( lhs mutable, rhs ) precedence 15
	lhs = lhs ^ rhs
endoperator

operator |=( of T )( lhs as T mutable, rhs as T ) precedence 15
	lhs = lhs | rhs
endoperator
operator |=( lhs mutable, rhs ) precedence 15
	lhs = lhs | rhs
endoperator

' Terminates the program: a bug or a precondition violation, not an error
declare function precondition_violation intrinsic "trap" ( )

' The same, and prints message, which says what is wrong
declare function precondition_violation intrinsic "trap" ( message as String )

' The same for an index, or where to start, that something of a size does not have
declare function __index_violation intrinsic "trap_index" ( index as Int64, size as Int64 )
declare function __start_violation intrinsic "trap_start" ( start as Int64, size as Int64 )

' Unicode, from utf8proc.  Names starting with __ can only be used in the
' prelude.  An offset outside units is a precondition violation, and so are
' units that are not valid UTF-8 where they are expected to be.
'
' Reads the code point that starts at offset into cp, and gives the number of
' units it has.  Units that are not valid UTF-8 give a negative number and
' leave cp unchanged
declare function __utf8proc_iterate intrinsic "utf8proc_iterate" ( units as Char8[], offset as Int64, cp as CodePoint mutable ) as Int64
' Whether a grapheme ends between two code points.  state, initially 0, carries
' what is needed from one call to the next along a string
declare function __utf8proc_grapheme_break_stateful intrinsic "utf8proc_grapheme_break_stateful" ( first as CodePoint, second as CodePoint, state as Int32 mutable ) as Boolean
' The units in normalization form C, with canonically equivalent text written
' the same way
declare function __utf8proc_NFC intrinsic "utf8proc_NFC" ( units as Char8[] ) as Char8[]
' Appends the UTF-8 units of cp
declare function __utf8proc_encode_char intrinsic "utf8proc_encode_char" ( cp as CodePoint, units as Char8[] mutable )

' Whether an integer operation would overflow
declare function add_overflows intrinsic "add_overflows" ( lhs, rhs ) as Boolean
declare function sub_overflows intrinsic "sub_overflows" ( lhs, rhs ) as Boolean
declare function mul_overflows intrinsic "mul_overflows" ( lhs, rhs ) as Boolean
declare function div_overflows intrinsic "div_overflows" ( lhs, rhs ) as Boolean

' FOR loop support.  FOR i = first TO bound STEP increment runs while i has
' not reached bound, which is exclusive in both directions.  A negative
' increment counts down.  An increment of 0 is a precondition violation
function __WithinBoundary( counter, bound, increment ) as Boolean
	if increment = 0 then
		precondition_violation( "STEP of a FOR is 0" )
	endif
	if increment < 0 then
		return bound < counter
	endif
	return counter < bound
endfunction

' Compare before stepping.  If bound - increment saturates, every counter
' reaches or passes the bound in that direction.  Only add when strictly short.
function __CrossesBoundary( counter, bound, increment ) as Boolean
	if increment = 0 then
		precondition_violation( "STEP of a FOR is 0" )
	endif
	var limit = bound.sub_saturated( increment )
	if increment < 0 then
		return counter <= limit
	endif
	return counter >= limit
endfunction

' ----------------------------------------------------------------------------
' Text
' ----------------------------------------------------------------------------

' Three way comparison of UTF-8 units, which orders text by code point
' The same, of units that are anywhere, 8 at a time while they are the same
unsafe function __CompareAt( lhs as Handle, lhs_count as Int64, rhs as Handle, rhs_count as Int64 ) as Int32
	var shared = std.math.min( lhs_count, rhs_count )
	var n = 0
	while n + 8 <= shared
		if std.sys.view( UInt64, std.sys.offset( lhs, n ), 1 )[0] <> std.sys.view( UInt64, std.sys.offset( rhs, n ), 1 )[0] then
			break
		endif
		n = n + 8
	wend
	while n < shared
		var a = std.sys.view( UInt8, std.sys.offset( lhs, n ), 1 )[0]
		var b = std.sys.view( UInt8, std.sys.offset( rhs, n ), 1 )[0]
		if a <> b then
			return a <=> b
		endif
		n = n + 1
	wend
	return lhs_count <=> rhs_count
endfunction

' Units that are anywhere in memory
unsafe function __UnitAt( from as Handle, index as Int64 ) as UInt8
	return std.sys.view( UInt8, std.sys.offset( from, index ), 1 )[0]
endfunction

unsafe function __UnitsAt( from as Handle, index as Int64 ) as std.simd.UInt8x16
	return std.simd.UInt8x16( std.sys.view( UInt8, std.sys.offset( from, index ), 16 ), 0 )
endfunction

' Whether a T, which is a number, is the same in both places
unsafe function __SameAt( T as Type const, a as Handle, b as Handle, index as Int64 ) as Boolean
	return std.sys.view( T, std.sys.offset( a, index ), 1 )[0] = std.sys.view( T, std.sys.offset( b, index ), 1 )[0]
endfunction

' Whether count units are the same.  The last number compared overlaps the one
' before, so that a count known when compiling, as a literal's is, takes only a
' few comparisons
unsafe function __SameUnits( a as Handle, b as Handle, count as Int64 ) as Boolean
	if count >= 8 then
		var i = 0
		while i < count - 8
			if not __SameAt( UInt64, a, b, i ) then
				return false
			endif
			i = i + 8
		wend
		return __SameAt( UInt64, a, b, count - 8 )
	elseif count >= 4 then
		return __SameAt( UInt32, a, b, 0 ) and __SameAt( UInt32, a, b, count - 4 )
	elseif count >= 2 then
		return __SameAt( UInt16, a, b, 0 ) and __SameAt( UInt16, a, b, count - 2 )
	endif
	return count = 0 or __SameAt( UInt8, a, b, 0 )
endfunction

' What __FindUnit looks for: one unit, or any of several
class __IsUnit
	private var wanted as UInt8

	function __IsUnit( unit as UInt8 )
		wanted = unit
	endfunction

	function one( unit as UInt8 ) as Boolean
		return unit = wanted
	endfunction

	function lanes( units as std.simd.UInt8x16 ) as std.simd.Booleanx16
		return units = std.simd.UInt8x16( wanted )
	endfunction
endclass

class __IsAnyUnit
	private var from as Handle
	private var count as Int64

	unsafe function __IsAnyUnit( from as Handle, count as Int64 )
		self.from = from
		self.count = count
	endfunction

	unsafe function one( unit as UInt8 ) as Boolean
		for i = 0 to count
			if unit = __UnitAt( from, i ) then
				return true
			endif
		next
		return false
	endfunction

	unsafe function lanes( units as std.simd.UInt8x16 ) as std.simd.Booleanx16
		var result as std.simd.Booleanx16
		for i = 0 to count
			result = result or units = std.simd.UInt8x16( __UnitAt( from, i ) )
		next
		return result
	endfunction
endclass

' The index of the first of size units, at or after start, that wanted is for,
' or -1
unsafe function __FindUnit( from as Handle, size as Int64, wanted, start as Int64 ) as Int64
	Pre( size >= 0 )
	Pre( start >= 0, "start {} out of range for size {}", start, size )
	Post( Result = -1 or ( Result >= start and Result < size ) )
	var i = start
	if size < 16 then
		while i < size
			if wanted.one( __UnitAt( from, i ) ) then
				return i
			endif
			i = i + 1
		wend
		return -1
	endif
	while i <= size - 16
		var found = std.simd.bits( wanted.lanes( __UnitsAt( from, i ) ) )
		if found <> ( 0 as UInt64 ) then
			return i + std.math.count_trailing_zeros( found )
		endif
		i = i + 16
		' Further on, 64 at a time until they have one
		while i <= size - 64
			var first = wanted.lanes( __UnitsAt( from, i ) ) or wanted.lanes( __UnitsAt( from, i + 16 ) )
			var second = wanted.lanes( __UnitsAt( from, i + 32 ) ) or wanted.lanes( __UnitsAt( from, i + 48 ) )
			if std.simd.any( first or second ) then
				break
			endif
			i = i + 64
		wend
	wend
	if i < size then
		' The last 16, without those that are before i
		var last = std.simd.bits( wanted.lanes( __UnitsAt( from, size - 16 ) ) ) >> ( i - ( size - 16 ) )
		if last <> ( 0 as UInt64 ) then
			return i + std.math.count_trailing_zeros( last )
		endif
	endif
	return -1
endfunction

' The index of the first place, at or after start, where size units have the
' count units of text, or -1
unsafe function __FindText( from as Handle, size as Int64, text as Handle, count as Int64, start as Int64 ) as Int64
	Pre( size >= 0 and count >= 0 )
	Pre( start >= 0, "start {} out of range for size {}", start, size )
	Post( Result = -1 or ( Result >= start and Result <= size - count ) )
	if start > size or count > size - start then
		return -1
	endif
	if count = 0 then
		return start
	endif
	var first = __IsUnit( __UnitAt( text, 0 ) )
	var i = start
	loop
		i = __FindUnit( from, size - count + 1, first, i )
		if i < 0 or __SameUnits( std.sys.offset( from, i ), text, count ) then
			return i
		endif
		i = i + 1
	endloop
endfunction

function __CompareUnits( lhs as Char8[], rhs as Char8[] ) as Int32
	var n = 0
	while n < lhs.size( ) and n < rhs.size( )
		if lhs[n] < rhs[n] then
			return -1
		elseif rhs[n] < lhs[n] then
			return 1
		endif
		n = n + 1
	wend
	return lhs.size( ) <=> rhs.size( )
endfunction

' The text of a command line parameter.  Each unit that is not part of valid
' UTF-8 becomes U+FFFD, the replacement character.  Valid UTF-8 is kept as it
' is
function __DecodeLossy( units as Char8[] ) as String
	var offset = 0
	while offset < units.size( )
		var value as CodePoint
		var length = __utf8proc_iterate( units, offset, value )
		if length < 1 then
			return __ReplaceInvalid( units )
		endif
		offset = offset + length
	wend
	return String( units )
endfunction

function __ReplaceInvalid( units as Char8[] ) as String
	var result as Char8[]
	result.reserve( units.size( ) )
	var offset = 0
	while offset < units.size( )
		var value as CodePoint
		var length = __utf8proc_iterate( units, offset, value )
		if length < 1 then
			value = &HFFFD as CodePoint
			length = 1
		endif
		__utf8proc_encode_char( value, result )
		offset = offset + length
	wend
	return String( result )
endfunction

' CodePoint( "a" ).  The string must hold exactly one code point
function __CodePointOf( text as String ) as CodePoint
	var points = text.code_points( )
	if points.size( ) <> 1 then
		precondition_violation( "text is not exactly one code point" )
	endif
	return points[0]
endfunction

' A user-perceived character, a Unicode extended grapheme cluster.  Most are a
' single code point, for which rest is empty and owns no storage
class Char
	private var first as CodePoint
	private var rest as CodePoint[]

	function Char( )
	endfunction

	function Char( value as CodePoint )
		first = value
	endfunction

	' The string must hold exactly one Char
	function Char( text as String )
		Pre( text.size( ) = 1, "text is not exactly one Char" )
		var points = text.code_points( )
		first = points[0]
		points.remove( 0 )
		rest = points
	endfunction

	' For String, which makes sure that the code points are one Char
	function __Append( value as CodePoint )
		rest.append( value )
	endfunction

	function code_points( ) as CodePoint[]
		var result = { first }
		result.append_all( rest )
		return result
	endfunction

	function code_units( ) as Char8[]
		var result as Char8[]
		__utf8proc_encode_char( first, result )
		foreach value in rest
			__utf8proc_encode_char( value, result )
		next
		return result
	endfunction

	' The unit of an ASCII Char, or -1
	function __AsciiUnit( ) as Int64
		if first >= 128 as CodePoint or not rest.is_empty( ) then
			return -1
		endif
		return ( first as UInt32 ) as Int64
	endfunction

	function __Compare( other as Char ) as Int32
		var ascii = 128 as CodePoint
		if rest.is_empty( ) and other.rest.is_empty( ) then
			if first = other.first then
				return 0
			elseif first < ascii and other.first < ascii then
				return first <=> other.first
			endif
		endif
		return __CompareUnits( __utf8proc_NFC( code_units( ) ), __utf8proc_NFC( other.code_units( ) ) )
	endfunction

	operator as String
		return String( code_units( ) )
	endoperator
endclass

' The shortest text that reads back as the value, such as 0.1, 2, 1e+16, inf or
' nan.  Gives how many units it wrote, or -1 when they do not fit.  32 are enough
declare function __Float64ToChars lib "basically_runtime" alias "basically_float64_to_chars" ( value as Float64, units as Char8[] mutable, capacity as Int64 ) as Int64
declare function __Float32ToChars lib "basically_runtime" alias "basically_float32_to_chars" ( value as Float32, units as Char8[] mutable, capacity as Int64 ) as Int64
' With precision digits after the point, in fixed or scientific notation; a
' negative precision is the shortest.  320 units more than the precision are enough
declare function __Float64ToCharsPrecise lib "basically_runtime" alias "basically_float64_to_chars_precise" ( value as Float64, units as Char8[] mutable, capacity as Int64, precision as Int64, scientific as Boolean ) as Int64
declare function __Float32ToCharsPrecise lib "basically_runtime" alias "basically_float32_to_chars_precise" ( value as Float32, units as Char8[] mutable, capacity as Int64, precision as Int64, scientific as Boolean ) as Int64

' The units of a float, with .0 added to a whole number so that it still reads
' as a float.  0 units is a precondition violation
function __FloatUnits( units as Char8[], count as Int64 ) as Char8[]
	units.resize( count )
	foreach unit in units
		' ., e, and the n of inf and nan
		if unit = 46 as Char8 or unit = 101 as Char8 or unit = 110 as Char8 then
			return units
		endif
	next
	units.append( 46 as Char8 )
	units.append( 48 as Char8 )
	return units
endfunction

' Where the Chars of a String that is not all ASCII are.  count is how many it
' has.  starts has the offset of every 64th Char, or nothing when there are 64 or
' fewer.  The cursor is a Char and its offset: that after the last one used, so
' that going through the Chars in order does not search for them
class __CharPlaces
	var count = 0
	var starts as Int64[]
	var cursor = 0
	var offset = 0
endclass

' The offset after the Char that starts at offset
function __CharStop( units as Char8[], offset as Int64 ) as Int64
	var state = 0 as Int32
	var previous as CodePoint
	var stop = offset + __utf8proc_iterate( units, offset, previous )
	while stop < units.size( )
		var value as CodePoint
		var length = __utf8proc_iterate( units, stop, value )
		if __utf8proc_grapheme_break_stateful( previous, value, state ) then
			break
		endif
		previous = value
		stop = stop + length
	wend
	return stop
endfunction

function __FindChars( units as Char8[] ) as __CharPlaces
	var result as __CharPlaces
	var offset = 0
	while offset < units.size( )
		if result.count > 0 and result.count % 64 = 0 then
			if result.count = 64 then
				result.starts.append( 0 )
			endif
			result.starts.append( offset )
		endif
		offset = __CharStop( units, offset )
		result.count = result.count + 1
	wend
	return result
endfunction

function __CountChars( units as Char8[] ) as Int64
	var count = 0
	var offset = 0
	while offset < units.size( )
		offset = __CharStop( units, offset )
		count = count + 1
	wend
	return count
endfunction

' What a String's text_state is for the units: 0 when they are all ASCII, without
' "\r\n", so that each is a Char, and otherwise 3.  -1 when they are not valid
' UTF-8
function __UnitsState( units as Char8[] ) as Int64
	var state = 0
	var offset = 0
	var previous as CodePoint
	while offset < units.size( )
		var value as CodePoint
		var length = __utf8proc_iterate( units, offset, value )
		if length < 1 then
			return -1
		endif
		if length > 1 or ( previous = 13 as CodePoint and value = 10 as CodePoint ) then
			state = 3
		endif
		previous = value
		offset = offset + length
	wend
	return state
endfunction

' Whether the units are all ASCII, without "\r\n", so that each is a Char.  Units
' that are not valid UTF-8 are a precondition violation
function __CheckUnits( units as Char8[] ) as Boolean
	var state = __UnitsState( units )
	if state < 0 then
		precondition_violation( "text is not valid UTF-8" )
	endif
	return state = 0
endfunction

' The Char that the units are
function __CharOf( units as Char8[] ) as Char
	var value as CodePoint
	var offset = __utf8proc_iterate( units, 0, value )
	var result = Char( value )
	while offset < units.size( )
		offset = offset + __utf8proc_iterate( units, offset, value )
		result.__Append( value )
	wend
	return result
endfunction

function __CodePointsOf( units as Char8[] ) as CodePoint[]
	var result as CodePoint[]
	var offset = 0
	while offset < units.size( )
		var value as CodePoint
		offset = offset + __utf8proc_iterate( units, offset, value )
		result.append( value )
	wend
	return result
endfunction

' Whether normalizing the units would leave them as they are
function __IsNormal( units as Char8[] ) as Boolean
	return __CompareUnits( units, __utf8proc_NFC( units ) ) = 0
endfunction

' Writes all of the units to a file, which is 1 for standard output, and for
' __WriteAllLine then a new line.  One write can take only some of them, such as
' to a pipe, so they write until it is all gone.  FALSE when a write fails.
' Every print ends in one of these two
declare function __WriteAll intrinsic "write_units" ( file as Int32, units as Char8[] ) as Boolean
declare function __WriteAllLine intrinsic "write_line" ( file as Int32, units as Char8[] ) as Boolean

declare function __Malloc lib "c" alias "malloc" ( size as UInt64 ) as Handle
declare function __Realloc lib "c" alias "realloc" ( memory as Handle, size as UInt64 ) as Handle
declare function __Free lib "c" alias "free" ( memory as Handle )

' An array of constant units, which are followed by a 0, that does not own them
declare function __BorrowUnits intrinsic "borrow_units" ( from as Handle, count as Int64 ) as Char8[]

' Text that does not fit in a String: where it is, how many units it has, and how
' many there is room for without the 0 that follows them.  The highest byte of
' room is that of __TextStore.  Room for 0 units is that of a literal, whose
' units are constants that the String does not own
class __HeapText layout c
	private var memory as Handle
	var count as Int64
	var room as UInt64

	unsafe function data( ) as Handle
		return memory
	endfunction

	unsafe function set_data( h as Handle )
		memory = h
	endfunction
endclass

' Up to 22 units and the 0 that follows them, or a __HeapText.  The last byte has
' 1 for a __HeapText, 2 * the number of units when they are here, and 64 * state:
'   0  All ASCII, without "\r\n", so each unit is a Char
'   1  In normalization form C, so that the units are compared as they are
'   2  Not normalized
'   3  Not known, which any text can be, and is then only slower
' All 0 is the empty text.  What is after the units that are here is always 0,
' so that comparing two texts can compare the words
class __TextStore layout union
	var text as Char8[const 24]
	var bytes as UInt8[const 24]
	var words as UInt64[const 3]
	var heap as __HeapText
endclass

' The remainder of the last word divided by it is the word without the state
private const __WithoutState = 4611686018427387904 as UInt64

' Text, stored as valid UTF-8.  Its elements are Chars.
'
' The compiler makes the Strings of literals itself, as constants, and reads the
' units of others, so it knows what store has.  Literals that are all ASCII are
' in read-only memory, so no function that only reads a String can change
' anything while its state is 0
class String unsafe sendable
	private var store as __TextStore
	' It is on the heap to keep Strings small, and only made for text that is not
	' ASCII, once its Chars are asked for
	private cache var places as __Boxed( of __CharPlaces )

	function String( )
	endfunction

	unsafe function String( other as String )
		var room = other.store.words[2]
		if ( room >> 56 ) % 2 = 0 or room % 72057594037927936 = 0 then
			' In the object, or a literal's
			store.words = other.store.words
		else
			set_units( std.sys.view( Char8, other.store.heap.data( ), other.store.heap.count ), other.text_state( ) )
		endif
	endfunction

	unsafe function ~String( )
		var room = store.words[2]
		if ( room >> 56 ) % 2 <> 0 and room % 72057594037927936 <> 0 then
			__Free( store.heap.data( ) )
		endif
	endfunction

	' Numbers and Booleans as text, e.g. 5 AS String.  Integers are in decimal,
	' such as -42.  Floats are the shortest text that reads back as the same
	' value, such as 0.1, 2.0, 1e+16, inf, -inf or nan
	unsafe function String( value as Int64 )
		if value < 0 then
			' The most negative value has no positive Int64, but value + 1 does
			set_decimal( ( ( -( value + 1 ) ) as UInt64 ) + 1, 1 )
		else
			set_decimal( value as UInt64, 0 )
		endif
	endfunction

	unsafe function String( value as UInt64 )
		set_decimal( value, 0 )
	endfunction

	unsafe function String( of T )( value as T ) where T is Int128 or T is UInt128
		var negative = value < ( 0 as T )
		var rest = 0 as UInt128
		if negative then
			rest = ( -( value + ( 1 as T ) ) ) as UInt128 + ( 1 as UInt128 )
		else
			rest = value as UInt128
		endif
		' From the last digit, 19 at a time, as a UInt64 is faster to divide
		var units = Char8[40]
		var at = 40
		const chunk = UInt128( 10000000000000000000 )
		while rest >= chunk
			var part = ( rest % chunk ) as UInt64
			rest = rest / chunk
			for n = 0 to 19
				at = at - 1
				units[at] = ( part % 10 + 48 ) as Char8
				part = part / 10
			next
		wend
		var first = rest as UInt64
		repeat
			at = at - 1
			units[at] = ( first % 10 + 48 ) as Char8
			first = first / 10
		until first = 0
		if negative then
			at = at - 1
			units[at] = 45 as Char8
		endif
		set_units( units.slice( at ), 0 )
	endfunction

	unsafe function String( value as Float64 )
		var buffer = Char8[32]
		set_units( __FloatUnits( buffer, __Float64ToChars( value, buffer, 32 ) ), 0 )
	endfunction

	unsafe function String( value as Float32 )
		var buffer = Char8[32]
		set_units( __FloatUnits( buffer, __Float32ToChars( value, buffer, 32 ) ), 0 )
	endfunction

	' true or false
	unsafe function String( value as Boolean )
		if value then
			append( "true" )
		else
			append( "false" )
		endif
	endfunction

	' Units that are not valid UTF-8 are a precondition violation
	unsafe function String( units as Char8[] )
		if __CheckUnits( units ) then
			set_units( units, 0 )
		else
			set_units( units, 3 )
		endif
	endfunction

	' The text whose UTF-8 is the bytes.  Bytes that are not valid UTF-8 are a
	' precondition violation; std.try_decode_utf8 is for those that might not be
	unsafe function String( bytes as Byte[] )
		var units = std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) )
		if __CheckUnits( units ) then
			set_units( units, 0 )
		else
			set_units( units, 3 )
		endif
	endfunction

	' For a new String.  Whether the bytes are valid UTF-8, which it then has
	unsafe function __Decode( bytes as Byte[] ) as Boolean
		var units = std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) )
		var state = __UnitsState( units )
		if state < 0 then
			return false
		endif
		set_units( units, state )
		return true
	endfunction

	' For a new String.  Every UInt64 has at most 20 digits, which fit in it
	private unsafe function set_decimal( magnitude as UInt64, sign as Int64 )
		' The digits come out last first, so they are counted before
		var length = sign + 1
		var rest = magnitude
		while rest >= 10
			rest = rest / 10
			length = length + 1
		wend
		var data = std.sys.handle_to( store.bytes )
		if sign = 1 then
			std.sys.store( data, 45 as Char8 )
		endif
		var at = length - 1
		rest = magnitude
		repeat
			std.sys.store( std.sys.offset( data, at ), ( rest % 10 + 48 ) as Char8 )
			rest = rest / 10
			at = at - 1
		until rest = 0
		store.bytes[23] = ( length * 2 ) as UInt8
	endfunction

	' For a new String, which gets no more room than it needs
	private unsafe function set_units( units as Char8[], state as Int64 )
		var count = units.size( )
		if count <= 22 then
			copy_to_handle( units, std.sys.handle_to( store.bytes ) )
			store.bytes[23] = ( count * 2 + state * 64 ) as UInt8
			return
		endif
		var data = __Malloc( count as UInt64 + 1 )
		if is_null( data ) then
			precondition_violation( "out of memory" )
		endif
		copy_to_handle( units, data )
		std.sys.store( std.sys.offset( data, count ), 0 as Char8 )
		store.heap.set_data( data )
		store.heap.count = count
		store.heap.room = count as UInt64 + ( ( 1 + state * 64 ) as UInt64 << 56 )
	endfunction

	' Whether the units of both are in the objects
	private unsafe function both_here( other as String ) as Boolean
		return ( store.bytes[23] | other.store.bytes[23] ) % 2 = 0
	endfunction

	' The number of units, and where they are
	private unsafe function unit_count( ) as Int64
		var last = store.bytes[23]
		if last % 2 = 0 then
			return ( last / 2 % 32 ) as Int64
		endif
		return store.heap.count
	endfunction

	private unsafe function first_unit( ) as Handle
		if store.bytes[23] % 2 = 0 then
			return std.sys.handle_of( store.bytes )
		endif
		return store.heap.data( )
	endfunction

	private unsafe function text_state( ) as Int64
		return ( store.bytes[23] / 64 ) as Int64
	endfunction

	' Sets the number of units, which are at first and there is room for, and what
	' is known of them
	private unsafe function set_length( first as Handle, count as Int64, state as Int64 )
		std.sys.store( std.sys.offset( first, count ), 0 as Char8 )
		if store.bytes[23] % 2 = 0 then
			store.bytes[23] = ( count * 2 + state * 64 ) as UInt8
			return
		endif
		store.heap.count = count
		' Only written when it changes, as room is read next and would wait for it
		var last = ( 1 + state * 64 ) as UInt8
		if store.bytes[23] <> last then
			store.bytes[23] = last
		endif
	endfunction

	' Where the units are, once they can be changed and there is room for count
	private unsafe function make_room( count as Int64 ) as Handle
		if store.bytes[23] % 2 = 0 then
			if count <= 22 then
				return std.sys.handle_to( store.bytes )
			endif
		elseif count <= ( store.heap.room % 72057594037927936 ) as Int64 then
			return store.heap.data( )
		endif
		return grow( count )
	endfunction

	private cold unsafe function grow( count as Int64 ) as Handle
		var last = store.bytes[23]
		var old = first_unit( )
		var size = unit_count( )
		var room = 0
		if last % 2 <> 0 then
			room = ( store.heap.room % 72057594037927936 ) as Int64
		endif
		' Text that has grown is likely to grow again
		var larger = std.math.max( std.math.max( room * 2, count ), 63 )
		var data as Handle
		if room > 1024 then
			data = __Realloc( old, larger as UInt64 + 1 )
		else
			' Quicker for small blocks
			data = __Malloc( larger as UInt64 + 1 )
		endif
		if is_null( data ) then
			precondition_violation( "out of memory" )
		endif
		if room <= 1024 then
			copy_to_handle( std.sys.view( Char8, old, size ), data )
			if room > 0 then
				__Free( old )
			endif
		endif
		store.heap.set_data( data )
		store.heap.count = size
		store.heap.room = larger as UInt64 + ( ( last / 64 * 64 + 1 ) as UInt64 << 56 )
		return data
	endfunction

	' The number of Chars
	unsafe function size( ) as Int64
		if text_state( ) = 0 then
			return unit_count( )
		elseif __HasBoxed( places ) then
			return places.value.count
		endif
		return count_chars( )
	endfunction

	private cold unsafe function count_chars( ) as Int64
		if not __HasBoxed( places ) then
			if unit_count( ) <= 22 then
				' Quicker than keeping it
				return __CountChars( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
			endif
			places.value = __FindChars( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endif
		return places.value.count
	endfunction

	unsafe function code_units( ) as Char8[]
		if store.bytes[23] % 2 <> 0 and store.heap.room % 72057594037927936 = 0 then
			return __BorrowUnits( store.heap.data( ), store.heap.count )
		endif
		return std.sys.view( Char8, first_unit( ), unit_count( ) )
	endfunction

	' The bytes of its UTF-8
	unsafe operator as Byte[]
		return std.sys.view( Byte, first_unit( ), unit_count( ) )
	endoperator

	' std.numeric.from_chars for a String, where start and the count are in Chars
	unsafe function __FromChars( value mutable, start as Int64 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= size( ), "start {} out of range for size {}", start, size( ) )
		if text_state( ) = 0 then
			return std.numeric.__FromUnits( std.sys.view( Char8, first_unit( ), unit_count( ) ), value, start )
		endif
		' Each Char of a number is one unit.  A Char with more, such as a digit
		' with an accent, ends it
		var number as Char8[]
		for n = start to size( )
			var unit = self[n].code_units( )
			if unit.size( ) <> 1 or not std.numeric.__InNumber( unit[0] ) then
				break
			endif
			number.append( unit[0] )
		next
		return std.numeric.__FromUnits( number, value, 0 )
	endfunction

	' Where the units are, until the text changes or ends, and how many
	unsafe function __FirstUnit( ) as Handle
		return first_unit( )
	endfunction

	function __UnitCount( ) as Int64
		return unit_count( )
	endfunction

	' Calls work with the units, which are not copied as those of code_units( ) are
	unsafe function read( of F )( work as F )
		work( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
	endfunction

	unsafe function code_points( ) as CodePoint[]
		return __CodePointsOf( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
	endfunction

	unsafe function append( other as String )
		var count = other.unit_count( )
		if store.bytes[23] = 1 and other.store.bytes[23] < 64 then
			' Both are ASCII, and this one is on the heap.  With room for it, only
			' the units and count are written
			var size = store.heap.count
			var room = ( store.heap.room % 72057594037927936 ) as Int64
			var data = std.sys.offset( store.heap.data( ), size )
			if other.store.bytes[23] % 2 = 0 then
				if size + 24 <= room and other.store.bytes[0] <> 10 then
					' The whole of store is quicker to copy than a number of units that
					' is not known.  What is past them is not used
					copy_to_handle( other.store.words, data )
					std.sys.store( std.sys.offset( data, count ), 0 as UInt8 )
					store.heap.count = size + count
					return
				endif
			elseif size + count <= room then
				var from = other.store.heap.data( )
				if std.sys.view( UInt8, from, 1 )[0] <> 10 then
					copy_to_handle( std.sys.view( UInt8, from, count ), data )
					std.sys.store( std.sys.offset( data, count ), 0 as UInt8 )
					store.heap.count = size + count
					return
				endif
			endif
		endif
		append_units( other.first_unit( ), count, other.text_state( ) )
	endfunction

	unsafe function append( value as Char )
		var unit = value.__AsciiUnit( )
		' "\r\n" is one Char
		if unit >= 0 and unit <> 10 and store.bytes[23] < 64 then
			var size = unit_count( )
			var data = make_room( size + 1 )
			std.sys.store( std.sys.offset( data, size ), unit as UInt8 )
			set_length( data, size + 1, 0 )
		else
			append( value as String )
		endif
	endfunction

	private cold unsafe function append_units( from as Handle, count as Int64, known as Int64 )
		var size = unit_count( )
		var state = 0
		if text_state( ) <> 0 or known <> 0 then
			state = 3
			forget_chars( )
		endif
		var data = make_room( size + count )
		if size > 0 and count > 0 then
			' "\r\n" is one Char
			if std.sys.view( UInt8, from, 1 )[0] = 10 then
				if std.sys.view( UInt8, std.sys.offset( data, size - 1 ), 1 )[0] = 13 then
					state = 3
				endif
			endif
		endif
		copy_to_handle( std.sys.view( UInt8, from, count ), std.sys.offset( data, size ) )
		set_length( data, size + count, state )
	endfunction

	private cold function forget_chars( )
		places = __Boxed( of __CharPlaces )( )
	endfunction

	unsafe operator []( index as Int64 ) as Char
		if text_state( ) = 0 then
			return Char( ( std.sys.view( UInt8, first_unit( ), unit_count( ) )[index] as UInt32 ) as CodePoint )
		endif
		return char_at( index )
	endoperator

	' [] of text that is not all ASCII
	private cold unsafe function char_at( index as Int64 ) as Char
		var start = start_of( index )
		var stop = __CharStop( std.sys.view( Char8, first_unit( ), unit_count( ) ), start )
		if __HasBoxed( places ) then
			places.value.cursor = index + 1
			places.value.offset = stop
		endif
		return __CharOf( std.sys.view( Char8, std.sys.offset( first_unit( ), start ), stop - start ) )
	endfunction

	unsafe operator []=( index as Int64, value as Char )
		var start = index
		var stop = index + 1
		var size = unit_count( )
		if text_state( ) <> 0 then
			start = start_of( index )
			stop = __CharStop( std.sys.view( Char8, first_unit( ), size ), start )
		elseif index < 0 or index >= size then
			__index_violation( index, size )
		endif
		var units = value.code_units( )
		var count = units.size( )
		var larger = size - ( stop - start ) + count
		var data = make_room( std.math.max( size, larger ) )
		copy_to_handle( std.sys.view( Char8, std.sys.offset( data, stop ), size - stop ), std.sys.offset( data, start + count ) )
		copy_to_handle( units, std.sys.offset( data, start ) )
		' A new "\r" or "\n" could be part of "\r\n"
		var state = 0
		if text_state( ) <> 0 or count > 1 or units[0] >= 128 as Char8 or units[0] = 13 as Char8 or units[0] = 10 as Char8 then
			state = 3
			forget_chars( )
		endif
		set_length( data, larger, state )
		' What is after the units in the object is always 0
		if store.bytes[23] % 2 = 0 then
			for n = larger to size
				store.bytes[n] = 0
			next
		endif
	endoperator

	' The offset of a Char's first unit, in text that is not all ASCII
	private unsafe function start_of( index as Int64 ) as Int64
		if not __HasBoxed( places ) and unit_count( ) > 8 then
			places.value = __FindChars( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endif
		if index < 0 or index >= size( ) then
			__index_violation( index, size( ) )
		endif
		var at = 0
		var offset = 0
		if __HasBoxed( places ) then
			if index >= 64 then
				at = index - index % 64
				offset = places.value.starts[index / 64]
			endif
			if places.value.cursor > at and places.value.cursor <= index then
				at = places.value.cursor
				offset = places.value.offset
			endif
		endif
		while at < index
			offset = __CharStop( std.sys.view( Char8, first_unit( ), unit_count( ) ), offset )
			at = at + 1
		wend
		return offset
	endfunction

	' The units with canonically equivalent text written the same way
	private unsafe function normalized( ) as Char8[]
		if is_normal( ) then
			return code_units( )
		endif
		return __utf8proc_NFC( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
	endfunction

	' Whether normalized( ) would be the units.  Most text is, and finding out
	' takes as long as normalizing it, so that is only done once
	private unsafe function is_normal( ) as Boolean
		if text_state( ) = 3 then
			find_normal( )
		endif
		return text_state( ) < 2
	endfunction

	' What is known of the text is not part of it, as with a CACHE VAR, so this
	' does not change the String and writes to it with handle_of
	private cold unsafe function find_normal( )
		var known = 2
		if __IsNormal( std.sys.view( Char8, first_unit( ), unit_count( ) ) ) then
			known = 1
		endif
		var last = ( store.bytes[23] % 64 ) as Int64 + known * 64
		std.sys.store( std.sys.offset( std.sys.handle_of( store.bytes ), 23 ), last as UInt8 )
	endfunction

	' Writes the text and a new line to a file, without copying it.  Gives FALSE
	' when it fails
	unsafe function __WriteLine( file as Int32 ) as Boolean
		return __WriteAllLine( file, std.sys.view( Char8, first_unit( ), unit_count( ) ) )
	endfunction

	' Writes the units, with no new line, as __WriteLine does
	unsafe function __Write( file as Int32 ) as Boolean
		return __WriteAll( file, std.sys.view( Char8, first_unit( ), unit_count( ) ) )
	endfunction

	' Writes the units to a C FILE *.  Gives FALSE when it fails
	unsafe function __WriteTo( file as Handle ) as Boolean
		var count = unit_count( ) as UInt64
		return count = 0 or __FWriteUnits( std.sys.view( Char8, first_unit( ), unit_count( ) ), 1, count, file ) = count
	endfunction

	' Whether they are equal, which is quicker to find than their order
	unsafe function __Same( other as String ) as Boolean
		if is_normal( ) and other.is_normal( ) then
			if both_here( other ) then
				return ( store.words[0] ^ other.store.words[0] ) | ( store.words[1] ^ other.store.words[1] ) | ( ( store.words[2] ^ other.store.words[2] ) % __WithoutState ) = 0
			endif
			var count = unit_count( )
			return count = other.unit_count( ) and __CompareAt( first_unit( ), count, other.first_unit( ), count ) = 0
		endif
		return __Compare( other ) = 0
	endfunction

	' Whether the text is count units, which are all ASCII
	unsafe function __IsText( units as Handle, count as Int64 ) as Boolean
		if is_normal( ) then
			return unit_count( ) = count and __SameUnits( first_unit( ), units, count )
		endif
		' A few characters that are not ASCII are the same as ones that are
		return __CompareUnits( normalized( ), std.sys.view( Char8, units, count ) ) = 0
	endfunction

	' Texts that are equal have the same normalized units
	unsafe function __Hash( ) as UInt64
		if is_normal( ) then
			return __HashUnits( first_unit( ), unit_count( ) )
		endif
		var units = normalized( )
		return __HashUnits( std.sys.handle_of( units ), units.size( ) )
	endfunction

	unsafe function __Compare( other as String ) as Int32
		if is_normal( ) and other.is_normal( ) then
			if both_here( other ) then
				' Both are here, with 0 after their units.  As numbers with the first
				' unit highest they are in the order of the text, then of its size
				if store.words[0] <> other.store.words[0] then
					return __ByteSwap( store.words[0] ) <=> __ByteSwap( other.store.words[0] )
				elseif store.words[1] <> other.store.words[1] then
					return __ByteSwap( store.words[1] ) <=> __ByteSwap( other.store.words[1] )
				endif
				return __ByteSwap( store.words[2] % __WithoutState ) <=> __ByteSwap( other.store.words[2] % __WithoutState )
			endif
			return __CompareAt( first_unit( ), unit_count( ), other.first_unit( ), other.unit_count( ) )
		endif
		return __CompareUnits( normalized( ), other.normalized( ) )
	endfunction
endclass

operator +( lhs as String, rhs as String ) precedence 4 as String
	var result = lhs
	result.append( rhs )
	return result
endoperator

operator +( lhs as String, rhs as Char ) precedence 4 as String
	var result = lhs
	result.append( rhs )
	return result
endoperator

operator <=>( lhs as String, rhs as String ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator =( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( lhs as String, rhs as String ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator

operator <( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <=( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator >( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >=( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator

operator <=>( lhs as Char, rhs as Char ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator =( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) = 0
endoperator

operator <>( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <> 0
endoperator

operator <( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <=( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator >( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >=( lhs as Char, rhs as Char ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator

' ----------------------------------------------------------------------------
' Input and output
' ----------------------------------------------------------------------------

namespace std
	' Whether a value is an array of Byte.  It converts to a String, but might not
	' be text, and printing it should not end the program
	function __IsBytes( value ) as Boolean
		if std.refl.valid( std.refl.rank( std.refl.typeof( value ) ) ) then
			return std.refl.elementtype( std.refl.typeof( value ) ) is Byte
		endif
		return false
	endfunction

	' The text Format and Print give a value: its AS String when it has one,
	' such as a number or a CLASS with OPERATOR AS String, the elements of an
	' array, the two hex digits of a Byte, the public member variables of any other
	' CLASS, and otherwise its type's name
	function __Text( value ) as String
		if std.refl.valid( value as String ) and not std.__IsBytes( value ) then
			return value as String
		elseif std.refl.typeof( value ) is Byte then
			const digits = "0123456789abcdef"
			var number = value as UInt8 as Int64
			return ( digits[number / 16] as String ) + digits[number % 16]
		elseif std.refl.valid( std.refl.rank( std.refl.typeof( value ) ) ) then
			var text = "{"
			var first = true
			foreach element in value
				if not first then
					text.append( ", " )
				endif
				first = false
				text.append( std.__Text( element ) )
			next
			text.append( "}" )
			return text
		elseif std.refl.valid( value.size( ) ) and std.refl.valid( value[0] ) then
			' A container: a CLASS with size( ) and OPERATOR []
			var text = "{"
			for n = 0 to value.size( )
				if n > 0 then
					text.append( ", " )
				endif
				text.append( std.__Text( value[n] ) )
			next
			text.append( "}" )
			return text
		elseif std.refl.isclass( std.refl.typeof( value ) ) then
			var text = std.refl.typename( value ) + " {"
			var first = true
			foreach m in std.refl.members( std.refl.typeof( value ) )
				if not first then
					text.append( "," )
				endif
				first = false
				text.append( " " + m.name + " = " + std.__Text( std.refl.member( value, m ) ) )
			next
			text.append( " }" )
			return text
		endif
		return "<" + std.refl.typename( value ) + ">"
	endfunction

	' What a {} of a format says: which argument, and how its text is laid out.
	' align is <, > or ^, or 0 for the default, and kind is x, X, o, b or e, or 0
	class __FormatSpec
		var index = 0
		var fill = " "
		var align = 0 as Char8
		var plus = false
		var alternate = false
		var zero = false
		var width = -1
		var precision = -1
		var kind = 0 as Char8
		' From a % to the end of the {}, for a value's format( ), or ""
		var pattern = ""
		' The {} as written, for errors
		var text = ""
	endclass

	' A format split into the text between its {}s and what each {} says
	class __ParsedFormat
		var pieces as String[]
		var specs as std.__FormatSpec[]
	endclass

	' A unit of units, or 0 past the end
	function __UnitAt( units as Char8[], at as Int64 ) as Char8
		if at < 0 or at >= units.size( ) then
			return 0 as Char8
		endif
		return units[at]
	endfunction

	' The digits from at on, as a number, moving at past them.  Gives -1 when
	' there are none
	function __FormatNumber( units as Char8[], at as Int64 mutable ) as Int64
		var result = -1
		while std.__UnitAt( units, at ) >= 48 as Char8 and std.__UnitAt( units, at ) <= 57 as Char8
			if result < 0 then
				result = 0
			endif
			result = result * 10 + ( units[at] as UInt8 - 48 ) as Int64
			at = at + 1
		wend
		return result
	endfunction

	' Whether a unit is <, > or ^
	function __IsAlign( unit as Char8 ) as Boolean
		return unit = 60 as Char8 or unit = 62 as Char8 or unit = 94 as Char8
	endfunction

	' Splits format into the text between its {}s, of which there is one more
	' than {}s, and what each {} says.  {{ and }} are { and }.  Gives why it is
	' not a format, such as a { that does not end, or "" when it is one
	function __ParseFormat( format as String, pieces as String[] mutable, specs as std.__FormatSpec[] mutable ) as String
		var units = format.code_units( )
		var piece as Char8[]
		var next_index = 0
		var at = 0
		while at < units.size( )
			var unit = units[at]
			if unit = 125 as Char8 then
				if std.__UnitAt( units, at + 1 ) <> 125 as Char8 then
					return "a } on its own is written }}"
				endif
				piece.append( unit )
				at = at + 2
				continue
			endif
			if unit <> 123 as Char8 then
				piece.append( unit )
				at = at + 1
				continue
			endif
			if std.__UnitAt( units, at + 1 ) = 123 as Char8 then
				piece.append( unit )
				at = at + 2
				continue
			endif
			var start = at
			at = at + 1
			var spec = std.__FormatSpec( )
			spec.index = std.__FormatNumber( units, at )
			if spec.index < 0 then
				spec.index = next_index
				next_index = next_index + 1
			endif
			if std.__UnitAt( units, at ) = 58 as Char8 then
				at = at + 1
				' A fill is the one UTF-8 sequence before an alignment
				var lead = std.__UnitAt( units, at ) as UInt8
				var length = 1
				if lead >= 240 then
					length = 4
				elseif lead >= 224 then
					length = 3
				elseif lead >= 192 then
					length = 2
				endif
				if lead <> 0 and std.__IsAlign( std.__UnitAt( units, at + length ) ) then
					var fill as Char8[]
					for n = 0 to length
						fill.append( units[at + n] )
					next
					spec.fill = String( fill )
					spec.align = units[at + length]
					at = at + length + 1
				elseif std.__IsAlign( std.__UnitAt( units, at ) ) then
					spec.align = units[at]
					at = at + 1
				endif
				if std.__UnitAt( units, at ) = 43 as Char8 then
					spec.plus = true
					at = at + 1
				endif
				if std.__UnitAt( units, at ) = 35 as Char8 then
					spec.alternate = true
					at = at + 1
				endif
				if std.__UnitAt( units, at ) = 48 as Char8 then
					spec.zero = true
					at = at + 1
				endif
				spec.width = std.__FormatNumber( units, at )
				if std.__UnitAt( units, at ) = 46 as Char8 then
					at = at + 1
					spec.precision = std.__FormatNumber( units, at )
					if spec.precision < 0 then
						return "a . in a spec is followed by the precision"
					endif
				endif
				var kind = std.__UnitAt( units, at )
				if kind = 120 as Char8 or kind = 88 as Char8 or kind = 111 as Char8 or kind = 98 as Char8 or kind = 101 as Char8 then
					spec.kind = kind
					at = at + 1
				elseif kind = 37 as Char8 then
					var pattern as Char8[]
					while at < units.size( ) and units[at] <> 125 as Char8
						pattern.append( units[at] )
						at = at + 1
					wend
					spec.pattern = String( pattern )
				endif
			endif
			if at >= units.size( ) then
				return "a { does not end with }"
			endif
			if units[at] <> 125 as Char8 then
				return "the spec of the {} at unit " + ( start + 1 ) as String + " is not one.  Specs are [[fill]align][+][#][0][width][.precision][type] or [[fill]align][width]%pattern, and {{ is a {"
			endif
			at = at + 1
			var shown as Char8[]
			for n = start to at
				shown.append( units[n] )
			next
			spec.text = String( shown )
			pieces.append( String( piece ) )
			piece = Char8[0]
			specs.append( spec )
		wend
		pieces.append( String( piece ) )
		return ""
	endfunction

	' text padded to the spec's width with its fill.  Numbers go to the right
	' unless the spec says otherwise, and anything else to the left
	function __Pad( text as String, spec as std.__FormatSpec, number as Boolean ) as String
		var count = spec.width - text.size( )
		if count <= 0 then
			return text
		endif
		var align = spec.align
		if align = 0 as Char8 and number then
			align = 62 as Char8
		endif
		var before = 0
		if align = 62 as Char8 then
			before = count
		elseif align = 94 as Char8 then
			before = count / 2
		endif
		var result = ""
		for n = 0 to before
			result.append( spec.fill )
		next
		result.append( text )
		for n = before to count
			result.append( spec.fill )
		next
		return result
	endfunction

	' A number's sign, prefix and digits laid out: 0 puts zeros between the sign
	' and the digits, and otherwise it is padded
	function __NumberLayout( negative as Boolean, prefix as String, digits as String, spec as std.__FormatSpec ) as String
		var sign = ""
		if negative then
			sign = "-"
		elseif spec.plus then
			sign = "+"
		endif
		if spec.zero and spec.align = 0 as Char8 then
			var zeros = spec.width - sign.size( ) - prefix.size( ) - digits.size( )
			var result = sign + prefix
			for n = 0 to zeros
				result.append( "0" )
			next
			result.append( digits )
			return result
		endif
		return std.__Pad( sign + prefix + digits, spec, true )
	endfunction

	' An integer's digits in the base the spec's type says: x, X, o or b, or
	' 10.  A precision or the type e is a precondition violation
	function __IntegerText( of U )( magnitude as U, negative as Boolean, spec as std.__FormatSpec ) as String
		if spec.precision >= 0 or spec.kind = 101 as Char8 then
			precondition_violation( "format gives an integer a precision or the type e" )
		endif
		var base = 10 as U
		var prefix = ""
		var letters = 87 as U
		if spec.kind = 120 as Char8 then
			base = 16 as U
			prefix = "0x"
		elseif spec.kind = 88 as Char8 then
			base = 16 as U
			prefix = "0X"
			letters = 55 as U
		elseif spec.kind = 111 as Char8 then
			base = 8 as U
			prefix = "0o"
		elseif spec.kind = 98 as Char8 then
			base = 2 as U
			prefix = "0b"
		endif
		if not spec.alternate then
			prefix = ""
		endif
		var digits as Char8[]
		var rest = magnitude
		repeat
			var digit = rest % base
			if digit < ( 10 as U ) then
				digits.append( ( digit + ( 48 as U ) ) as Char8 )
			else
				digits.append( ( digit + letters ) as Char8 )
			endif
			rest = rest / base
		until rest = ( 0 as U )
		' They came out last first
		var count = digits.size( )
		for n = 0 to count / 2
			swap( digits[n], digits[count - 1 - n] )
		next
		return std.__NumberLayout( negative, prefix, String( digits ), spec )
	endfunction

	function __NumberText( value as Int64, spec as std.__FormatSpec ) as String
		if value < 0 then
			return std.__IntegerText( ( -( value + 1 ) ) as UInt64 + 1, true, spec )
		endif
		return std.__IntegerText( value as UInt64, false, spec )
	endfunction

	function __NumberText( value as UInt64, spec as std.__FormatSpec ) as String
		return std.__IntegerText( value, false, spec )
	endfunction

	function __NumberText( of T )( value as T, spec as std.__FormatSpec ) as String where T is Int128 or T is UInt128
		if value < ( 0 as T ) then
			return std.__IntegerText( ( -( value + ( 1 as T ) ) ) as UInt128 + ( 1 as UInt128 ), true, spec )
		endif
		return std.__IntegerText( value as UInt128, false, spec )
	endfunction

	' A float's text, which is the shortest that reads back unless the spec
	' gives a precision or the type e
	function __FloatLayout( text as String, spec as std.__FormatSpec ) as String
		if spec.kind <> 0 as Char8 and spec.kind <> 101 as Char8 then
			precondition_violation( "format gives a floating point number a type for integers" )
		endif
		var units = text.code_units( )
		if units.size( ) > 0 and units[0] = 45 as Char8 then
			var digits as Char8[]
			for n = 1 to units.size( )
				digits.append( units[n] )
			next
			return std.__NumberLayout( true, "", String( digits ), spec )
		endif
		return std.__NumberLayout( false, "", text, spec )
	endfunction

	unsafe function __PreciseText( value as Float64, spec as std.__FormatSpec ) as String
		var units = Char8[320 + spec.precision]
		var count = __Float64ToCharsPrecise( value, units, units.size( ), spec.precision, spec.kind = 101 as Char8 )
		units.resize( count )
		return String( units )
	endfunction

	unsafe function __PreciseText( value as Float32, spec as std.__FormatSpec ) as String
		var units = Char8[320 + spec.precision]
		var count = __Float32ToCharsPrecise( value, units, units.size( ), spec.precision, spec.kind = 101 as Char8 )
		units.resize( count )
		return String( units )
	endfunction

	function __NumberText( value as Float64, spec as std.__FormatSpec ) as String
		if spec.precision < 0 and spec.kind = 0 as Char8 then
			return std.__FloatLayout( value as String, spec )
		endif
		return std.__FloatLayout( std.__PreciseText( value, spec ), spec )
	endfunction

	function __NumberText( value as Float32, spec as std.__FormatSpec ) as String
		if spec.precision < 0 and spec.kind = 0 as Char8 then
			return std.__FloatLayout( value as String, spec )
		endif
		return std.__FloatLayout( std.__PreciseText( value, spec ), spec )
	endfunction

	' The text of a value laid out as a {} says
	function __Formatted( value, spec as std.__FormatSpec ) as String
		if spec.pattern <> "" then
			if std.refl.valid( value.format( spec.pattern ) ) then
				if spec.plus or spec.alternate or spec.zero or spec.precision >= 0 then
					precondition_violation( "format combines a %pattern with +, #, 0 or a precision" )
				endif
				return std.__Pad( value.format( spec.pattern ), spec, false )
			endif
			precondition_violation( "format gives a %pattern to a type that has none" )
		endif
		if std.refl.valid( std.__NumberText( value, spec ) ) then
			return std.__NumberText( value, spec )
		endif
		' The rest are for numbers
		if spec.plus or spec.alternate or spec.zero or spec.kind <> 0 as Char8 then
			precondition_violation( "format gives +, #, 0 or a type to something that is not a number" )
		endif
		var text = std.__Text( value )
		if spec.precision >= 0 and text.size( ) > spec.precision then
			' At most precision Chars
			var shorter = ""
			for n = 0 to spec.precision
				shorter.append( text[n] )
			next
			text = shorter
		endif
		return std.__Pad( text, spec, false )
	endfunction

	' The text of a parsed format, with each {} replaced by its argument's
	function __Assemble( known as std.__ParsedFormat, ...args ) as String
		var texts = String[known.specs.size( )]
		var k = 0
		foreach a in args
			for n = 0 to known.specs.size( )
				if known.specs[n].index = k then
					texts[n] = std.__Formatted( a, known.specs[n] )
				endif
			next
			k = k + 1
		next
		var result = known.pieces[0]
		for n = 0 to known.specs.size( )
			if known.specs[n].index >= args.size( ) then
				precondition_violation( "format uses an argument that was not given" )
			endif
			result.append( texts[n] )
			result.append( known.pieces[n + 1] )
		next
		return result
	endfunction

	' What is wrong with a pattern of % and a letter each, as for C's strftime, or
	' "".  letters are those that can be used, or "*" for any that a time has.
	' One that is read can have a width, such as %5Y
	function __PatternProblem( pattern as String, letters as String, reading as Boolean ) as String
		var units = pattern.code_units( )
		var shown = letters.code_units( )
		var known = "aAbBcCdDeFgGhHIjmMnpqQrRStTuUVwWxXyYzZ%".code_units( )
		if reading then
			known = "aAbBcCdDeFgGhHIjmMnprRStTuUVwWxXyYzZ%".code_units( )
		endif
		var at = 0
		while at < units.size( )
			if units[at] <> 37 as Char8 then
				at = at + 1
				continue
			endif
			var start = at
			at = at + 1
			if reading then
				if std.__FormatNumber( units, at ) = 0 then
					return "a width of 0 leaves nothing to read"
				endif
			endif
			var modifier = std.__UnitAt( units, at ) as UInt8 as Int64
			if modifier = 69 or modifier = 79 then
				at = at + 1
			endif
			if at >= units.size( ) then
				return "a % is followed by a letter, and %% is a %"
			endif
			var letter = units[at]
			at = at + 1
			var allowed = known.contains( letter )
			if modifier = 79 then
				allowed = "dDeHImMSuUVwWyz".code_units( ).contains( letter )
			elseif modifier = 69 then
				allowed = "cCxXyYz".code_units( ).contains( letter )
			endif
			var shows = letters = "*" or shown.contains( letter ) or letter = 110 as Char8 or letter = 116 as Char8 or letter = 37 as Char8
			if allowed and shows then
				continue
			endif
			if letter as UInt8 >= 128 then
				return "a % is followed by a letter, and %% is a %"
			endif
			var part = String( units.slice( start, at - start ) )
			if not allowed then
				return part + " is not one of the letters of a pattern"
			endif
			return "it has nothing for " + part + " to show"
		wend
		return ""
	endfunction

	' Whether a type, by its name, is an integer or a float
	function __IsIntegerName( name as String ) as Boolean
		return name = "Int8" or name = "Int16" or name = "Int32" or name = "Int64" or name = "Int128" or name = "UInt8" or name = "UInt16" or name = "UInt32" or name = "UInt64" or name = "UInt128"
	endfunction

	function __IsFloatName( name as String ) as Boolean
		return name = "Float32" or name = "Float64"
	endfunction

	' Parses format, and checks it against its arguments' types, which kinds
	' lists, each followed by ;.  Each mistake is a compile error that names
	' the function called, as this runs while compiling
	function __CheckFormat( name as String, format as String, kinds as String ) as std.__ParsedFormat
		var known as std.__ParsedFormat
		var problem = std.__ParseFormat( format, known.pieces, known.specs )
		var start = "The format \"" + format + "\" of " + name + ": "
		if problem <> "" then
			std.compile_error( start + problem )
		endif
		var types as String[]
		var type_units as Char8[]
		foreach unit in kinds.code_units( )
			if unit = 59 as Char8 then
				types.append( String( type_units ) )
				type_units = Char8[0]
			else
				type_units.append( unit )
			endif
		next
		foreach spec in known.specs
			if spec.index >= types.size( ) then
				var count = "are only " + types.size( ) as String + " arguments"
				if types.size( ) = 1 then
					count = "is only 1 argument"
				endif
				std.compile_error( start + spec.text + " is argument " + spec.index as String + ", but there " + count )
			endif
			' A type with a format( ) has | and its letters after its name
			var type_name = types[spec.index]
			var letters = ""
			var bar = type_name.code_units( ).find( 124 as Char8 )
			if bar.has_value( ) then
				letters = String( type_name.code_units( ).slice( bar.value( ) + 1 ) )
				type_name = String( type_name.code_units( ).slice( 0, bar.value( ) ) )
			endif
			var integer = std.__IsIntegerName( type_name )
			var floating = std.__IsFloatName( type_name )
			var described = start + spec.text + " is for argument " + spec.index as String + ", whose type is " + type_name + ", but "
			if spec.pattern <> "" then
				if letters = "" then
					std.compile_error( described + "a % pattern is for dates, times and classes with a format( pattern )" )
				endif
				if spec.precision >= 0 then
					std.compile_error( described + "a % pattern has no precision" )
				endif
				if letters <> "?" then
					var wrong = std.__PatternProblem( spec.pattern, letters, false )
					if wrong <> "" then
						std.compile_error( described + wrong )
					endif
				endif
			endif
			if not integer and not floating and ( spec.plus or spec.alternate or spec.zero or spec.kind <> 0 as Char8 ) then
				std.compile_error( described + "+, #, 0 and a type are for numbers" )
			endif
			if integer and ( spec.precision >= 0 or spec.kind = 101 as Char8 ) then
				std.compile_error( described + "an integer has no precision or e" )
			endif
			if floating and spec.kind <> 0 as Char8 and spec.kind <> 101 as Char8 then
				std.compile_error( described + "x, X, o and b are for integers" )
			endif
		next
		return known
	endfunction

	' A format known while compiling, parsed and checked then.  The type name
	' of each argument is added to kinds, then all are checked at once
	function __KnownFormat( of First )( name as String const, format as String const, kinds as String const, first as First, ...rest ) as std.__ParsedFormat
		if std.refl.can_evaluate( kinds ) then
			if std.refl.valid( first.format( "" ) ) then
				' The letters of a pattern that the type has something to show for, or
				' ? when its patterns are its own
				if std.refl.valid( First.__letters ) then
					const with_letters = kinds + std.refl.typename( first ) + "|" + First.__letters + ";"
					return std.__KnownFormat( name, format, with_letters, ...rest )
				else
					const with_any = kinds + std.refl.typename( first ) + "|?;"
					return std.__KnownFormat( name, format, with_any, ...rest )
				endif
			else
				const more = kinds + std.refl.typename( first ) + ";"
				return std.__KnownFormat( name, format, more, ...rest )
			endif
		endif
		return std.__ParsedFormat( )
	endfunction

	function __KnownFormat( name as String const, format as String const, kinds as String const ) as std.__ParsedFormat
		if std.refl.can_evaluate( kinds ) then
			const known = std.__CheckFormat( name, format, kinds )
			return known
		endif
		return std.__ParsedFormat( )
	endfunction

	' Format, for the function name called.  A format known while compiling is
	' parsed and checked then; any other when the program runs, where a mistake
	' is a precondition violation
	function __Format( name as String const, format as String const, ...args ) as String
		if std.refl.can_evaluate( format ) then
			var known = std.__KnownFormat( name, format, "", ...args )
			return std.__Assemble( known, ...args )
		endif
		var parsed as std.__ParsedFormat
		var problem = std.__ParseFormat( format, parsed.pieces, parsed.specs )
		if problem <> "" then
			precondition_violation( problem )
		endif
		return std.__Assemble( parsed, ...args )
	endfunction

	' format with each {} replaced by the text of the next of args, and each
	' {n} by the text of args[n], laid out as its spec says, e.g. {:>8.2}
	function format( format as String const, ...args ) as String
		return std.__Format( "std.format", format, ...args )
	endfunction
endnamespace

namespace std.io
	' Writes the text of a value to standard output, as it is, with no new line.
	' It is written directly, not kept in a buffer, so it is not lost if the
	' program ends abruptly
	function print( value )
	    if std.refl.typeof( value ) is String then
	        value.__Write( 1 )
	    else
		    std.__Text( value ).__Write( 1 )
		endif
	endfunction

	' Writes std.format( format, ... ) to standard output
	function print( format as String const, first, ...rest )
		std.__Format( "std.io.print", format, first, ...rest ).__Write( 1 )
	endfunction

	' The same, followed by a new line
	function println( value )
	    if std.refl.typeof( value ) is String then
	        value.__WriteLine( 1 )
	    else
		    std.__Text( value ).__WriteLine( 1 )
		endif
	endfunction

	function println( format as String const, first, ...rest )
		std.__Format( "std.io.println", format, first, ...rest ).__WriteLine( 1 )
	endfunction

	' A new line
	function println( )
		"".__WriteLine( 1 )
	endfunction

	' Writes text and a new line to standard error, directly, as Print does
	function print_error( text as String )
		text.__WriteLine( 2 )
	endfunction
endnamespace

' ----------------------------------------------------------------------------
' Numbers from text
' ----------------------------------------------------------------------------

' Reads the float that starts at units[start], and gives how many units it has.
' status is that of a ParseResult, and value is only changed when it is 0
declare function __Float64FromUnits lib "basically_runtime" alias "basically_float64_from_chars" ( units as Char8[], size as Int64, start as Int64, value as Float64 mutable, status as Int32 mutable ) as Int64
declare function __Float32FromUnits lib "basically_runtime" alias "basically_float32_from_chars" ( units as Char8[], size as Int64, start as Int64, value as Float32 mutable, status as Int32 mutable ) as Int64
declare function __Float64FromBytes lib "basically_runtime" alias "basically_float64_from_chars" ( units as Byte[], size as Int64, start as Int64, value as Float64 mutable, status as Int32 mutable ) as Int64
declare function __Float32FromBytes lib "basically_runtime" alias "basically_float32_from_chars" ( units as Byte[], size as Int64, start as Int64, value as Float32 mutable, status as Int32 mutable ) as Int64

namespace std.numeric
	' What from_chars did
	class ParseResult
		const parsed = 0
		const not_a_number = 1
		const out_of_range = 2

		' How many elements the number has, from start on.  0 when there is none
		var count = 0
		' One of the constants above
		var status = 0

		function ParseResult( )
		endfunction

		function ParseResult( count as Int64, status as Int64 )
			self.count = count
			self.status = status
		endfunction

		function ok( ) as Boolean
			return status = parsed
		endfunction
	endclass

	' Reads the number that starts at start, of value's type, as C++'s
	' std::from_chars does: the longest text that is a number, in decimal, with
	' a - when negative.  A + or a space before it is not part of a number, and
	' the locale is never used.  value is only changed when there is a number
	' that fits its type.  A start past the end is a precondition violation
	function from_chars( text as String, value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= text.size( ), "start {} out of range for size {}", start, text.size( ) )
		return text.__FromChars( value, start )
	endfunction

	function from_chars( units as Char8[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__FromUnits( units, value, start )
	endfunction

	' The bytes are ASCII text
	function from_chars( bytes as Byte[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= bytes.size( ), "start {} out of range for size {}", start, bytes.size( ) )
		return std.numeric.__FromUnits( bytes, value, start )
	endfunction

	' Whether unit can be in a number, including inf, nan and nan(1)
	function __InNumber( unit as Char8 ) as Boolean
		var c = unit as UInt8 as Int64
		return ( c >= 48 and c <= 57 ) or ( c >= 65 and c <= 90 ) or ( c >= 97 and c <= 122 ) or c = 43 or c = 45 or c = 46 or c = 95 or c = 40 or c = 41
	endfunction

	' units is a Char8[] or a Byte[]
	function __FromUnits( units, value mutable, start as Int64 ) as std.numeric.ParseResult
		Pre( start >= 0 and start <= units.size( ), "start {} out of range for size {}", start, units.size( ) )
		return std.numeric.__ParseNumber( units, value, start )
	endfunction

	unsafe function __ParseNumber( units as Char8[], value as Float64 mutable, start as Int64 ) as std.numeric.ParseResult
		var status = 0 as Int32
		var count = __Float64FromUnits( units, units.size( ), start, value, status )
		return std.numeric.ParseResult( count, status )
	endfunction

	unsafe function __ParseNumber( units as Char8[], value as Float32 mutable, start as Int64 ) as std.numeric.ParseResult
		var status = 0 as Int32
		var count = __Float32FromUnits( units, units.size( ), start, value, status )
		return std.numeric.ParseResult( count, status )
	endfunction

	unsafe function __ParseNumber( units as Byte[], value as Float64 mutable, start as Int64 ) as std.numeric.ParseResult
		var status = 0 as Int32
		var count = __Float64FromBytes( units, units.size( ), start, value, status )
		return std.numeric.ParseResult( count, status )
	endfunction

	unsafe function __ParseNumber( units as Byte[], value as Float32 mutable, start as Int64 ) as std.numeric.ParseResult
		var status = 0 as Int32
		var count = __Float32FromBytes( units, units.size( ), start, value, status )
		return std.numeric.ParseResult( count, status )
	endfunction

	' Integers
	function __ParseNumber( units, value mutable, start as Int64 ) as std.numeric.ParseResult
		alias Kind = std.refl.typeof( value )
		var zero = 0 as Kind
		var ten = 10 as Kind
		var at = start
		var negative = false
		' Only a signed type can have a -
		if Kind.Min < zero and at < units.size( ) then
			if units[at] as UInt8 = 45 as UInt8 then
				negative = true
				at = at + 1
			endif
		endif
		var first = at
		var result = zero
		var fits = true
		while at < units.size( )
			var unit = units[at] as UInt8
			if unit < 48 as UInt8 or unit > 57 as UInt8 then
				break
			endif
			' All of the digits are read, even when they do not fit
			if fits then
				var digit = ( unit - 48 as UInt8 ) as Kind
				if mul_overflows( result, ten ) then
					fits = false
				else
					result = result * ten
					' A negative number is made downwards, as the lowest value has no
					' positive one
					if negative then
						fits = not sub_overflows( result, digit )
						result = result.sub_wrapped( digit )
					else
						fits = not add_overflows( result, digit )
						result = result.add_wrapped( digit )
					endif
				endif
			endif
			at = at + 1
		wend
		if at = first then
			return std.numeric.ParseResult( 0, std.numeric.ParseResult.not_a_number )
		endif
		if not fits then
			return std.numeric.ParseResult( at - start, std.numeric.ParseResult.out_of_range )
		endif
		value = result
		return std.numeric.ParseResult( at - start, std.numeric.ParseResult.parsed )
	endfunction
endnamespace

' ----------------------------------------------------------------------------
' Files
' ----------------------------------------------------------------------------
' Built on C's FILE *.  A failure, such as a file that does not exist or a full
' disk, throws an ErrorType with C's errno as its code, and why as its message

declare function __FOpen lib "c" alias "fopen" ( path as CString, mode as CString ) as Handle
declare function __FClose lib "c" alias "fclose" ( file as Handle ) as Int32
declare function __FFlush lib "c" alias "fflush" ( file as Handle ) as Int32
declare function __FError lib "c" alias "ferror" ( file as Handle ) as Int32
declare function __FReadUnits lib "c" alias "fread" ( units as Char8[] mutable, size as UInt64, count as UInt64, file as Handle ) as UInt64
declare function __FWriteUnits lib "c" alias "fwrite" ( units as Char8[], size as UInt64, count as UInt64, file as Handle ) as UInt64
declare function __FWriteBytes lib "c" alias "fwrite" ( bytes as Byte[], size as UInt64, count as UInt64, file as Handle ) as UInt64
declare function __Remove lib "c" alias "remove" ( path as CString ) as Int32
declare function __PError lib "c" alias "perror" ( text as CString )
declare function __ErrnoLocation lib "c" alias "__errno_location" ( ) as Handle
declare function __StrError lib "c" alias "strerror" ( code as Int32 ) as Handle
declare function __StrLen lib "c" alias "strlen" ( text as Handle ) as UInt64
declare function __UnitsToBytes lib "c" alias "memcpy" ( bytes as Byte[] mutable, units as Char8[], count as UInt64 ) as Handle
declare function __WriteFile lib "c" alias "write" ( file as Int32, bytes as Byte[], count as UInt64 ) as Int64
declare function __ReadStandardInput lib "c" alias "read" ( file as Int32, units as Char8[] mutable, count as UInt64 ) as Int64
declare function __FileMap lib "basically_runtime" alias "basically_file_map" ( path as CString, memory as Handle mutable, count as Int64 mutable ) as Handle
declare function __FileUnmap lib "basically_runtime" alias "basically_file_unmap" ( file as Handle )

' Throws an ErrorType for what failed on path, with C's errno and reason.
' errno is read first, as other calls can change it
unsafe function __FileFailed( what as String, path as String )
	var code as Int32[]
	copy_from_handle( __ErrnoLocation( ), 1, code )
	var reason = __StrError( code[0] )
	var units as Char8[]
	copy_from_handle( reason, __StrLen( reason ) as Int64, units )
	throw ErrorType( what + " " + path + ": " + __DecodeLossy( units ), code[0] )
endfunction

' The text of a C string
unsafe function __TextAt( text as Handle ) as String
	var units as Char8[]
	copy_from_handle( text, __StrLen( text ) as Int64, units )
	return __DecodeLossy( units )
endfunction

' The units as bytes, without looking at them
unsafe function __AsBytes( units as Char8[] ) as Byte[]
	var bytes as Byte[]
	bytes.resize( units.size( ) )
	if units.size( ) > 0 then
		__UnitsToBytes( bytes, units, units.size( ) as UInt64 )
	endif
	return bytes
endfunction

' File input and output
namespace std.io

	' An open file, which is closed when it ends.  It can be moved but not copied.
	' Use OpenRead, OpenWrite or OpenAppend to open one
	class File
		private var file as Handle
		private var path as String
		' What has been read from the file but not given yet, from position on
		private var buffer as Char8[]
		private var position = 0
		private var ended = false

		' A file that is not open, such as what take( ) leaves
		function File( )
		endfunction

		unsafe function File( path as String, mode as String )
			self.path = path
			file = __FOpen( path, mode )
			if is_null( file ) then
				__FileFailed( "Cannot open", path )
			endif
		endfunction

		' A destructor cannot throw, so closing that fails here stops the program.
		' close( ) first to catch it
		unsafe function ~File( )
			if not is_null( file ) then
				if __FClose( file ) <> 0 then
					__PError( "Cannot close " + path )
					precondition_violation( "file could not be closed" )
				endif
			endif
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( file )
		endfunction

		' Closes the file now, rather than when it ends
		unsafe function close( )
			var h = take( file )
			if is_null( h ) then
				precondition_violation( "file is closed" )
			endif
			if __FClose( h ) <> 0 then
				__FileFailed( "Cannot close", path )
			endif
		endfunction

		' Reads more of the file into the buffer.  Gives FALSE at the end
		private unsafe function fill( ) as Boolean
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if ended then
				return false
			endif
			if position > 0 then
				buffer.remove( 0, position )
				position = 0
			endif
			var chunk as Char8[]
			chunk.resize( 65536 )
			var count = __FReadUnits( chunk, 1, 65536, file ) as Int64
			if count < 65536 then
				if __FError( file ) <> 0 then
					__FileFailed( "Cannot read", path )
				endif
				ended = true
			endif
			chunk.resize( count )
			buffer.append_all( chunk )
			return count > 0
		endfunction

		' TRUE when everything has been read
		unsafe function at_end( ) as Boolean
			while position = buffer.size( )
				if not fill( ) then
					return true
				endif
			wend
			return false
		endfunction

		' The next line, without its "\n" or "\r\n".  At the end it is empty, so use
		' at_end( ) to tell the end from an empty line.  Units that are not valid
		' UTF-8 become U+FFFD
		unsafe function read_line( ) as String
			var searched = position
			loop
				while searched < buffer.size( )
					if buffer[searched] = 10 as Char8 then
						var stop = searched
						if stop > position and buffer[stop - 1] = 13 as Char8 then
							stop = stop - 1
						endif
						var line = buffer.slice( position, stop - position )
						position = searched + 1
						return __DecodeLossy( line )
					endif
					searched = searched + 1
				wend
				var done = position
				if not fill( ) then
					' The last line, which has no "\n"
					var line = buffer.slice( position, buffer.size( ) - position )
					position = buffer.size( )
					return __DecodeLossy( line )
				endif
				' Fill moved what was left to the start
				searched = searched - done
			endloop
		endfunction

		' The rest of the file as text.  Units that are not valid UTF-8 become
		' U+FFFD
		unsafe function read_text( ) as String
			return __DecodeLossy( rest_of( ) )
		endfunction

		' The rest of the file, exactly as it is
		unsafe function read_bytes( ) as Byte[]
			return __AsBytes( rest_of( ) )
		endfunction

		' Up to count more bytes of the file.  Fewer at the end
		unsafe function read_bytes( count as Int64 ) as Byte[]
			while buffer.size( ) - position < count
				if not fill( ) then
					break
				endif
			wend
			var available = buffer.size( ) - position
			var size = count
			if available < size then
				size = available
			endif
			var units = buffer.slice( position, size )
			position = position + size
			return __AsBytes( units )
		endfunction

		private unsafe function rest_of( ) as Char8[]
			while fill( )
			wend
			var units = buffer.slice( position, buffer.size( ) - position )
			position = buffer.size( )
			return units
		endfunction

		unsafe function write( text as String )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if not text.__WriteTo( file ) then
				__FileFailed( "Cannot write", path )
			endif
		endfunction

		' Writes text and a new line
		unsafe function write_line( text as String )
			write( text )
			write( "\n" )
		endfunction

		' Writes the text of a value, as std.io.print does, but to the file, which
		' keeps it in its buffer
		function print( value )
			write( std.__Text( value ) )
		endfunction

		' Writes std.format( format, ... )
		function print( format as String const, first, ...rest )
			write( std.__Format( "std.io.File.print", format, first, ...rest ) )
		endfunction

		' The same, followed by a new line
		function println( value )
			write_line( std.__Text( value ) )
		endfunction

		function println( format as String const, first, ...rest )
			write_line( std.__Format( "std.io.File.println", format, first, ...rest ) )
		endfunction

		' A new line
		function println( )
			write( "\n" )
		endfunction

		unsafe function write_bytes( bytes as Byte[] )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
			if bytes.size( ) > 0 and __FWriteBytes( bytes, 1, bytes.size( ) as UInt64, file ) <> bytes.size( ) as UInt64 then
				__FileFailed( "Cannot write", path )
			endif
		endfunction

		' Writes what the file keeps in its buffer now, rather than later
		unsafe function flush( )
			if is_null( file ) or __FFlush( file ) <> 0 then
				__FileFailed( "Cannot write", path )
			endif
		endfunction
	endclass

	' A file whose bytes are read where the system has them, without copying them
	' into the program first.  It can be moved but not copied, and gives the
	' memory back when it ends.  Nothing checks that other programs do not change
	' the file, or make it shorter, while it is mapped
	class MappedFile
		private var file as Handle
		' Where the bytes are, which is null when there are none
		private var memory as Handle
		private var count = 0

		' A file that is not open, such as what take( ) leaves
		function MappedFile( )
		endfunction

		unsafe function MappedFile( path as String )
			file = __FileMap( path, memory, count )
			if is_null( file ) then
				__FileFailed( "Cannot map", path )
			endif
		endfunction

		unsafe function ~MappedFile( )
			if not is_null( file ) then
				__FileUnmap( file )
			endif
		endfunction

		unsafe function is_open( ) as Boolean
			return not is_null( file )
		endfunction

		' Gives the memory back now, rather than when it ends
		unsafe function close( )
			check_open( )
			take( memory )
			count = 0
			__FileUnmap( take( file ) )
		endfunction

		' How many bytes it has
		function size( ) as Int64
			check_open( )
			return count
		endfunction

		' Calls work with the bytes, which are not copied as those of
		' read_bytes( ) are
		unsafe function read( of F )( work as F )
			check_open( )
			work( std.sys.view( Byte, memory, count ) )
		endfunction

		' The same, with the bytes as Char8s.  They may not be valid UTF-8
		unsafe function read_units( of F )( work as F )
			check_open( )
			work( std.sys.view( Char8, memory, count ) )
		endfunction

		private unsafe function check_open( )
			if is_null( file ) then
				precondition_violation( "file is closed" )
			endif
		endfunction
	endclass

	' Standard output or standard error, with the functions of a File that write.
	' It is written directly, not kept in a buffer, so it is in order with what
	' std.io.print writes and is not lost if the program ends abruptly.  Use
	' std.io.out and std.io.error
	class StandardStream
		private var number as Int32

		' number is 1 for standard output and 2 for standard error
		function StandardStream( number as Int32 )
			if number <> 1 as Int32 and number <> 2 as Int32 then
				precondition_violation( "number is not 1 or 2" )
			endif
			self.number = number
		endfunction

		private unsafe function failed( )
			if number = 1 as Int32 then
				__FileFailed( "Cannot write", "standard output" )
			endif
			__FileFailed( "Cannot write", "standard error" )
		endfunction

		function write( text as String )
			if not text.__Write( number ) then
				failed( )
			endif
		endfunction

		' Writes text and a new line
		function write_line( text as String )
			if not text.__WriteLine( number ) then
				failed( )
			endif
		endfunction

		' Writes the text of a value
		function print( value )
			write( std.__Text( value ) )
		endfunction

		' Writes std.format( format, ... )
		function print( format as String const, first, ...rest )
			write( std.__Format( "std.io.StandardStream.print", format, first, ...rest ) )
		endfunction

		' The same, followed by a new line
		function println( value )
			write_line( std.__Text( value ) )
		endfunction

		function println( format as String const, first, ...rest )
			write_line( std.__Format( "std.io.StandardStream.println", format, first, ...rest ) )
		endfunction

		' A new line
		function println( )
			write_line( "" )
		endfunction

		' Writes the bytes exactly as they are
		unsafe function write_bytes( bytes as Byte[] )
			if bytes.size( ) = 0 then
				return
			endif
			var written = __WriteFile( number, bytes, bytes.size( ) as UInt64 )
			if written < 1 then
				failed( )
			endif
			' A pipe or a terminal can take less than it was given
			while written < bytes.size( )
				var rest = bytes.slice( written, bytes.size( ) - written )
				var more = __WriteFile( number, rest, rest.size( ) as UInt64 )
				if more < 1 then
					failed( )
				endif
				written = written + more
			wend
		endfunction

		' Does nothing, as nothing is kept in a buffer.  It is here so that code for
		' a File works with this too
		function flush( )
		endfunction
	endclass

	const out = std.io.StandardStream( 1 )
	const error = std.io.StandardStream( 2 )

	' Opens a file to read it from the start
	function open_read( path as String ) as std.io.File
		var f = std.io.File( path, "rb" )
		return f
	endfunction

	' Opens a file to write, which makes it empty, or makes it if there is none
	function open_write( path as String ) as std.io.File
		var f = std.io.File( path, "wb" )
		return f
	endfunction

	' Opens a file to write at its end, or makes it if there is none
	function open_append( path as String ) as std.io.File
		var f = std.io.File( path, "ab" )
		return f
	endfunction

	' The whole of a file as text.  Units that are not valid UTF-8 become U+FFFD
	function read_text( path as String ) as String
		var f = std.io.open_read( path )
		return f.read_text( )
	endfunction

	' The whole of a file, exactly as it is
	function read_bytes( path as String ) as Byte[]
		var f = std.io.open_read( path )
		return f.read_bytes( )
	endfunction

	' Makes the file hold just text
	function write_text( path as String, text as String )
		var f = std.io.open_write( path )
		f.write( text )
		f.close( )
	endfunction

	' Makes the file hold just bytes
	function write_bytes( path as String, bytes as Byte[] )
		var f = std.io.open_write( path )
		f.write_bytes( bytes )
		f.close( )
	endfunction

	' Adds text to the end of the file
	function append_text( path as String, text as String )
		var f = std.io.open_append( path )
		f.write( text )
		f.close( )
	endfunction

	' TRUE when the file exists and can be read
	unsafe function file_exists( path as String ) as Boolean
		var h = __FOpen( path, "rb" )
		if is_null( h ) then
			return false
		endif
		__FClose( h )
		return true
	endfunction

	unsafe function delete_file( path as String )
		if __Remove( path ) <> 0 then
			__FileFailed( "Cannot delete", path )
		endif
	endfunction

	' The next line of standard input, without its "\n" or "\r\n".  At the end it
	' is empty.  It reads one unit at a time, so it never reads past the line, and
	' other programs can read the rest
	unsafe function read_line( ) as String
		var line as Char8[]
		var unit as Char8[]
		unit.resize( 1 )
		while __ReadStandardInput( 0, unit, 1 ) = 1
			if unit[0] = 10 as Char8 then
				break
			endif
			line.append( unit[0] )
		wend
		if line.size( ) > 0 and line[line.size( ) - 1] = 13 as Char8 then
			line.pop( )
		endif
		return __DecodeLossy( line )
	endfunction
endnamespace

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

' A T, or nothing.  The value is held in place, not on the heap
class Optional( of T )
	private var held as __Maybe( of T )

	' Nothing
	function Optional( )
		Post( not has_value( ) )
	endfunction

	function Optional( value as T )
		Post( has_value( ) )
		held.value = value
	endfunction

	function has_value( ) as Boolean
		return held.full
	endfunction

	' A copy of the value.  With no value, a precondition violation
	function value( ) as T where std.refl.copyable( T )
		Pre( has_value( ), "no value" )
		return held.value
	endfunction

	function value_or( fallback as T ) as T where std.refl.copyable( T )
		if held.full then
			return held.value
		endif
		return fallback
	endfunction

	' A copy of the value.  With no value, throws error
	function value_or_throw( error ) as T where std.refl.copyable( T )
		if not held.full then
			throw error
		endif
		return held.value
	endfunction

	' Moves the value out, which leaves nothing.  With no value, a precondition
	' violation
	function take( ) as T
		Pre( has_value( ), "no value" )
		Post( not has_value( ) )
		return __TakeValue( held )
	endfunction

	function clear( )
		Post( not has_value( ) )
		held = __Maybe( of T )( )
	endfunction

	function __Same( other as Optional( of T ) ) as Boolean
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

' Two are equal when both have equal values, or neither has one
operator =( of T )( lhs as Optional( of T ), rhs as Optional( of T ) ) precedence 10 as Boolean where std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
	return lhs.__Same( rhs )
endoperator

operator <>( of T )( lhs as Optional( of T ), rhs as Optional( of T ) ) precedence 10 as Boolean where std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
	return not lhs.__Same( rhs )
endoperator

declare function __ViewAt intrinsic "view_at" ( from, index as Int64 )
declare function __ViewSet intrinsic "view_set" ( into, index as Int64, value )
declare function __ViewAdvance intrinsic "view_advance" ( view mutable, n as Int64 )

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

	operator []( index as Int64 ) as __Element
		Pre( index >= 0 and index < __count, "view index out of range" )
		return __ViewAt( self, index )
	endoperator

	function front( ) as __Element
		Pre( __count > 0, "view is empty" )
		return self[0]
	endfunction

	function back( ) as __Element
		Pre( __count > 0, "view is empty" )
		return self[__count - 1]
	endfunction

	function pop_front( ) as __Element
		Pre( __count > 0, "view is empty" )
		var value = self[0]
		__ViewAdvance( self, 1 )
		return value
	endfunction

	function pop_back( ) as __Element
		Pre( __count > 0, "view is empty" )
		var value = self[__count - 1]
		__count = __count - 1
		return value
	endfunction

	function remove_prefix( n as Int64 )
		Pre( n >= 0 and n <= __count, "view prefix out of range" )
		__ViewAdvance( self, n )
	endfunction

	function remove_suffix( n as Int64 )
		Pre( n >= 0 and n <= __count, "view suffix out of range" )
		__count = __count - n
	endfunction
endclass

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

	operator []( index as Int64 ) as __Element
		Pre( index >= 0 and index < __count, "view index out of range" )
		return __ViewAt( self, index )
	endoperator

	operator []=( index as Int64, value as __Element )
		Pre( index >= 0 and index < __count, "view index out of range" )
		__ViewSet( self, index, value )
	endoperator

	function front( ) as __Element
		Pre( __count > 0, "view is empty" )
		return self[0]
	endfunction

	function back( ) as __Element
		Pre( __count > 0, "view is empty" )
		return self[__count - 1]
	endfunction

	function pop_front( ) as __Element
		Pre( __count > 0, "view is empty" )
		var value = self[0]
		__ViewAdvance( self, 1 )
		return value
	endfunction

	function pop_back( ) as __Element
		Pre( __count > 0, "view is empty" )
		var value = self[__count - 1]
		__count = __count - 1
		return value
	endfunction

	function remove_prefix( n as Int64 )
		Pre( n >= 0 and n <= __count, "view prefix out of range" )
		__ViewAdvance( self, n )
	endfunction

	function remove_suffix( n as Int64 )
		Pre( n >= 0 and n <= __count, "view suffix out of range" )
		__count = __count - n
	endfunction
endclass

namespace std
	' A T, or nothing, as Optional is.  The value is on the heap, so a class can have a
	' Box of itself, and one with no value is only a pointer
	class Box( of T )
		private var held as __Boxed( of T )

		' Nothing
		function Box( )
			Post( not has_value( ) )
		endfunction

		function Box( value as T )
			Post( has_value( ) )
			held.value = value
		endfunction

		function has_value( ) as Boolean
			return __HasBoxed( held )
		endfunction

		' A copy of the value.  With no value, a precondition violation
		function value( ) as T where std.refl.copyable( T )
			Pre( has_value( ), "no value" )
			return held.value
		endfunction

		function value_or( fallback as T ) as T where std.refl.copyable( T )
			if __HasBoxed( held ) then
				return held.value
			endif
			return fallback
		endfunction

		' Moves the value out, which leaves nothing.  With no value, a precondition
		' violation
		function take( ) as T
			Pre( has_value( ), "no value" )
			Post( not has_value( ) )
			return __TakeValue( held )
		endfunction

		function clear( )
			Post( not has_value( ) )
			held = __Boxed( of T )( )
		endfunction

		function __Same( other as std.Box( of T ) ) as Boolean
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
operator =( of T )( lhs as std.Box( of T ), rhs as std.Box( of T ) ) precedence 10 as Boolean where std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
	return lhs.__Same( rhs )
endoperator

operator <>( of T )( lhs as std.Box( of T ), rhs as std.Box( of T ) ) precedence 10 as Boolean where std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
	return not lhs.__Same( rhs )
endoperator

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

function __integer_negate_checked( value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_checked( value )
endfunction

function __integer_negate_wrapped( value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_wrapped( value )
endfunction

function __integer_negate_saturated( value )
	alias Kind = std.refl.typeof( value )
	return Kind( 0 ).sub_saturated( value )
endfunction

namespace std
	' The result of an operation, wrapped, and whether it did not fit
	class Overflowing( of T )
		var value as T
		var overflowed = false

		function Overflowing( result as T, did_overflow as Boolean )
			value = result
			overflowed = did_overflow
		endfunction
	endclass
endnamespace

function __integer_add_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.add_wrapped( rhs ), add_overflows( lhs, rhs ) )
endfunction

function __integer_sub_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.sub_wrapped( rhs ), sub_overflows( lhs, rhs ) )
endfunction

function __integer_mul_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.mul_wrapped( rhs ), mul_overflows( lhs, rhs ) )
endfunction

function __integer_div_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.div_wrapped( rhs ), div_overflows( lhs, rhs ) )
endfunction

function __integer_rem_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.rem_wrapped( rhs ), div_overflows( lhs, rhs ) )
endfunction

function __integer_negate_overflowing( value )
	alias Kind = std.refl.typeof( value )
	return std.Overflowing( of Kind )( value.negate_wrapped( ), value = Kind.Min )
endfunction

function __integer_try_add( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if add_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.add_wrapped( rhs ) )
endfunction

function __integer_try_sub( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if sub_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.sub_wrapped( rhs ) )
endfunction

function __integer_try_mul( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if mul_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.mul_wrapped( rhs ) )
endfunction

function __integer_try_div( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.div_wrapped( rhs ) )
endfunction

function __integer_try_rem( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or div_overflows( lhs, rhs ) then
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
function __AnyLane( test ) as Boolean
	if test is Boolean then
		return test
	else
		return std.simd.any( test )
	endif
endfunction

' Euclidean division: the remainder is never negative, and the quotient is what
' leaves it
function __integer_div_euclid( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs / rhs
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid( lhs, rhs )
	var rest = lhs % rhs
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_checked( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_checked( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_checked( lhs, rhs )
	var rest = lhs.rem_checked( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_wrapped( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_wrapped( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_wrapped( lhs, rhs )
	var rest = lhs.rem_wrapped( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_saturated( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	var whole = lhs.div_saturated( rhs )
	var nearer = std.simd.select( rhs > 0, whole.sub_wrapped( Kind( 1 ) ), whole.add_wrapped( Kind( 1 ) ) )
	return std.simd.select( lhs.rem_wrapped( rhs ) < 0, nearer, whole )
endfunction

function __integer_rem_euclid_saturated( lhs, rhs )
	var rest = lhs.rem_saturated( rhs )
	var positive = std.simd.select( rhs > 0, rest.add_wrapped( rhs ), rest.sub_wrapped( rhs ) )
	return std.simd.select( rest < 0, positive, rest )
endfunction

function __integer_div_euclid_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.div_euclid_wrapped( rhs ), div_overflows( lhs, rhs ) )
endfunction

function __integer_try_div_euclid( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.div_euclid_wrapped( rhs ) )
endfunction

function __integer_rem_euclid_overflowing( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	return std.Overflowing( of Kind )( lhs.rem_euclid_wrapped( rhs ), div_overflows( lhs, rhs ) )
endfunction

function __integer_try_rem_euclid( lhs, rhs )
	alias Kind = std.refl.typeof( lhs )
	if rhs = 0 or div_overflows( lhs, rhs ) then
		return Optional( of Kind )( )
	endif
	return std.some( lhs.rem_euclid_wrapped( rhs ) )
endfunction

' Powers, by squaring.  A square is only made when it is used, so one that does
' not fit means that the result does not either.  A negative exponent is a
' precondition violation
function __integer_pow( base, exponent as Int64 )
	Pre( exponent >= 0, "negative exponent" )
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

function __integer_pow_checked( base, exponent as Int64 )
	Pre( exponent >= 0, "negative exponent" )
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

function __integer_pow_wrapped( base, exponent as Int64 )
	Pre( exponent >= 0, "negative exponent" )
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

function __integer_pow_saturated( base, exponent as Int64 )
	Pre( exponent >= 0, "negative exponent" )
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

function __integer_pow_overflowing( base, exponent as Int64 )
	Pre( exponent >= 0, "negative exponent" )
	alias Kind = std.refl.typeof( base )
	var result = Kind( 1 )
	var power = base
	var remaining = exponent
	var overflowed = false
	loop
		if ( remaining & 1 ) = 1 then
			overflowed = overflowed or mul_overflows( result, power )
			result = result.mul_wrapped( power )
		endif
		remaining = remaining >> 1
		if remaining = 0 then
			return std.Overflowing( of Kind )( result, overflowed )
		endif
		overflowed = overflowed or mul_overflows( power, power )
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
function __integer_abs( value )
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

function __integer_abs_diff( lhs, rhs )
	return __integer_as_unsigned( std.simd.select( lhs < rhs, rhs.sub_wrapped( lhs ), lhs.sub_wrapped( rhs ) ) )
endfunction

function __integer_signum( value )
	alias Kind = std.refl.typeof( value )
	return std.simd.select( value < 0, Kind( -1 ), std.simd.select( value > 0, Kind( 1 ), Kind( 0 ) ) )
endfunction

function __integer_is_positive( value )
	return value > 0
endfunction

function __integer_is_negative( value )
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

function __integer_count_zeros( value )
	return ( !value ).count_ones( )
endfunction

function __integer_count_leading_ones( value )
	return ( !value ).count_leading_zeros( )
endfunction

function __integer_count_trailing_ones( value )
	return ( !value ).count_trailing_zeros( )
endfunction

' Shifts.  The wrapped ones take the count modulo the width, and the others
' need it to be from 0 to less than the width
declare function __integer_shl_wrapped intrinsic "shl_wrapped" ( value, count )
declare function __integer_shr_wrapped intrinsic "shr_wrapped" ( value, count )

function __integer_shl_checked( value, count )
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

function __integer_shr_checked( value, count )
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
function __integer_next_power_of_two( value )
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

function __integer_from_wrapped( T as Type const, from ) as T
	var result as T
	__integer_keep_bits( from, result )
	return result
endfunction

function __integer_from_overflowing( T as Type const, from ) as std.Overflowing( of T )
	var result = T.from_wrapped( from )
	var back = from
	__integer_keep_bits( result, back )
	' The same bits are another number when only one of them has a sign
	return std.Overflowing( of T )( result, back <> from or ( result < 0 ) <> ( from < 0 ) )
endfunction

function __integer_from_checked( T as Type const, from ) as T
	return from as T
endfunction

function __integer_from_saturated( T as Type const, from ) as T
	var result = T.from_overflowing( from )
	if not result.overflowed then
		return result.value
	elseif from < 0 then
		return T.Min
	endif
	return T.Max
endfunction

' The same of vectors, whose types do not have Min and Max
function __vector_from_saturated( T as Type const, from ) as T
	var result = T.from_wrapped( from )
	var back = from
	__integer_keep_bits( result, back )
	alias Lane = std.refl.typeof( result[0] )
	var limit = std.simd.select( from < 0, T( Lane.Min ), T( Lane.Max ) )
	return std.simd.select( back <> from or ( result < 0 ) <> ( from < 0 ), limit, result )
endfunction

function __integer_try_from( T as Type const, from ) as Optional( of T )
	var result = T.from_overflowing( from )
	if result.overflowed then
		return Optional( of T )( )
	endif
	return std.some( result.value )
endfunction

' The integer whose bytes start at bytes[start], from the lowest or the highest
function __integer_from_bytes_le( T as Type const, bytes as Byte[], start as Int64 = 0 ) as T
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

function __integer_from_bytes_be( T as Type const, bytes as Byte[], start as Int64 = 0 ) as T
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
	function try_decode_utf8( bytes as Byte[] ) as Optional( of String )
		var text = ""
		if text.__Decode( bytes ) then
			return Optional( of String )( text )
		endif
		return Optional( of String )( )
	endfunction

	' Puts the bytes of value, as in memory, at bytes[start] on, which must exist
	declare function write_as intrinsic "write_as" ( value, bytes as Byte[] mutable, start as Int64 = 0 )
endnamespace

' ----------------------------------------------------------------------------
' Bits
' ----------------------------------------------------------------------------

declare function __ByteSwap intrinsic "llvm.bswap" ( value as UInt64 ) as UInt64
declare function __TrailingZeros intrinsic "llvm.cttz" ( value as UInt64, zero_is_poison as Boolean ) as UInt64
declare function __PopCount intrinsic "llvm.ctpop" ( value as UInt64 ) as UInt64

' The methods of arrays that are written here: a.find( x ) is a call of
' __array_find( a, x ), and so on.  values is untyped so that it can be a fixed
' array too
function __has_equals( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ) = std.refl.value( T ) )
endfunction

function __has_less( T as Type const ) as Boolean
	return std.refl.valid( std.refl.value( T ) < std.refl.value( T ) )
endfunction

' Whether test is a function that takes a T and gives a Boolean
function __tests( F as Type const, T as Type const ) as Boolean
	return std.refl.valid( not std.refl.value( F )( std.refl.value( T ) ) )
endfunction

' Whether before is a function that takes two Ts and gives a Boolean
function __orders( F as Type const, T as Type const ) as Boolean
	return std.refl.valid( not std.refl.value( F )( std.refl.value( T ), std.refl.value( T ) ) )
endfunction

' Whether a T is only its bytes, so that copying one is fast
function __is_plain( T as Type const ) as Boolean
	return not std.refl.isclass( T ) and not std.refl.valid( std.refl.rank( T ) )
endfunction

function __is_float( T as Type const ) as Boolean
	return T is Float32 or T is Float64
endfunction

function __is_integer( T as Type const ) as Boolean
	return __is_plain( T ) and std.refl.valid( std.refl.value( T ) & std.refl.value( T ) )
endfunction

' Whether an array of Ts can be searched: its elements have an =, or are Bytes,
' which are compared as the numbers they hold
function __can_find( T as Type const ) as Boolean
	return __has_equals( T ) or T is Byte
endfunction

' Whether a T is one byte that can be searched for 16 at a time
function __is_unit( T as Type const ) as Boolean
	return T is Byte or T is Char8 or T is UInt8
endfunction

function __Found( index as Int64 ) as Optional( of Int64 )
	if index < 0 then
		return Optional( of Int64 )( )
	endif
	return std.some( index )
endfunction

unsafe function __array_find( values, value, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.typeof( value ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsUnit( value as UInt8 ), start ) )
	else
		for i = start to const values.size( )
			if values[i] = value then
				return std.some( i )
			endif
		next
		return Optional( of Int64 )( )
	endif
endfunction

unsafe function __array_find_text( values, text as String, start as Int64 = 0 ) as Optional( of Int64 )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	return __Found( __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), start ) )
endfunction

unsafe function __array_contains_text( values, text as String ) as Boolean
	return __FindText( std.sys.handle_of( values ), values.size( ), text.__FirstUnit( ), text.__UnitCount( ), 0 ) >= 0
endfunction

unsafe function __array_find_any( values, wanted, start as Int64 = 0 ) as Optional( of Int64 ) where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsAnyUnit( std.sys.handle_of( wanted ), wanted.size( ) ), start ) )
	else
		for i = start to const values.size( )
			foreach w in wanted
				if values[i] = w then
					return std.some( i )
				endif
			next
		next
		return Optional( of Int64 )( )
	endif
endfunction

unsafe function __array_find_any_text( values, wanted as String, start as Int64 = 0 ) as Optional( of Int64 )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	var from = wanted.__FirstUnit( )
	var count = wanted.__UnitCount( )
	' Part of another character would be found otherwise
	for i = 0 to count
		if __UnitAt( from, i ) >= ( 128 as UInt8 ) then
			precondition_violation( "wanted has characters that are not ASCII" )
		endif
	next
	return __Found( __FindUnit( std.sys.handle_of( values ), values.size( ), __IsAnyUnit( from, count ), start ) )
endfunction

unsafe function __array_matches_at( values, index as Int64, other ) as Boolean where __can_find( std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
	if other.size( ) > values.size( ) - index then
		return false
	endif
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __SameUnits( std.sys.offset( std.sys.handle_of( values ), index ), std.sys.handle_of( other ), other.size( ) )
	else
		for i = 0 to const other.size( )
			if not ( values[index + i] = other[i] ) then
				return false
			endif
		next
		return true
	endif
endfunction

unsafe function __array_matches_at_text( values, index as Int64, text as String ) as Boolean
	Pre( index >= 0 and index <= values.size( ), "index {} out of range for size {}", index, values.size( ) )
	var count = text.__UnitCount( )
	return count <= values.size( ) - index and __SameUnits( std.sys.offset( std.sys.handle_of( values ), index ), text.__FirstUnit( ), count )
endfunction

function __array_find_if( of F )( values, test as F, start as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	Pre( start >= 0, "start {} out of range for size {}", start, values.size( ) )
	for i = start to const values.size( )
		if test( values[i] ) then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

unsafe function __array_contains( values, value ) as Boolean where __can_find( std.refl.typeof( value ) )
	if __is_unit( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		return __FindUnit( std.sys.handle_of( values ), values.size( ), __IsUnit( value as UInt8 ), 0 ) >= 0
	else
		foreach element in values
			if element = value then
				return true
			endif
		next
		return false
	endif
endfunction

function __array_contains_if( of F )( values, test as F ) as Boolean where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	foreach element in values
		if test( element ) then
			return true
		endif
	next
	return false
endfunction

' The order of sort( ): <, with every NaN after the numbers
function __sorts_before( of T )( a as T, b as T ) as Boolean
	if __is_float( T ) then
		' As a < b or ( b <> b and a = a ), but as one test and one that nearly
		' always gives the same, which the CPU guesses
		return a = a and not ( a >= b )
	else
		return a < b
	endif
endfunction

' The items in order, those that are equal in the order they were.  Whatever
' before gives, the result has each item once.  are_values is whether before
' compares the items themselves, and not what they are the indices of
function __merge_sorted( of T, F )( items as T[], before as F, are_values as Boolean const ) as T[]
	var from = items
	var into = items
	var size = from.size( )
	' Short runs are sorted by insertion, and then merged
	var width = 12
	for start = 0 to size step width
		for i = start + 1 to std.math.min( start + width, size )
			var item = from[i]
			var at = i
			while at > start and before( item, from[at - 1] )
				from[at] = from[at - 1]
				at = at - 1
			wend
			from[at] = item
		next
	next
	while width < size
		for start = 0 to size step width * 2
			var middle = std.math.min( start + width, size )
			var last = std.math.min( middle + width, size )
			var left = start
			var right = middle
			var at = start
			if are_values then
				while left < middle and right < last
					' Which comes first is as good as random, and a wrong guess by the
					' CPU costs more than the rest.  Written this way there is no branch
					var item = from[left]
					var other = from[right]
					var from_right = 0
					if before( other, item ) then
						item = other
						from_right = 1
					endif
					into[at] = item
					right = right + from_right
					left = left + 1 - from_right
					at = at + 1
				wend
			else
				' With a branch, the CPU guesses and starts to read what is compared
				' next, which takes longer than a wrong guess
				while left < middle and right < last
					if before( from[right], from[left] ) then
						into[at] = from[right]
						right = right + 1
					else
						into[at] = from[left]
						left = left + 1
					endif
					at = at + 1
				wend
			endif
			while left < middle
				into[at] = from[left]
				left = left + 1
				at = at + 1
			wend
			while right < last
				into[at] = from[right]
				right = right + 1
				at = at + 1
			wend
		next
		swap( from, into )
		width = width * 2
	wend
	return from
endfunction

' values only change once before has been called for the last time, so they are
' as they were when it throws
function __array_sort_by( of F )( values mutable, before as F ) where __orders( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	alias Item = std.refl.elementtype( std.refl.typeof( values ) )
	var size = values.size( )
	if __is_plain( Item ) then
		var items = Item[size]
		for i = 0 to size
			items[i] = values[i]
		next
		items = __merge_sorted( items, before, TRUE )
		for i = 0 to size
			values[i] = items[i]
		next
	else
		' Where each element comes from is sorted, as they may not be copyable
		var order = Int64[size]
		for i = 0 to size
			order[i] = i
		next
		order = __merge_sorted( order, function( a as Int64, b as Int64 ) before( values[a], values[b] ), FALSE )
		for start = 0 to size
			' Follows the elements that take each other's places
			var at = start
			while order[at] <> start
				var from = order[at]
				swap( values[at], values[from] )
				order[at] = at
				at = from
			wend
			order[at] = at
		next
	endif
endfunction

function __array_sort( values mutable ) where __has_less( std.refl.elementtype( std.refl.typeof( values ) ) )
	if __is_integer( std.refl.elementtype( std.refl.typeof( values ) ) ) then
		' Equal integers cannot be told apart
		__array_unstable_sort( values )
	else
		__array_sort_by( values, function( a, b ) __sorts_before( a, b ) )
	endif
endfunction

function __array_unstable_sort( values mutable ) where __has_less( std.refl.elementtype( std.refl.typeof( values ) ) )
	__array_unstable_sort_by( values, function( a, b ) __sorts_before( a, b ) )
endfunction

' Elements only change places, so all are there when before throws
function __array_unstable_sort_by( of F )( values mutable, before as F ) where __orders( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	var limit = 0
	var size = values.size( )
	while size > 0
		size = size / 2
		limit = limit + 2
	wend
	__quick_sort( values, 0, values.size( ), limit, before )
endfunction

' Sorts values[first] to values[last - 1].  After limit bad choices of the
' middle value, it changes to a heap sort, which is never slow
function __quick_sort( of F )( values mutable, first as Int64, last as Int64, limit as Int64, before as F )
	var begin = first
	var finish = last
	var remaining = limit
	while finish - begin > 16
		if remaining = 0 then
			__heap_sort( values, begin, finish, before )
			return
		endif
		remaining = remaining - 1
		' The middle one of three goes first
		var low = begin + 1
		var middle = begin + ( finish - begin ) / 2
		var high = finish - 1
		if before( values[middle], values[low] ) then
			swap( low, middle )
		endif
		if before( values[high], values[middle] ) then
			middle = high
			if before( values[middle], values[low] ) then
				middle = low
			endif
		endif
		swap( values[begin], values[middle] )
		var i = begin + 1
		var j = finish - 1
		loop
			while i <= j and before( values[i], values[begin] )
				i = i + 1
			wend
			while i <= j and before( values[begin], values[j] )
				j = j - 1
			wend
			if i >= j then
				break
			endif
			swap( values[i], values[j] )
			i = i + 1
			j = j - 1
		endloop
		if j > begin then
			swap( values[begin], values[j] )
		endif
		' The smaller part first, so that few calls are active at once
		if j - begin < finish - j then
			__quick_sort( values, begin, j, remaining, before )
			begin = j + 1
		else
			__quick_sort( values, j + 1, finish, remaining, before )
			finish = j
		endif
	wend
	for i = begin + 1 to finish
		var at = i
		while at > begin and before( values[at], values[at - 1] )
			swap( values[at], values[at - 1] )
			at = at - 1
		wend
	next
endfunction

function __heap_sort( of F )( values mutable, first as Int64, last as Int64, before as F )
	var size = last - first
	for root = size / 2 - 1 to -1 step -1
		__sift_down( values, first, root, size, before )
	next
	for count = size - 1 to 0 step -1
		swap( values[first], values[first + count] )
		__sift_down( values, first, 0, count, before )
	next
endfunction

function __sift_down( of F )( values mutable, first as Int64, start as Int64, size as Int64, before as F )
	var root = start
	while root * 2 + 1 < size
		var child = root * 2 + 1
		if child + 1 < size and before( values[first + child], values[first + child + 1] ) then
			child = child + 1
		endif
		if not before( values[first + root], values[first + child] ) then
			return
		endif
		swap( values[first + root], values[first + child] )
		root = child
	wend
endfunction

namespace std
	' An Optional that has the value
	function some( of T )( value as T ) as Optional( of T )
		Post( Result.has_value( ) )
		return Optional( of T )( value )
	endfunction

	' The same, on the heap
	function box( of T )( value as T ) as std.Box( of T )
		return std.Box( of T )( value )
	endfunction
endnamespace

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

' ----------------------------------------------------------------------------
' Errors
' ----------------------------------------------------------------------------

' A simple error to throw, with a message, a code, or both.  It is not special
' to the language
namespace std
	' The way an error took, from its THROW through each call that it left, when it
	' is a member variable of the error.  Each place is a Handle to a constant: two
	' C strings, such as "a.bas:4" and " in Load".  They last as long as the
	' program, so any thread can have one.  most is how many it keeps, and only
	' std.refl.stack_trace makes one that keeps any
	class StackTrace unsafe sendable
		private var most = 0
		private var places as Handle[]

		function StackTrace( )
		endfunction

		' For the compiler, when an error is thrown or leaves a call
		cold unsafe function __Add( place as Handle )
			if places.size( ) < most then
				places.append( place )
			endif
		endfunction

		unsafe function __Keep( calls as Int64 )
			most = calls
		endfunction

		unsafe function is_empty( ) as Boolean
			return places.is_empty( )
		endfunction

		' How many calls it has
		unsafe function size( ) as Int64
			return places.size( )
		endfunction

		' A line for each call, the last one first, such as "  a.bas:4 in Load"
		unsafe operator as String
			var text = ""
			for n = 0 to places.size( )
				var parts = std.sys.view( Handle, places[n], 2 )
				if n > 0 then
					text.append( "\n" )
				endif
				text.append( "  " + __TextAt( parts[0] ) + __TextAt( parts[1] ) )
			next
			return text
		endoperator
	endclass
endnamespace

namespace std.refl
	' A trace that keeps up to the number of calls given, for a member variable of
	' an error.  It is empty until the error is thrown
	function stack_trace( calls as Int64 const = 128 ) as std.StackTrace
		var result as std.StackTrace
		result.__Keep( calls )
		return result
	endfunction
endnamespace

class ErrorType
	var code = -1 as Int32
	private var text = ""

	function ErrorType( )
	endfunction

	function ErrorType( message as String, code as Int32 )
		self.code = code
		text = message
	endfunction

	function ErrorType( message as String )
		text = message
	endfunction

	function ErrorType( code as Int32 )
		self.code = code
	endfunction

	function message( ) as String
		return text
	endfunction
endclass

namespace std
	' An ErrorType that also has a stack trace, which is printed when nothing
	' catches it.  calls is the most of them to keep, and 0 is none
	class TracedError
		var code = -1 as Int32
		private var text = ""
		private var trace as std.StackTrace

		function TracedError( )
		endfunction

		function TracedError( message as String, code as Int32 = -1, calls as Int64 const = 128 )
			self.code = code
			text = message
			trace = std.refl.stack_trace( calls )
		endfunction

		function message( ) as String
			return text
		endfunction

		function stack_trace( ) as String
			return trace as String
		endfunction
	endclass
endnamespace
