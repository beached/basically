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

declare function __HandleAddress intrinsic "handle_address" ( h as Handle ) as Int64
declare function __AddressHandle intrinsic "address_handle" ( address as Int64 ) as Handle

namespace std
	' While compiling, as in working out a CONST, message is a compile error.
	' When the program runs, a precondition violation
	declare function compile_error intrinsic "compile_error" ( message as String )
endnamespace

namespace std.refl
	' Reflection queries, which the compiler answers: typeof, typename,
	' hasmember, members, member_functions, member, elementtype and rank
endnamespace

namespace std.target
	' The target's CPU and operating system, which the compiler fills in, such
	' as "x86_64", "aarch64" or "riscv64", and "linux", "macos" or "windows".
	' An IF or SWITCH on them is decided when compiling: both branches are
	' checked, and only the one taken is generated
	const arch = ""
	const os = ""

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
	declare function floor intrinsic "floor" ( value )
	declare function ceil intrinsic "ceil" ( value )
	declare function round intrinsic "round" ( value )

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

' Terminates the program: a bug or a precondition violation, not an error
declare function precondition_violation intrinsic "trap" ( )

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

' Whether an integer operation would overflow.  The operations themselves wrap
declare function add_overflows intrinsic "add_overflows" ( lhs, rhs ) as Boolean
declare function sub_overflows intrinsic "sub_overflows" ( lhs, rhs ) as Boolean
declare function mul_overflows intrinsic "mul_overflows" ( lhs, rhs ) as Boolean

' FOR loop support.  FOR i = first TO bound STEP increment runs while i has
' not reached bound, which is exclusive in both directions.  A negative
' increment counts down.  An increment of 0 is a precondition violation
function __WithinBoundary( counter, bound, increment ) as Boolean
	if increment = 0 then
		precondition_violation( )
	endif
	if increment < 0 then
		return bound < counter
	endif
	return counter < bound
endfunction

' TRUE when the next step would reach or pass bound:
'   counter < bound <= counter + increment counting up, or
'   counter + increment <= bound < counter counting down.
' It is computed from the distance to bound, so the counter is never stepped
' past bound and cannot overflow.  When the distance itself overflows, it is
' larger than any step
function __CrossesBoundary( counter, bound, increment ) as Boolean
	if sub_overflows( bound, counter ) then
		return false
	endif
	if increment < 0 then
		return increment <= bound - counter
	endif
	return bound - counter <= increment
endfunction

' ----------------------------------------------------------------------------
' Text
' ----------------------------------------------------------------------------

' Three way comparison of UTF-8 units, which orders text by code point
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
' is, so a parameter's String borrows its units from C until it is changed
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
		precondition_violation( )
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
		if text.size( ) <> 1 then
			precondition_violation( )
		endif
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

' The decimal digits of magnitude, after a - when negative
function __DecimalUnits( magnitude as UInt64, negative as Boolean ) as Char8[]
	' The digits are counted first, so that the units are made once
	var digits = 1
	var rest = magnitude
	while rest >= 10
		rest = rest / 10
		digits = digits + 1
	wend
	var units as Char8[]
	if negative then
		units.resize( digits + 1 )
		units[0] = 45 as Char8
	else
		units.resize( digits )
	endif
	' The digits come out last first
	var at = units.size( ) - 1
	rest = magnitude
	repeat
		units[at] = ( rest % 10 + 48 ) as Char8
		rest = rest / 10
		at = at - 1
	until rest = 0
	return units
endfunction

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

' Text, stored as valid UTF-8.  Its elements are Chars.
'
' The compiler makes the Strings of literals itself, as constants: units and
' ascii are the literal's, and the other members have their initializers' values.
' Those that are all ASCII are in read-only memory, so while ascii is TRUE no
' function that only reads a String can change its CACHE VARs
class String
	private var units as Char8[]
	' When TRUE the units are all ASCII, without "\r\n", so each is a Char.  It
	' can be FALSE for such a string, which is then only slower
	private var ascii = true
	' The rest is only used when ascii is FALSE.  count is the number of Chars,
	' or -1 when it and starts are not known.  starts has the offset of every
	' 64th Char.  The cursor is a Char and its offset: that after the last one
	' used, so that going through the Chars in order does not search for them
	private cache var count = -1
	private cache var starts as Int64[]
	private cache var cursor = 0
	private cache var cursorOffset = 0
	' Whether the units are in normalization form C, so that they are compared as
	' they are: 1 when they are, 2 when they are not, and 0 when that is not known
	private cache var normal = 0

	function String( )
	endfunction

	' Numbers and Booleans as text, e.g. 5 AS String.  Integers are in decimal,
	' such as -42.  Floats are the shortest text that reads back as the same
	' value, such as 0.1, 2.0, 1e+16, inf, -inf or nan
	function String( value as Int64 )
		if value < 0 then
			' The most negative value has no positive Int64, but value + 1 does
			units = __DecimalUnits( ( ( -( value + 1 ) ) as UInt64 ) + 1, true )
		else
			units = __DecimalUnits( value as UInt64, false )
		endif
	endfunction

	function String( value as UInt64 )
		units = __DecimalUnits( value, false )
	endfunction

	unsafe function String( value as Float64 )
		var buffer = Char8[32]
		units = __FloatUnits( buffer, __Float64ToChars( value, buffer, 32 ) )
	endfunction

	unsafe function String( value as Float32 )
		var buffer = Char8[32]
		units = __FloatUnits( buffer, __Float32ToChars( value, buffer, 32 ) )
	endfunction

	' TRUE or FALSE
	function String( value as Boolean )
		if value then
			units = "TRUE".code_units( )
		else
			units = "FALSE".code_units( )
		endif
	endfunction

	' Units that are not valid UTF-8 are a precondition violation
	function String( units as Char8[] )
		var offset = 0
		var previous as CodePoint
		while offset < units.size( )
			var value as CodePoint
			var length = __utf8proc_iterate( units, offset, value )
			if length < 1 then
				precondition_violation( )
			endif
			if length > 1 or ( previous = 13 as CodePoint and value = 10 as CodePoint ) then
				ascii = false
			endif
			previous = value
			offset = offset + length
		wend
		self.units = units
	endfunction

	' The number of Chars
	function size( ) as Int64
		if ascii then
			return units.size( )
		endif
		find_chars( )
		return count
	endfunction

	function code_units( ) as Char8[]
		return units
	endfunction

	' std.numeric.from_chars for a String, where start and the count are in Chars
	function __FromChars( value mutable, start as Int64 ) as std.numeric.ParseResult
		if ascii then
			return std.numeric.__FromUnits( units, value, start )
		endif
		if start < 0 or start > size( ) then
			precondition_violation( )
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

	function code_points( ) as CodePoint[]
		var result as CodePoint[]
		var offset = 0
		while offset < units.size( )
			var value as CodePoint
			offset = offset + __utf8proc_iterate( units, offset, value )
			result.append( value )
		wend
		return result
	endfunction

	function append( other as String )
		if not other.ascii then
			ascii = false
		elseif units.size( ) > 0 and other.units.size( ) > 0 then
			' "\r\n" is one Char
			if units[units.size( ) - 1] = 13 as Char8 and other.units[0] = 10 as Char8 then
				ascii = false
			endif
		endif
		units.append_all( other.units )
		count = -1
		normal = 0
	endfunction

	function append( value as Char )
		append( value as String )
	endfunction

	operator []( index as Int64 ) as Char
		if ascii then
			return Char( ( units[index] as UInt32 ) as CodePoint )
		endif
		var offset = start_of( index )
		var stop = stop_of( offset )
		cursor = index + 1
		cursorOffset = stop
		var value as CodePoint
		offset = offset + __utf8proc_iterate( units, offset, value )
		var result = Char( value )
		while offset < stop
			offset = offset + __utf8proc_iterate( units, offset, value )
			result.__Append( value )
		wend
		return result
	endoperator

	operator []=( index as Int64, value as Char )
		var start = start_of( index )
		var stop = stop_of( start )
		var replacement = value.code_units( )
		var last = units.slice( stop, units.size( ) - stop )
		units.resize( start )
		units.append_all( replacement )
		units.append_all( last )
		' A new "\r" or "\n" could be part of "\r\n"
		if replacement.size( ) > 1 or replacement[0] >= 128 as Char8 or replacement[0] = 13 as Char8 or replacement[0] = 10 as Char8 then
			ascii = false
		endif
		count = -1
		normal = 0
	endoperator

	' Finds count and starts, when they are not known
	private cold function find_chars( )
		if count >= 0 then
			return
		endif
		var found = 0
		var offset = 0
		starts.clear( )
		while offset < units.size( )
			if found % 64 = 0 then
				starts.append( offset )
			endif
			offset = stop_of( offset )
			found = found + 1
		wend
		count = found
		cursor = 0
		cursorOffset = 0
	endfunction

	' The offset of a Char's first unit
	private function start_of( index as Int64 ) as Int64
		if index < 0 or index >= size( ) then
			precondition_violation( )
		endif
		if ascii then
			return index
		endif
		var at = index - index % 64
		var offset = starts[index / 64]
		if cursor > at and cursor <= index then
			at = cursor
			offset = cursorOffset
		endif
		while at < index
			offset = stop_of( offset )
			at = at + 1
		wend
		return offset
	endfunction

	' The offset after the Char that starts at offset
	private function stop_of( offset as Int64 ) as Int64
		if ascii then
			return offset + 1
		endif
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

	' The units with canonically equivalent text written the same way
	private function normalized( ) as Char8[]
		if ascii then
			return units
		endif
		return __utf8proc_NFC( units )
	endfunction

	' Whether normalized( ) would be the units.  Most text is, and finding out
	' takes as long as normalizing it, so that is only done once
	private function is_normal( ) as Boolean
		if ascii then
			return true
		endif
		if normal = 0 then
			find_normal( )
		endif
		return normal = 1
	endfunction

	private cold function find_normal( )
		if __CompareUnits( units, __utf8proc_NFC( units ) ) = 0 then
			normal = 1
		else
			normal = 2
		endif
	endfunction

	' Writes the text and a new line to a file, without copying it.  Gives FALSE
	' when it fails
	function __WriteLine( file as Int32 ) as Boolean
		var offset = 0
		' The new line is one more unit
		while offset <= units.size( )
			var written = __WriteUnits( file, units, offset )
			if written < 1 then
				return false
			endif
			offset = offset + written
		wend
		return true
	endfunction

	' Writes the units, with no new line, as __WriteLine does
	function __Write( file as Int32 ) as Boolean
		var offset = 0
		while offset < units.size( )
			var written = __WriteText( file, units, offset )
			if written < 1 then
				return false
			endif
			offset = offset + written
		wend
		return true
	endfunction

	' Writes the units to a C FILE *.  Gives FALSE when it fails
	unsafe function __WriteTo( file as Handle ) as Boolean
		return units.size( ) = 0 or __FWriteUnits( units, 1, units.size( ) as UInt64, file ) = units.size( ) as UInt64
	endfunction

	function __Compare( other as String ) as Int32
		if is_normal( ) and other.is_normal( ) then
			return __CompareUnits( units, other.units )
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
	return lhs.__Compare( rhs ) = 0
endoperator

operator <>( lhs as String, rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <> 0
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

' Writes the units from offset on, and then a new line, to a file, which is 1 for
' standard output.  Gives how many units it wrote, which can be only some of
' them, such as to a pipe, or a negative number when it failed
declare function __WriteUnits intrinsic "write_line" ( file as Int32, units as Char8[], offset as Int64 ) as Int64
' The same, without the new line
declare function __WriteText intrinsic "write_units" ( file as Int32, units as Char8[], offset as Int64 ) as Int64

namespace std
	' The text Format and Print give a value: its AS String when it has one,
	' such as a number or a CLASS with OPERATOR AS String, the elements of an
	' array, the public member variables of any other CLASS, and otherwise its
	' type's name
	function __Text( value ) as String
		if std.refl.valid( value as String ) then
			return value as String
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
				endif
			endif
			if at >= units.size( ) then
				return "a { does not end with }"
			endif
			if units[at] <> 125 as Char8 then
				return "the spec of the {} at unit " + ( start + 1 ) as String + " is not one.  Specs are [[fill]align][+][#][0][width][.precision][type], and {{ is a {"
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
	function __IntegerText( magnitude as UInt64, negative as Boolean, spec as std.__FormatSpec ) as String
		if spec.precision >= 0 or spec.kind = 101 as Char8 then
			precondition_violation( )
		endif
		var base = 10 as UInt64
		var prefix = ""
		var letters = 87 as UInt64
		if spec.kind = 120 as Char8 then
			base = 16
			prefix = "0x"
		elseif spec.kind = 88 as Char8 then
			base = 16
			prefix = "0X"
			letters = 55
		elseif spec.kind = 111 as Char8 then
			base = 8
			prefix = "0o"
		elseif spec.kind = 98 as Char8 then
			base = 2
			prefix = "0b"
		endif
		if not spec.alternate then
			prefix = ""
		endif
		var digits as Char8[]
		var rest = magnitude
		repeat
			var digit = rest % base
			if digit < 10 then
				digits.append( ( digit + 48 ) as Char8 )
			else
				digits.append( ( digit + letters ) as Char8 )
			endif
			rest = rest / base
		until rest = 0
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

	' A float's text, which is the shortest that reads back unless the spec
	' gives a precision or the type e
	function __FloatLayout( text as String, spec as std.__FormatSpec ) as String
		if spec.kind <> 0 as Char8 and spec.kind <> 101 as Char8 then
			precondition_violation( )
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
		if std.refl.valid( std.__NumberText( value, spec ) ) then
			return std.__NumberText( value, spec )
		endif
		' The rest are for numbers
		if spec.plus or spec.alternate or spec.zero or spec.kind <> 0 as Char8 then
			precondition_violation( )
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
				precondition_violation( )
			endif
			result.append( texts[n] )
			result.append( known.pieces[n + 1] )
		next
		return result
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
			var type_name = types[spec.index]
			var integer = std.__IsIntegerName( type_name )
			var floating = std.__IsFloatName( type_name )
			var described = start + spec.text + " is for argument " + spec.index as String + ", whose type is " + type_name + ", but "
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
	function __KnownFormat( name as String const, format as String const, kinds as String const, first, ...rest ) as std.__ParsedFormat
		if std.refl.can_evaluate( kinds ) then
			const more = kinds + std.refl.typename( first ) + ";"
			return std.__KnownFormat( name, format, more, ...rest )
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
		if std.__ParseFormat( format, parsed.pieces, parsed.specs ) <> "" then
			precondition_violation( )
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
		std.__Text( value ).__Write( 1 )
	endfunction

	' Writes std.format( format, ... ) to standard output
	function print( format as String const, first, ...rest )
		std.__Format( "std.io.print", format, first, ...rest ).__Write( 1 )
	endfunction

	' The same, followed by a new line
	function println( value )
		std.__Text( value ).__WriteLine( 1 )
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
		return text.__FromChars( value, start )
	endfunction

	function from_chars( units as Char8[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		return std.numeric.__FromUnits( units, value, start )
	endfunction

	' The bytes are ASCII text
	function from_chars( bytes as Byte[], value mutable, start as Int64 = 0 ) as std.numeric.ParseResult
		return std.numeric.__FromUnits( bytes, value, start )
	endfunction

	' Whether unit can be in a number, including inf, nan and nan(1)
	function __InNumber( unit as Char8 ) as Boolean
		var c = unit as UInt8 as Int64
		return ( c >= 48 and c <= 57 ) or ( c >= 65 and c <= 90 ) or ( c >= 97 and c <= 122 ) or c = 43 or c = 45 or c = 46 or c = 95 or c = 40 or c = 41
	endfunction

	' units is a Char8[] or a Byte[]
	function __FromUnits( units, value mutable, start as Int64 ) as std.numeric.ParseResult
		if start < 0 or start > units.size( ) then
			precondition_violation( )
		endif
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
		' Only a signed type can have a -.  0 - 1 wraps in the others
		if zero - 1 as Kind < zero and at < units.size( ) then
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
						result = result - digit
					else
						fits = not add_overflows( result, digit )
						result = result + digit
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
					precondition_violation( )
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
				precondition_violation( )
			endif
			if __FClose( h ) <> 0 then
				__FileFailed( "Cannot close", path )
			endif
		endfunction

		' Reads more of the file into the buffer.  Gives FALSE at the end
		private unsafe function fill( ) as Boolean
			if is_null( file ) then
				precondition_violation( )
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
				precondition_violation( )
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
				precondition_violation( )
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

	' Standard output or standard error, with the functions of a File that write.
	' It is written directly, not kept in a buffer, so it is in order with what
	' std.io.print writes and is not lost if the program ends abruptly.  Use
	' std.io.out and std.io.error
	class StandardStream
		private var number as Int32

		' number is 1 for standard output and 2 for standard error
		function StandardStream( number as Int32 )
			if number <> 1 as Int32 and number <> 2 as Int32 then
				precondition_violation( )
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

' Moves the value out, and leaves none
declare function __TakeValue intrinsic "take_value" ( from mutable )

' A T, or nothing.  The value is held in place, not on the heap
class Optional( of T )
	private var held as __Maybe( of T )

	' Nothing
	function Optional( )
	endfunction

	function Optional( value as T )
		held.value = value
	endfunction

	function has_value( ) as Boolean
		return held.full
	endfunction

	' A copy of the value.  With no value, a precondition violation
	function value( ) as T where std.refl.copyable( T )
		if not held.full then
			precondition_violation( )
		endif
		return held.value
	endfunction

	function value_or( fallback as T ) as T where std.refl.copyable( T )
		if held.full then
			return held.value
		endif
		return fallback
	endfunction

	' Moves the value out, which leaves nothing.  With no value, a precondition
	' violation
	function take( ) as T
		if not held.full then
			precondition_violation( )
		endif
		return __TakeValue( held )
	endfunction

	function clear( )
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

function __array_find( values, value, start as Int64 = 0 ) as Optional( of Int64 ) where __has_equals( std.refl.typeof( value ) )
	for i = start to const values.size( )
		if values[i] = value then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function __array_find_if( of F )( values, test as F, start as Int64 = 0 ) as Optional( of Int64 ) where __tests( F, std.refl.elementtype( std.refl.typeof( values ) ) )
	for i = start to const values.size( )
		if test( values[i] ) then
			return std.some( i )
		endif
	next
	return Optional( of Int64 )( )
endfunction

function __array_contains( values, value ) as Boolean where __has_equals( std.refl.typeof( value ) )
	foreach element in values
		if element = value then
			return true
		endif
	next
	return false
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
		return Optional( of T )( value )
	endfunction
endnamespace

' ----------------------------------------------------------------------------
' Tasks
' ----------------------------------------------------------------------------

' Makes a task that has the callable, which is moved out of work.  It starts
' when it is given to __TaskStart
declare function __TaskNew intrinsic "task_new" ( work mutable ) as Handle
' Waits for the task, then gives its result or throws its error.  The Task is
' left with no task
declare function __TaskTake intrinsic "task_take" ( from mutable )
declare function __TaskStart lib "basically_runtime" alias "basically_task_start" ( task as Handle )
declare function __TaskDrop lib "basically_runtime" alias "basically_task_drop" ( task as Handle )
declare function __TaskDetach lib "basically_runtime" alias "basically_task_detach" ( task as Handle )
declare function __TaskSetToken lib "basically_runtime" alias "basically_task_set_token" ( task as Handle, token as Handle )
declare function __TaskToken lib "basically_runtime" alias "basically_task_token" ( task as Handle ) as Handle
declare function __TaskWaitUntil lib "basically_runtime" alias "basically_task_wait_until" ( task as Handle, time as Int64 ) as Boolean
declare function __TaskStartAfter lib "basically_runtime" alias "basically_task_start_after" ( task as Handle, first as Handle )
declare function __TasksWait lib "basically_runtime" alias "basically_tasks_wait" ( tasks as Handle[], count as Int64, until_error as Boolean ) as Int64
declare function __TokenOfTasks lib "basically_runtime" alias "basically_token_of_tasks" ( tasks as Handle[], count as Int64 ) as Handle
declare function __TaskThreads lib "basically_runtime" alias "basically_task_threads" ( ) as Int64
declare function __TokenNew lib "basically_runtime" alias "basically_token_new" ( parent as Handle ) as Handle
declare function __TokenRetain lib "basically_runtime" alias "basically_token_retain" ( token as Handle )
declare function __TokenRelease lib "basically_runtime" alias "basically_token_release" ( token as Handle )
declare function __TokenCancelAt lib "basically_runtime" alias "basically_token_cancel_at" ( token as Handle, time as Int64 )
declare function __TokenIsCancelled lib "basically_runtime" alias "basically_token_is_cancelled" ( token as Handle ) as Boolean
declare function __TokenSleep lib "basically_runtime" alias "basically_token_sleep" ( token as Handle, duration as Int64 )
declare function __TimeAfter lib "basically_runtime" alias "basically_time_after" ( duration as Int64 ) as Int64

namespace std.time
	' A length of time
	class Duration
		private var count = 0

		function Duration( )
		endfunction

		function Duration( nanoseconds as Int64 )
			count = nanoseconds
		endfunction

		function nanoseconds( ) as Int64
			return count
		endfunction
	endclass

	function seconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000000 )
	endfunction

	function seconds( count as Float64 ) as std.time.Duration
		return std.time.Duration( ( count * 1000000000.0 ) as Int64 )
	endfunction

	function milliseconds( count as Int64 ) as std.time.Duration
		return std.time.Duration( count * 1000000 )
	endfunction

	' Does nothing for at least that long
	unsafe function sleep( time as std.time.Duration )
		__TokenSleep( __AddressHandle( 0 ), time.nanoseconds( ) )
	endfunction
endnamespace

namespace std.task
	' What token.check( ) throws
	class CancelledError
		function message( ) as String
			return "The task was cancelled"
		endfunction
	endclass

	' What waiting for a task from std.task.timeout throws when it took too long
	class TimeoutError
		function message( ) as String
			return "The task took too long"
		endfunction
	endclass

	' Says when work is not wanted any more.  Copies are the same token.  The
	' runtime library's token has a count of them, and can be used by several
	' threads at once
	class Token unsafe sendable
		private var state as Handle

		unsafe function Token( )
			state = __TokenNew( __AddressHandle( 0 ) )
		endfunction

		unsafe function Token( other as std.task.Token )
			state = other.state
			if not is_null( state ) then
				__TokenRetain( state )
			endif
		endfunction

		' Takes over a reference to the runtime library's token.  A null one is
		' never cancelled
		unsafe function Token( state as Handle )
			self.state = state
		endfunction

		unsafe function ~Token( )
			if not is_null( state ) then
				__TokenRelease( state )
			endif
		endfunction

		unsafe function __State( ) as Handle
			return state
		endfunction

		unsafe function __CancelAt( time as Int64 )
			__TokenCancelAt( state, time )
		endfunction

		' Cancels it, and those that come from it
		unsafe function cancel( )
			__TokenCancelAt( state, 0 )
		endfunction

		unsafe function is_cancelled( ) as Boolean
			return __TokenIsCancelled( state )
		endfunction

		' Throws a CancelledError when it is cancelled
		function check( )
			if is_cancelled( ) then
				throw std.task.CancelledError( )
			endif
		endfunction

		' Sleeps, but throws a CancelledError as soon as it is cancelled
		unsafe function sleep( time as std.time.Duration )
			__TokenSleep( state, time.nanoseconds( ) )
			check( )
		endfunction

		' A token that is cancelled when this one is, but can be cancelled on its
		' own
		unsafe function child( ) as std.task.Token
			return std.task.Token( __TokenNew( state ) )
		endfunction

		' One that also cancels itself after a time
		unsafe function child( time as std.time.Duration ) as std.task.Token
			var result = std.task.Token( __TokenNew( state ) )
			result.__CancelAt( __TimeAfter( time.nanoseconds( ) ) )
			return result
		endfunction
	endclass

	unsafe function __NoToken( ) as std.task.Token
		return std.task.Token( __AddressHandle( 0 ) )
	endfunction
endnamespace

' The only owner of work that another thread does, whose result is a T.  When it
' is destroyed, work that has not started never does, and work that has is
' cancelled and waited for
class Task( of T )
	private var task as Handle

	unsafe function Task( task as Handle )
		self.task = task
	endfunction

	unsafe function ~Task( )
		if not is_null( task ) then
			__TaskDrop( task )
		endif
	endfunction

	unsafe function __Detach( )
		__TaskDetach( task )
		task = __AddressHandle( 0 )
	endfunction

	unsafe function __Token( ) as std.task.Token
		return std.task.Token( __TaskToken( task ) )
	endfunction

	unsafe function __Handle( ) as Handle
		return task
	endfunction

	unsafe function __DoneBy( time as Int64 ) as Boolean
		return __TaskWaitUntil( task, time )
	endfunction
endclass

namespace std.task
	' The result of a task whose function has none
	class Done
	endclass

	function __TakesNothing( F as Type const ) as Boolean
		return std.refl.valid( std.refl.value( F )( ) )
	endfunction

	function __TakesToken( F as Type const ) as Boolean
		return not std.task.__TakesNothing( F ) and std.refl.valid( std.refl.value( F )( std.refl.value( std.task.Token ) ) )
	endfunction

	function __HasResult( F as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( ) ) ) )
	endfunction

	function __HasTokenResult( F as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( std.task.Token ) ) ) ) )
	endfunction

	' What work has to take
	function __TakesNothingOrToken( F as Type const ) as Boolean
		return std.task.__TakesNothing( F ) or std.task.__TakesToken( F )
	endfunction

	' The result, if there is one, can be given to the thread that waits
	function __SendsResult( F as Type const ) as Boolean
		if std.task.__TakesNothing( F ) then
			return not std.task.__HasResult( F ) or std.refl.sendable( std.refl.typeof( std.refl.value( F )( ) ) )
		endif
		return not std.task.__HasTokenResult( F ) or std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( std.task.Token ) ) ) )
	endfunction

	' A task that dropping cancels token for.  One that is not started runs in the
	' thread that waits for it
	unsafe function __Make( of F )( work as F, token as std.task.Token, starts as Boolean )
		var held = __Maybe( of F )( )
		held.value = work
		var task = __TaskNew( held )
		__TaskSetToken( task, token.__State( ) )
		if starts then
			__TaskStart( task )
		endif
		return Task( of std.refl.typeof( work( ) ) )( task )
	endfunction

	' Calls work in another thread.  It takes no arguments, or a token that says
	' when its result is not wanted any more, which is also when parent is
	' cancelled.  It has its own copies of the variables it uses, or they are moved
	' into it
	function run( of F )( work as F, parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesNothing( F ) and std.task.__HasResult( F )
		return std.task.__Make( work, parent.child( ), true )
	endfunction

	function run( of F )( work as F, parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesNothing( F ) and not std.task.__HasResult( F )
		return std.task.__Make( function( ) as std.task.Done
			work( )
			return std.task.Done( )
		endfunction, parent.child( ), true )
	endfunction

	function run( of F )( work as F, parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesToken( F ) and std.task.__HasTokenResult( F )
		var token = parent.child( )
		return std.task.__Make( function( ) work( token ), token, true )
	endfunction

	function run( of F )( work as F, parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( F ) and std.task.__TakesNothingOrToken( F ) and std.task.__SendsResult( F ) and std.task.__TakesToken( F ) and not std.task.__HasTokenResult( F )
		var token = parent.child( )
		return std.task.__Make( function( ) as std.task.Done
			work( token )
			return std.task.Done( )
		endfunction, token, true )
	endfunction

	' Waits for the task, and gives its result or throws the error it threw
	function wait( of T )( task as Task( of T ) ) as T
		var mine = task
		return __TaskTake( mine )
	endfunction

	' Waits for at most time, and gives whether the task is done.  The task goes
	' on either way
	unsafe function wait_for( of T )( task as Task( of T ), time as std.time.Duration ) as Boolean
		return task.__DoneBy( __TimeAfter( time.nanoseconds( ) ) )
	endfunction

	' Cancels the task's token.  Work that does not look at it goes on
	function cancel( of T )( task as Task( of T ) )
		var token = task.__Token( )
		token.cancel( )
	endfunction

	' The task, but waiting for it throws a TimeoutError when it is not done time
	' from now.  It is then cancelled, and ends on its own
	unsafe function timeout( of T )( task as Task( of T ), time as std.time.Duration ) as Task( of T )
		var mine = task
		var deadline = __TimeAfter( time.nanoseconds( ) )
		var token = mine.__Token( )
		token.__CancelAt( deadline )
		return std.task.__Make( function( ) as T
			if not mine.__DoneBy( deadline ) then
				var late = mine.__Token( )
				late.cancel( )
				mine.__Detach( )
				throw std.task.TimeoutError( )
			endif
			return __TaskTake( mine )
		endfunction, token, false )
	endfunction

	unsafe function __Handles( of T )( tasks as Task( of T )[] ) as Handle[]
		var result as Handle[]
		for i = 0 to tasks.size( )
			result.append( tasks[i].__Handle( ) )
		next
		return result
	endfunction

	' A token for a task that uses the results of others, and cancels them with it
	unsafe function __TokenFor( of T )( tasks as Task( of T )[] ) as std.task.Token
		return std.task.Token( __TokenOfTasks( std.task.__Handles( tasks ), tasks.size( ) ) )
	endfunction

	unsafe function __TokenAfter( of T )( task as Task( of T ) ) as std.task.Token
		var handles as Handle[]
		handles.append( task.__Handle( ) )
		return std.task.Token( __TokenOfTasks( handles, 1 ) )
	endfunction

	' Waits until all are done, or a task that ends the wait is: any, or with
	' until_error one that threw.  Gives its index, or -1
	unsafe function __FirstOf( of T )( tasks as Task( of T )[], until_error as Boolean ) as Int64
		return __TasksWait( std.task.__Handles( tasks ), tasks.size( ), until_error )
	endfunction

	' Whether work takes a T, and maybe a token, and whether it then has a result
	function __TakesOne( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.value( F )( std.refl.value( T ) ) )
	endfunction

	function __TakesOneAndToken( F as Type const, T as Type const ) as Boolean
		return not std.task.__TakesOne( F, T ) and std.refl.valid( std.refl.value( F )( std.refl.value( T ), std.refl.value( std.task.Token ) ) )
	endfunction

	function __OneHasResult( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( T ) ) ) ) )
	endfunction

	function __OneAndTokenHasResult( F as Type const, T as Type const ) as Boolean
		return std.refl.valid( std.refl.sendable( std.refl.typeof( std.refl.value( F )( std.refl.value( T ), std.refl.value( std.task.Token ) ) ) ) )
	endfunction

	' Calls work with the value, and the token when it takes one.  With no result,
	' gives a Done
	function __Apply( of F, T )( work as F, value as T, token as std.task.Token ) where std.task.__TakesOne( F, T ) and std.task.__OneHasResult( F, T )
		return work( value )
	endfunction

	function __Apply( of F, T )( work as F, value as T, token as std.task.Token ) where std.task.__TakesOne( F, T ) and not std.task.__OneHasResult( F, T )
		work( value )
		return std.task.Done( )
	endfunction

	function __Apply( of F, T )( work as F, value as T, token as std.task.Token ) where std.task.__TakesOneAndToken( F, T ) and std.task.__OneAndTokenHasResult( F, T )
		return work( value, token )
	endfunction

	function __Apply( of F, T )( work as F, value as T, token as std.task.Token ) where std.task.__TakesOneAndToken( F, T ) and not std.task.__OneAndTokenHasResult( F, T )
		work( value, token )
		return std.task.Done( )
	endfunction

	function __Give( of F )( work as F ) where std.task.__TakesNothing( F ) and std.task.__HasResult( F )
		return work( )
	endfunction

	function __Give( of F )( work as F ) where std.task.__TakesNothing( F ) and not std.task.__HasResult( F )
		work( )
		return std.task.Done( )
	endfunction

	' What work has to take after a task with a T, or for a T error
	function __TakesValue( F as Type const, T as Type const ) as Boolean
		return std.task.__TakesOne( F, T ) or std.task.__TakesOneAndToken( F, T )
	endfunction

	function __SendsApplied( F as Type const, T as Type const ) as Boolean
		return std.refl.sendable( std.refl.typeof( std.task.__Apply( std.refl.value( F ), std.refl.value( T ), std.refl.value( std.task.Token ) ) ) )
	endfunction

	' Calls work with the task's result when it is done, in another thread, and
	' gives a task for what work gives.  When the task throws, work is not called
	' and the error is the new task's
	unsafe function and_then( of T, F )( task as Task( of T ), work as F ) where std.refl.sendable( F ) and std.task.__TakesValue( F, T ) and std.task.__SendsApplied( F, T )
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) std.task.__Apply( work, __TaskTake( mine ), token ), token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' The task, but when it throws an E, the result is what work gives for the
	' error.  Other errors are the new task's
	unsafe function recover( of T, F )( task as Task( of T ), E as Type const, work as F ) as Task( of T ) where std.refl.sendable( F ) and std.task.__TakesValue( F, E ) and std.refl.typeof( std.task.__Apply( work, std.refl.value( E ), std.refl.value( std.task.Token ) ) ) is T
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) as T
			var given = Optional( of T )( )
			try
				given = std.some( __TaskTake( mine ) )
			catch( e as E )
				given = std.some( std.task.__Apply( work, e, token ) )
			endtry
			return given.take( )
		endfunction, token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' The same for any error, which work is not given.  When it is the new task that
	' was cancelled, nothing wants its result, so work is not called
	unsafe function recover( of T, F )( task as Task( of T ), work as F ) as Task( of T ) where std.refl.sendable( F ) and std.task.__TakesNothing( F ) and std.refl.typeof( std.task.__Give( work ) ) is T
		var mine = task
		var first = mine.__Handle( )
		var token = std.task.__TokenAfter( mine )
		var result = std.task.__Make( function( ) as T
			var given = Optional( of T )( )
			try
				given = std.some( __TaskTake( mine ) )
			catch( e )
				if token.is_cancelled( ) then
					throw e
				endif
				given = std.some( std.task.__Give( work ) )
			endtry
			return given.take( )
		endfunction, token, false )
		__TaskStartAfter( result.__Handle( ), first )
		return result
	endfunction

	' A task for the results of all, in the same order.  When one throws, waiting
	' for the new task throws the first error, and the others are cancelled
	unsafe function all( of T )( tasks as Task( of T )[] ) as Task( of T[] )
		var mine = tasks
		var token = std.task.__TokenFor( mine )
		return std.task.__Make( function( ) as T[]
			var results as T[]
			var failed = std.task.__FirstOf( mine, true )
			if failed >= 0 then
				token.cancel( )
				results.append( __TaskTake( mine[failed] ) )
			endif
			for i = 0 to mine.size( )
				results.append( __TaskTake( mine[i] ) )
			next
			return results
		endfunction, token, false )
	endfunction

	' A task for the result, or error, of the first that is done.  The others are
	' then cancelled, and end on their own.  With no tasks, a precondition violation
	unsafe function race( of T )( tasks as Task( of T )[] ) as Task( of T )
		if tasks.size( ) = 0 then
			precondition_violation( )
		endif
		var mine = tasks
		var token = std.task.__TokenFor( mine )
		return std.task.__Make( function( ) as T
			var first = std.task.__FirstOf( mine, false )
			token.cancel( )
			for i = 0 to mine.size( )
				if i <> first then
					mine[i].__Detach( )
				endif
			next
			return __TaskTake( mine[first] )
		endfunction, token, false )
	endfunction

	' Whether copying a T copies its bytes, which is faster than moving each
	function __IsPlain( T as Type const ) as Boolean
		return not std.refl.isclass( T ) and not std.refl.valid( std.refl.rank( T ) )
	endfunction

	' The results of work for a part of an array.  The part is in order when its
	' elements are plain, and otherwise from last to first, so that each can be
	' moved to work
	function __MapPiece( of T, F )( piece as T[], work as F, token as std.task.Token )
		var results as std.refl.typeof( std.task.__Apply( work, std.refl.value( T ), token ) )[]
		results.reserve( piece.size( ) )
		if std.task.__IsPlain( T ) then
			foreach value in piece
				token.check( )
				results.append( std.task.__Apply( work, value, token ) )
			next
		else
			var rest = piece
			while rest.size( ) > 0
				token.check( )
				results.append( std.task.__Apply( work, rest.pop( ), token ) )
			wend
		endif
		return results
	endfunction

	' Moves all of values to the end of into
	function __MoveAll( of T )( into as T[] mutable, values as T[] )
		if std.task.__IsPlain( T ) then
			into.append_all( values )
		else
			var rest = values
			rest.reverse( )
			while rest.size( ) > 0
				into.append( rest.pop( ) )
			wend
		endif
	endfunction

	' Moves the array out of a variable, which is then empty
	function __TakeArray( of T )( from as T[] mutable ) as T[]
		var result as T[]
		swap( result, from )
		return result
	endfunction

	' What work gives for each value, in the same order.  Each thread has several
	' parts of the array, so that one slow part does not leave the others waiting.
	' The first error cancels the rest, and is thrown once they have ended
	unsafe function parallel_map( of T, F )( values as T[], work as F, parent as std.task.Token = std.task.__NoToken( ) ) where std.refl.sendable( T ) and std.refl.sendable( F ) and std.refl.copyable( F ) and std.task.__TakesValue( F, T ) and std.task.__SendsApplied( F, T )
		var size = values.size( )
		var count = size
		var pieces = std.math.min( count, __TaskThreads( ) * 4 )
		var tasks as Task( of std.refl.typeof( std.task.__MapPiece( values, work, parent ) ) )[]
		tasks.reserve( pieces )
		' From the last part to the first, as elements are moved from the end
		if std.task.__IsPlain( T ) then
			while pieces > 0
				pieces = pieces - 1
				var start = count * pieces / ( pieces + 1 )
				var piece = values.slice( start, count - start )
				count = start
				tasks.append( std.task.run( function( token as std.task.Token ) std.task.__MapPiece( piece, work, token ), parent ) )
			wend
		else
			var rest = values
			while pieces > 0
				pieces = pieces - 1
				var start = count * pieces / ( pieces + 1 )
				var piece as T[]
				piece.reserve( count - start )
				while rest.size( ) > start
					piece.append( rest.pop( ) )
				wend
				count = start
				tasks.append( std.task.run( function( token as std.task.Token ) std.task.__MapPiece( std.task.__TakeArray( piece ), work, token ), parent ) )
			wend
		endif
		var parts = std.task.wait( std.task.all( tasks ) )
		var results as std.refl.typeof( std.task.__Apply( work, std.refl.value( T ), parent ) )[]
		results.reserve( size )
		while parts.size( ) > 0
			std.task.__MoveAll( results, parts.pop( ) )
		wend
		return results
	endfunction

	' Lets the task run on its own.  Its result, or error, is not kept.  It ends
	' with the program, whether it is finished or not
	function detach( of T )( task as Task( of T ) )
		var mine = task
		mine.__Detach( )
	endfunction
endnamespace

' ----------------------------------------------------------------------------
' Errors
' ----------------------------------------------------------------------------

' A simple error to throw, with a message, a code, or both.  It is not special
' to the language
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
