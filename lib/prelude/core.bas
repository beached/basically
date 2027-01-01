' Basically prelude
' Parsed before user code.  As much of the language as possible is defined here,
' in Basically, rather than in the compiler.

operator +( readonly value ) precedence 2
	return value
endoperator

' Integers wrap, as 0 - value does.  The sign of a float always flips, even for
' 0.0 and NaN
operator -( readonly value ) precedence 2
	__Negate( value )
	return value
endoperator

declare function __Negate intrinsic "negate" ( value mutable )

namespace std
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
endnamespace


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

	' Checks cond in debug builds (-O0, or --check-std-post).  When not in a
	' debug build, neither cond nor message is evaluated.  A false cond is a
	' precondition violation
	declare function assert intrinsic "assert" ( cond as Boolean )
	declare function assert intrinsic "assert" ( cond as Boolean, message as String )

	' Checks cond in all builds.  A false cond is a precondition violation
	declare function ensure intrinsic "ensure" ( cond as Boolean )
	declare function ensure intrinsic "ensure" ( cond as Boolean, message as String )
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

' The parts of std.refl.check_class_invariants.  The position of the first
' clause of value's class that does not hold, or -1.  Nothing is stopped
declare function __failed_invariant intrinsic "failed_invariant" ( value ) as Int64

' The text of that clause's condition
declare function __invariant_check intrinsic "invariant_check" ( value, position as Int64, text as String mutable )

' How many values the clause's message takes, or -1 when it has no message.
' text is set to what is before value number part, or after the last one
declare function __invariant_message intrinsic "invariant_message" ( value, position as Int64, part as Int64, text as String mutable ) as Int64

declare function __invariant_argument intrinsic "invariant_argument" ( value, position as Int64, index as Int64 ) as Int64

namespace std.refl
	' The first invariant clause that does not hold
	class InvariantFailure
		' Which clause it is, counting from 0
		var position = 0
		' Its condition, as written
		var check = ""
		' Its message with the values filled in, when it has one
		var message as Optional( of String )
	endclass
endnamespace

' std.refl.check_class_invariants( value ): runs each invariant clause of
' value's class in order, up to the first that does not hold, which is returned.
' Nothing when they all hold, or the class has none
function __check_class_invariants( readonly value ) as Optional( of std.refl.InvariantFailure )
	var position = __failed_invariant( value )
	if position < 0 then
		return Optional( of std.refl.InvariantFailure )( )
	endif
	var failure as std.refl.InvariantFailure
	failure.position = position
	__invariant_check( value, position, failure.check )
	var message = ""
	var count = __invariant_message( value, position, 0, message )
	if count >= 0 then
		var i = 0
		while i < count
			message.append( __invariant_argument( value, position, i ) as String )
			var after = ""
			_ = __invariant_message( value, position, i + 1, after )
			message.append( after )
			i += 1
		wend
		failure.message = Optional( of String )( message )
	endif
	return Optional( of std.refl.InvariantFailure )( failure )
endfunction

namespace std.optimization
	' Immediately after VAR values = T[n].  The caller must write each element
	' from first up to but excluding limit before anything reads it.
	declare function will_write_promise intrinsic "will_write_promise" ( values mutable, first as Int64, limit as Int64 )

	' The optimizer has to make value, and takes it to be read here.  An array,
	' String or object is also taken to be changed, but a number is not.  Without this, work whose result nothing uses can be removed, as in a
	' benchmark.  No instructions are made for it
	declare function do_not_optimize intrinsic "do_not_optimize" ( value )
	' Each gives condition, and tells the optimizer which way it usually goes,
	' e.g. IF std.optimization.unlikely( at >= size ) THEN.  Add one where a
	' profile points, and measure it: a wrong one makes code slower
	declare function likely intrinsic "likely" ( condition as Boolean ) as Boolean
	declare function unlikely intrinsic "unlikely" ( condition as Boolean ) as Boolean

	private declare function __prefetch intrinsic "llvm.prefetch.p0" ( address as Handle, rw as Int32, locality as Int32, data as Int32 )

	' Asks the CPU to bring values[index] from memory into its cache, without
	' waiting for it, e.g. some way ahead in a loop that a profile shows waiting
	' for memory.  It is only a hint: nothing is read or changed, and an index
	' that values does not have does no harm.  Measure it: one that does not help
	' costs a little
	unsafe function prefetch( of T )( values as View( of T[] ), index as Int64 )
		' No range check: a prefetch of any address neither faults nor gives the
		' program anything.  The arithmetic wraps, so no index stops the program.
		' For reading, to keep in every level of cache, and of data
		__prefetch( std.sys.offset( values.__Data( ), index.mul_wrapped( std.refl.sizeof( T ) ) ), 0, 3, 1 )
	endfunction

	' Passed to a constructor to promise that its data is valid, so that it need
	' not be checked, e.g. String( units, std.optimization.promise_valid_data ).
	' A broken promise is a precondition violation in a debug build.  Otherwise it
	' gives wrong results, or a later precondition violation
	class PromiseValidData
		function PromiseValidData( )
		endfunction
	endclass

	const promise_valid_data = std.optimization.PromiseValidData( )
endnamespace

namespace std.refl
	' The compiler implements the reflection queries. alignof uses this helper
	' when the operand is a dynamic array value.
	declare function __buffer_alignment intrinsic "array_buffer_alignment" ( values ) as Int64

	' The kinds of item that std.refl.block_items can be asked for
	enum Items
		lines
		functions
	endenum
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

	' Writes a number, Boolean, Char8, Byte, Handle, numeric vector or LAYOUT C object to memory
	declare function store intrinsic "handle_store" ( dest as Handle, value )

	' A writable, non-escaping MutableView( of T[] ) of the count Ts at from.
	' from must be aligned for T and valid for count elements while the view is used
	declare function mutable_view intrinsic "sys_mutable_view" ( T as Type const, from as Handle, count as Int64 ) as MutableView( of T[] )

	' A read-only, non-escaping View( of T[] ) of the count Ts at from.
	' from must be aligned for T and valid for count elements while the view is used
	declare function readonly_view intrinsic "sys_readonly_view" ( T as Type const, from as Handle, count as Int64 ) as View( of T[] )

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
	unsafe function view( of T )( readonly values as T[], count as Int64 ) as T[]
		pre( count >= 0 and count <= values.size( ), "count is negative or more than the array has" )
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
	' The smaller and the larger of two values that have a <, or of each lane of
	' two vectors.  Of two equal values that < orders, the first is given.  For
	' floating point, the result is NaN when either value is NaN
	declare function __min intrinsic "min" ( a, b )
	declare function __max intrinsic "max" ( a, b )

	function min( of T )( readonly a as T, readonly b as T ) as T where __has_less( T )
		when __is_lanewise_ordered( T ) then
			return std.math.__min( a, b )
		else
			if b < a then
				return b
			endif
			return a
		endwhen
	endfunction

	function max( of T )( readonly a as T, readonly b as T ) as T where __has_less( T )
		when __is_lanewise_ordered( T ) then
			return std.math.__max( a, b )
		else
			if a < b then
				return b
			endif
			return a
		endwhen
	endfunction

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
		pre( a >= 1 and b >= 1, "number is not more than 0" )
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
		pre( a >= 1 and b >= 1, "number is not more than 0" )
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

	' For each lane, the lane of when_true where the mask is true, otherwise of
	' when_false.  With a Boolean, one of two values
	declare function select intrinsic "select" ( choice, when_true, when_false )

	' A vector of lanes taken from v, or from a then b, as numbered: a's lanes
	' first, then b's.  The lanes are constants, and there can be more or fewer
	' than v has, e.g. shuffle( v, 3, 2, 1, 0 ) reverses a Float32x4 and
	' shuffle( a, b, 0, 4 ) gives a Float32x2 of the first lane of each
	declare function shuffle intrinsic "shuffle" ( values )

	' For each lane, table[indices[lane]] when indices[lane] is less than the
	' lane count, or 0.  table is a UInt8 or Int8 vector and indices is a UInt8
	' vector with the same number of lanes
	declare function swizzle intrinsic "swizzle" ( table, indices )

	' For each lane of indices (16, 32 or 64 bytes), table[indices[lane] & 15],
	' using a 16-byte table broadcast across every 128-bit lane
	declare function lookup16 intrinsic "lookup16" ( table, indices )

	' Whether any lane, or every lane, of a mask is true
	declare function any intrinsic "any" ( choice )
	declare function all intrinsic "all" ( choice )

	' Whether every lane of an integer vector is 0
	declare function is_zero intrinsic "is_zero" ( values ) as Boolean

	' The lanes of a mask as the bits of a number, 1 where one is true.  Lane 0 is
	' the lowest bit
	declare function bits intrinsic "bits" ( choice )

	' A mask of type MaskType whose lane n is bit n of bits
	declare function from_bits intrinsic "from_bits" ( MaskType as Type const, bits as UInt64 ) as MaskType

	' Packs 2 x 32-lane or 4 x 16-lane masks into one UInt64 (m0 in the lowest bits)
	declare function pack_bits intrinsic "pack_bits" ( m0, m1 ) as UInt64
	declare function pack_bits intrinsic "pack_bits" ( m0, m1, m2, m3 ) as UInt64

	' Upper half of lane-by-lane widening integer multiply: (a * b) >> bits.
	' Lowers to vpmulhuw / vpmulhw for 16-bit lanes on x86-64
	declare function mul_high intrinsic "mul_high" ( a, b )

	' Widening pairwise multiply-add: result[n] = v[2n] * w[2n] + v[2n + 1] * w[2n + 1].
	' Supports UInt8x16 -> UInt16x8 (w lanes < 128, sums <= 32767) and
	' UInt16x8 -> UInt32x4 (lanes < 32768) or Int16x8 -> Int32x4
	declare function mul_add_pairs intrinsic "mul_add_pairs" ( values, weights )

	' Narrowing saturating pack of two 128-bit integer vectors into one:
	' UInt32x4 -> UInt16x8, UInt16x8 -> UInt8x16, Int32x4 -> Int16x8, Int16x8 -> Int8x16
	declare function pack_saturated intrinsic "pack_saturated" ( low, high )

	' Writes the lanes of a vector to values[index] on.  The elements must
	' exist: index to index + lanes( value ) - 1 must be valid indices
	declare function store intrinsic "store" ( value, values mutable, index as Int64 )
	declare function __store_view intrinsic "store" ( value, values, index as Int64 )
	function store( of T )( readonly value, readonly values as MutableView( of T ), index as Int64 )
		std.simd.__store_view( value, values, index )
	endfunction

	' Loads count lanes (0 <= count <= lanes( T )) from values[index] on,
	' zeroing the remaining lanes
	declare function load_partial intrinsic "load_partial" ( T as Type const, values, index as Int64, count as Int64 ) as T

	' Loads half the lanes (64 bits) from values[index] on into the low half
	' of a 128-bit vector, zeroing the high half
	declare function load_low intrinsic "load_low" ( T as Type const, values, index as Int64 ) as T
endnamespace

' The text of a vector, its lanes in brackets: (1.0, 2.0)
function __VectorText( readonly values ) as String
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
declare function __Swap intrinsic "swap" ( a mutable, b mutable )

' Keeping a value in memory the compiler does not manage, as a channel or a task
' does.  __MoveToHandle moves the value there, and __MoveFromHandle moves it
' out again.  The memory must hold std.refl.sizeof( T ) bytes, aligned to
' std.refl.alignof( T ), and each value moved in must be moved out once, or it
' is never destroyed
declare function __MoveToHandle intrinsic "move_to_handle" ( at as Handle, value )
declare function __MoveFromHandle intrinsic "move_from_handle" ( T as Type const, at as Handle ) as T
' Reads count values of any type that are kept at at, without moving them out.
' Threads can read one together as long as none changes it or moves it out
declare function __BorrowAt intrinsic "sys_readonly_view" ( T as Type const, at as Handle, count as Int64 ) as View( of T[] )

function __HasCustomSwap( T as Type const ) as Boolean
	return ( std.refl.is_class( T ) or std.refl.is_union( T ) ) and std.refl.is_valid( std.refl.value( T ).swap( std.refl.value( T ) ) )
endfunction

namespace std
	' Exchanges two values.  Calls a.swap( b ) when the class defines one,
	' otherwise moves their storage without copying
	function swap( of T )( a as T mutable, b as T mutable ) where __HasCustomSwap( T )
		a.swap( b )
	endfunction

	function swap( of T )( a as T mutable, b as T mutable ) where not __HasCustomSwap( T )
		__Swap( a, b )
	endfunction
endnamespace

namespace std
	' Moves the value out of value, which is left with the default value of its
	' type, e.g. a null Handle or an empty array.  It moves out of what is never
	' moved, such as a member variable or an element
	function take( value mutable )
		alias Kind = std.refl.typeof( value )
		var result as Kind
		swap( result, value )
		return result
	endfunction
endnamespace

' Integer exponentiation by squaring.  A negative exponent gives 0
operator **( readonly base, readonly exponent ) precedence 1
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

operator <=>( readonly lhs, readonly rhs ) precedence 9 as Int32
	if lhs < rhs then
		return -1
	elseif rhs < lhs then
		return 1
	endif
	return 0
endoperator

operator cmp( readonly lhs, readonly rhs ) precedence 9 as Int32
	return lhs <=> rhs
endoperator

' Compound assignment operators.  The typed ( of T ) overloads let an untyped
' literal on the right take lhs's type (e.g. UInt8 += 5); the untyped overloads
' handle mixed-type operations (e.g. String += Char, or user operators)
operator +=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs + rhs
endoperator
operator +=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs + rhs
endoperator

operator -=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs - rhs
endoperator
operator -=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs - rhs
endoperator

operator *=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs * rhs
endoperator
operator *=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs * rhs
endoperator

operator /=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs / rhs
endoperator
operator /=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs / rhs
endoperator

operator %=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs % rhs
endoperator
operator %=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs % rhs
endoperator

operator **=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs ** rhs
endoperator
operator **=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs ** rhs
endoperator

operator <<=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs << rhs
endoperator
operator <<=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs << rhs
endoperator

operator >>=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs >> rhs
endoperator
operator >>=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs >> rhs
endoperator

operator &=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs & rhs
endoperator
operator &=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs & rhs
endoperator

operator ^=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs ^ rhs
endoperator
operator ^=( lhs mutable, readonly rhs ) precedence 15
	lhs = lhs ^ rhs
endoperator

operator |=( of T )( lhs as T mutable, readonly rhs as T ) precedence 15
	lhs = lhs | rhs
endoperator
operator |=( lhs mutable, readonly rhs ) precedence 15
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

namespace std
	' Whether an integer operation would overflow
	declare function add_overflows intrinsic "add_overflows" ( lhs, rhs ) as Boolean
	declare function sub_overflows intrinsic "sub_overflows" ( lhs, rhs ) as Boolean
	declare function mul_overflows intrinsic "mul_overflows" ( lhs, rhs ) as Boolean
	declare function div_overflows intrinsic "div_overflows" ( lhs, rhs ) as Boolean
endnamespace

' FOR loop support.  FOR i = first TO bound STEP increment runs while i has
' not reached bound, which is exclusive in both directions.  A negative
' increment counts down.  An increment of 0 is a precondition violation
function __WithinBoundary( readonly counter, readonly bound, readonly increment ) as Boolean
	if increment = 0 then
		precondition_violation( "step of a for is 0" )
	endif
	if increment < 0 then
		return bound < counter
	endif
	return counter < bound
endfunction

' Compare before stepping.  If bound - increment saturates, every counter
' reaches or passes the bound in that direction.  Only add when strictly short.
function __CrossesBoundary( readonly counter, readonly bound, readonly increment ) as Boolean
	if increment = 0 then
		precondition_violation( "step of a for is 0" )
	endif
	var limit = bound.sub_saturated( increment )
	if increment < 0 then
		return counter <= limit
	endif
	return counter >= limit
endfunction

' ----------------------------------------------------------------------------
' Predicates for calls, for WHERE
' ----------------------------------------------------------------------------

function __Accepts( R as Type const, value as R )
endfunction

namespace std
	' Whether an F can be called with values of the other types
	function is_callable( F as Type const ) as Boolean
		return std.refl.is_valid( std.refl.value( F )( ) )
	endfunction

	function is_callable( F as Type const, A as Type const ) as Boolean
		return std.refl.is_valid( std.refl.value( F )( std.refl.value( A ) ) )
	endfunction

	function is_callable( F as Type const, A as Type const, B as Type const ) as Boolean
		return std.refl.is_valid( std.refl.value( F )( std.refl.value( A ), std.refl.value( B ) ) )
	endfunction

	' The same, where the result is an R, or widens to one
	function is_callable_as( R as Type const, F as Type const ) as Boolean
		return std.refl.is_valid( __Accepts( R, std.refl.value( F )( ) ) )
	endfunction

	function is_callable_as( R as Type const, F as Type const, A as Type const ) as Boolean
		return std.refl.is_valid( __Accepts( R, std.refl.value( F )( std.refl.value( A ) ) ) )
	endfunction

	function is_callable_as( R as Type const, F as Type const, A as Type const, B as Type const ) as Boolean
		return std.refl.is_valid( __Accepts( R, std.refl.value( F )( std.refl.value( A ), std.refl.value( B ) ) ) )
	endfunction
endnamespace

' Adds the bytes of a view to the end, all at once, which std.Sink uses
unsafe function __AppendBytes( dest as Byte[] mutable, readonly bytes as View( of Byte[] ) )
	if bytes.size( ) > 0 then
		dest.append_all( std.sys.view( Byte, bytes.__Data( ), bytes.size( ) ) )
	endif
endfunction
