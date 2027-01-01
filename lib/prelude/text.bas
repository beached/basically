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

	function lanes( readonly units as std.simd.UInt8x16 ) as std.simd.Booleanx16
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

	unsafe function lanes( readonly units as std.simd.UInt8x16 ) as std.simd.Booleanx16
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
	pre( size >= 0 )
	pre( start >= 0, "start {} out of range for size {}", start, size )
	post( Result = -1 or ( Result >= start and Result < size ) )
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
	pre( size >= 0 and count >= 0 )
	pre( start >= 0, "start {} out of range for size {}", start, size )
	post( Result = -1 or ( Result >= start and Result <= size - count ) )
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

function __CompareUnits( readonly lhs as Char8[], readonly rhs as Char8[] ) as Int32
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
function __DecodeLossy( readonly units as Char8[] ) as String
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

function __ReplaceInvalid( readonly units as Char8[] ) as String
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
function __CodePointOf( readonly text as String ) as CodePoint
	var points = text.code_points( )
	if points.size( ) <> 1 then
		precondition_violation( "text is not exactly one code point" )
	endif
	return points[0]
endfunction

namespace std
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
		function Char( readonly text as String )
			pre( text.size( ) = 1, "text is not exactly one Char" )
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
endnamespace

alias Char = std.Char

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

' __utf8proc_iterate, but never less than a unit on, so that even text that is
' not valid UTF-8, from a broken promise_valid_data, is stepped through
function __UnitStep( readonly units as Char8[], offset as Int64, value as CodePoint mutable ) as Int64
	return std.math.max( __utf8proc_iterate( units, offset, value ), 1 )
endfunction

' The offset after the Char that starts at offset
function __CharStop( readonly units as Char8[], offset as Int64 ) as Int64
	var state = 0 as Int32
	var previous as CodePoint
	var stop = offset + __UnitStep( units, offset, previous )
	while stop < units.size( )
		var value as CodePoint
		var length = __UnitStep( units, stop, value )
		if __utf8proc_grapheme_break_stateful( previous, value, state ) then
			break
		endif
		previous = value
		stop = stop + length
	wend
	return stop
endfunction

function __FindChars( readonly units as Char8[] ) as __CharPlaces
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

function __CountChars( readonly units as Char8[] ) as Int64
	var count = 0
	var offset = 0
	while offset < units.size( )
		offset = __CharStop( units, offset )
		count = count + 1
	wend
	return count
endfunction

' Whether the units are all ASCII, without "\r", which is what most text is.
' It looks at them in a few loads that overlap, and at short text, which most
' is, without a loop
unsafe function __IsPlainAscii( readonly units as Char8[] ) as Boolean
	var count = units.size( )
	if count >= 16 then
		if count > 32 then
			var i = 0
			while i < count - 32
				if not __IsPlainBlock( std.simd.UInt8x32( units, i ) ) then
					return false
				endif
				i = i + 32
			wend
			return __IsPlainBlock( std.simd.UInt8x32( units, count - 32 ) )
		endif
		readonly var first = std.simd.UInt8x16( units, 0 )
		readonly var last = std.simd.UInt8x16( units, count - 16 )
		return not std.simd.any( ( first > std.simd.UInt8x16( 127u8 ) ) or ( first = std.simd.UInt8x16( 13u8 ) ) or ( last > std.simd.UInt8x16( 127u8 ) ) or ( last = std.simd.UInt8x16( 13u8 ) ) )
	endif
	var from = std.sys.handle_of( units )
	if count >= 8 then
		return __IsPlainWord( std.sys.view( UInt64, from, 1 )[0] ) and __IsPlainWord( std.sys.view( UInt64, std.sys.offset( from, count - 8 ), 1 )[0] )
	elseif count >= 4 then
		readonly var low = std.sys.view( UInt32, from, 1 )[0] as UInt64
		readonly var high = std.sys.view( UInt32, std.sys.offset( from, count - 4 ), 1 )[0] as UInt64
		return __IsPlainWord( low | ( high << 32 ) )
	endif
	for n = 0 to count
		var unit = units[n] as UInt8
		if unit > 127u8 or unit = 13u8 then
			return false
		endif
	next
	return true
endfunction

function __IsPlainBlock( block as std.simd.UInt8x32 ) as Boolean
	return not std.simd.any( ( block > std.simd.UInt8x32( 127u8 ) ) or ( block = std.simd.UInt8x32( 13u8 ) ) )
endfunction

' Whether the 8 units of a word are ASCII without "\r"
function __IsPlainWord( word as UInt64 ) as Boolean
	' 0 where a unit is "\r", which the subtraction borrows into the top bit of
	readonly var other = word ^ &H0D0D0D0D0D0D0D0Du64
	readonly var returns = other.sub_wrapped( &H0101010101010101u64 ) & ( !other )
	return ( ( word | returns ) & &H8080808080808080u64 ) = 0u64
endfunction

' What a String's text_state is for the units: 0 when they are all ASCII, without
' "\r\n", so that each is a Char, and otherwise 3.  -1 when they are not valid
' UTF-8
function __UnitsState( readonly units as Char8[] ) as Int64
	if __IsPlainAscii( units ) then
		return 0
	endif
	' Checking by block needs instructions that look up 16 bytes at once to be
	' quicker, and a few units are quicker one at a time anyway
	when std.target.has( "ssse3" ) or std.target.arch = "aarch64" then
		if units.size( ) >= 16 then
			return __UnitsStateByBlock( units )
		endif
	endwhen
	return __UnitsStateByChar( units )
endfunction

' What is wrong with the UTF-8 of a block, which before came before: a lane
' that is not 0 for each mistake.  This is the check of Keiser and Lemire,
' "Validating UTF-8 In Less Than One Instruction Per Byte".  Each table gives the
' mistakes that 4 bits of a pair of units allow, and a mistake is one that all
' three allow
function __Utf8Errors( before as std.simd.UInt8x32, block as std.simd.UInt8x32 ) as std.simd.UInt8x32
	' The units 1, 2 and 3 before each of the block
	readonly var back1 = std.simd.shuffle( before, block, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61, 62 )
	readonly var back2 = std.simd.shuffle( before, block, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60, 61 )
	readonly var back3 = std.simd.shuffle( before, block, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 59, 60 )
	' The high and low half of the first of a pair, and the high half of the second
	readonly var first_high = std.simd.UInt8x16( &H02u8, &H02u8, &H02u8, &H02u8, &H02u8, &H02u8, &H02u8, &H02u8, &H80u8, &H80u8, &H80u8, &H80u8, &H21u8, &H01u8, &H15u8, &H49u8 )
	readonly var first_low = std.simd.UInt8x16( &HE7u8, &HA3u8, &H83u8, &H83u8, &H8Bu8, &HCBu8, &HCBu8, &HCBu8, &HCBu8, &HCBu8, &HCBu8, &HCBu8, &HCBu8, &HDBu8, &HCBu8, &HCBu8 )
	readonly var second_high = std.simd.UInt8x16( &H01u8, &H01u8, &H01u8, &H01u8, &H01u8, &H01u8, &H01u8, &H01u8, &HE6u8, &HAEu8, &HBAu8, &HBAu8, &H01u8, &H01u8, &H01u8, &H01u8 )
	readonly var pairs = std.simd.lookup16( first_high, back1 >> std.simd.UInt8x32( 4u8 ) ) & std.simd.lookup16( first_low, back1 & std.simd.UInt8x32( 15u8 ) ) & std.simd.lookup16( second_high, block >> std.simd.UInt8x32( 4u8 ) )
	' 128 where a unit has to be the third or fourth of a code point, which is
	' where pairs has two continuations
	readonly var later = ( back2.sub_saturated( 96u8 ) | back3.sub_saturated( 112u8 ) ) & std.simd.UInt8x32( 128u8 )
	return later ^ pairs
endfunction

function __UnitsStateByBlock( readonly units as Char8[] ) as Int64
	var state = 0
	var offset = 0
	' Zeros come before the first block, which end no code point
	var before = std.simd.UInt8x32( 0u8 )
	var errors = std.simd.UInt8x32( 0u8 )
	' Not 0 when the last block ends part way through a code point
	var incomplete = std.simd.UInt8x32( 0u8 )
	var after_return = 0u64
	readonly var last_may_be = std.simd.UInt8x32( 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 239u8, 223u8, 191u8 )
	while offset + 32 <= units.size( )
		readonly var block = std.simd.UInt8x32( units, offset )
		if std.simd.is_zero( block & std.simd.UInt8x32( 128u8 ) ) then
			errors = errors | incomplete
			incomplete = std.simd.UInt8x32( 0u8 )
		else
			state = 3
			errors = errors | __Utf8Errors( before, block )
			incomplete = block.sub_saturated( last_may_be )
		endif
		' "\r\n" is one Char
		readonly var returns = std.simd.bits( block = std.simd.UInt8x32( 13u8 ) )
		if ( ( ( returns << 1 ) | after_return ) & std.simd.bits( block = std.simd.UInt8x32( 10u8 ) ) ) <> 0u64 then
			state = 3
		endif
		after_return = ( returns >> 31 ) & 1u64
		before = block
		offset += 32
	wend
	if offset < units.size( ) then
		' What is past the end is zeros, which end no code point
		readonly var block = std.simd.load_partial( std.simd.UInt8x32, units, offset, units.size( ) - offset )
		if std.simd.is_zero( block & std.simd.UInt8x32( 128u8 ) ) then
			errors = errors | incomplete
			incomplete = std.simd.UInt8x32( 0u8 )
		else
			state = 3
			errors = errors | __Utf8Errors( before, block )
			incomplete = block.sub_saturated( last_may_be )
		endif
		readonly var returns = std.simd.bits( block = std.simd.UInt8x32( 13u8 ) )
		if ( ( ( returns << 1 ) | after_return ) & std.simd.bits( block = std.simd.UInt8x32( 10u8 ) ) ) <> 0u64 then
			state = 3
		endif
	endif
	if not std.simd.is_zero( errors | incomplete ) then
		return -1
	endif
	return state
endfunction

' UTF-8 validity only (no "\r\n" check), for __IsValidUtf8
function __IsValidUtf8ByBlock( readonly units as Char8[] ) as Boolean
	var offset = 0
	var before = std.simd.UInt8x32( 0u8 )
	var errors = std.simd.UInt8x32( 0u8 )
	var incomplete = std.simd.UInt8x32( 0u8 )
	readonly var last_may_be = std.simd.UInt8x32( 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 255u8, 239u8, 223u8, 191u8 )
	while offset + 32 <= units.size( )
		readonly var block = std.simd.UInt8x32( units, offset )
		if std.simd.is_zero( block & std.simd.UInt8x32( 128u8 ) ) then
			errors = errors | incomplete
			incomplete = std.simd.UInt8x32( 0u8 )
		else
			errors = errors | __Utf8Errors( before, block )
			incomplete = block.sub_saturated( last_may_be )
		endif
		before = block
		offset += 32
	wend
	if offset < units.size( ) then
		readonly var block = std.simd.load_partial( std.simd.UInt8x32, units, offset, units.size( ) - offset )
		if std.simd.is_zero( block & std.simd.UInt8x32( 128u8 ) ) then
			errors = errors | incomplete
			incomplete = std.simd.UInt8x32( 0u8 )
		else
			errors = errors | __Utf8Errors( before, block )
			incomplete = block.sub_saturated( last_may_be )
		endif
	endif
	return std.simd.is_zero( errors | incomplete )
endfunction

' __UnitsState one Char at a time, for a CPU where checking by block is slow
function __UnitsStateByChar( readonly units as Char8[] ) as Int64
	var state = 0
	var offset = 0
	var previous = 0u8
	while offset < units.size( )
		' 32 units at a time while they are ASCII without "\r", which leaves
		' nothing to check.  Not after a "\r", as the block may start with "\n"
		while previous <> 13u8 and offset + 32 <= units.size( )
			readonly var block = std.simd.UInt8x32( units, offset )
			if std.simd.any( ( block > std.simd.UInt8x32( 127u8 ) ) or ( block = std.simd.UInt8x32( 13u8 ) ) ) then
				break
			endif
			previous = block[31]
			offset += 32
		wend
		' One Char at a time through what stopped that, or the end
		readonly var stop = std.math.min( offset + 32, units.size( ) )
		while offset < stop
			readonly var unit = units[offset] as UInt8
			if unit < 128u8 then
				if previous = 13u8 and unit = 10u8 then
					state = 3
				endif
				previous = unit
				offset += 1
				continue
			endif
			var value as CodePoint
			var length = __utf8proc_iterate( units, offset, value )
			if length < 1 then
				return -1
			endif
			state = 3
			previous = unit
			offset += length
		wend
	wend
	return state
endfunction

' Whether bytes that are lent are valid UTF-8, without making a String of them
unsafe function __IsValidUtf8( readonly bytes as View( of Byte[] ) ) as Boolean
	' A view is only free of a copy as a read-only argument, which is why it is
	' not kept in a variable here or in what makes a String from bytes
	return __AreValidUnits( std.sys.view( Char8, bytes.__Data( ), bytes.size( ) ) )
endfunction

private unsafe function __AreValidUnits( readonly units as Char8[] ) as Boolean
	when std.target.has( "ssse3" ) or std.target.arch = "aarch64" then
		return __IsValidUtf8ByBlock( units )
	endwhen
	return __UnitsState( units ) >= 0
endfunction

' Whether the units are all ASCII, without "\r\n", so that each is a Char.  Units
' that are not valid UTF-8 are a precondition violation
function __CheckUnits( readonly units as Char8[] ) as Boolean
	var state = __UnitsState( units )
	if state < 0 then
		precondition_violation( "text is not valid UTF-8" )
	endif
	return state = 0
endfunction

' __UnitsState for units that are promised to be valid UTF-8, so that only
' whether they are ASCII without "\r\n" has to be found, which is 0 or 3
function __TrustedState( readonly units as Char8[] ) as Int64
	if __IsPlainAscii( units ) then
		return 0
	endif
	var offset = 0
	var previous = 0u8
	while offset < units.size( )
		while previous <> 13u8 and offset + 32 <= units.size( )
			readonly var block = std.simd.UInt8x32( units, offset )
			if std.simd.any( ( block > std.simd.UInt8x32( 127u8 ) ) or ( block = std.simd.UInt8x32( 13u8 ) ) ) then
				break
			endif
			previous = block[31]
			offset += 32
		wend
		readonly var stop = std.math.min( offset + 32, units.size( ) )
		while offset < stop
			readonly var unit = units[offset] as UInt8
			if unit >= 128u8 or ( previous = 13u8 and unit = 10u8 ) then
				return 3
			endif
			previous = unit
			offset += 1
		wend
	wend
	return 0
endfunction

' The Char that the units are
function __CharOf( readonly units as Char8[] ) as Char
	var value as CodePoint
	var offset = __UnitStep( units, 0, value )
	var result = Char( value )
	while offset < units.size( )
		offset = offset + __UnitStep( units, offset, value )
		result.__Append( value )
	wend
	return result
endfunction

function __CodePointsOf( readonly units as Char8[] ) as CodePoint[]
	var result as CodePoint[]
	var offset = 0
	while offset < units.size( )
		var value as CodePoint
		offset = offset + __UnitStep( units, offset, value )
		result.append( value )
	wend
	return result
endfunction

' Whether normalizing the units would leave them as they are
function __IsNormal( readonly units as Char8[] ) as Boolean
	return __CompareUnits( units, __utf8proc_NFC( units ) ) = 0
endfunction

' Writes all of the units to a file, which is 1 for standard output, and for
' __WriteAllLine then a new line.  One write can take only some of them, such as
' to a pipe, so they write until it is all gone.  false when a write fails.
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

namespace std
	' Text, stored as valid UTF-8.  Its elements are Chars.
	'
	' The compiler makes the Strings of literals itself, as constants, and reads the
	' units of others, so it knows what store has.  Literals that are all ASCII are
	' in read-only memory, so no function that only reads a String can change
	' anything while its state is 0
	class String unsafe sendable
		' The most units that are in the object, and where its last byte is
		private const inline_units = 22
		private const last_byte = 23
		' The top byte of store.heap.room is its tag, and the rest is the room
		private const tag_shift = 56
		private const room_mask = 72057594037927936 as UInt64
		' The state is this many times itself in the last byte and in the tag
		private const state_scale = 64
		private var store as __TextStore
		' It is on the heap to keep Strings small, and only made for text that is not
		' ASCII, once its Chars are asked for
		private cache var places as __Boxed( of __CharPlaces )

		function String( )
		endfunction

		unsafe function String( readonly other as String )
			var room = other.store.words[2]
			if ( room >> tag_shift ) % 2 = 0 or room % room_mask = 0 then
				' In the object, or a literal's
				store.words = other.store.words
			else
				set_units( std.sys.view( Char8, other.store.heap.data( ), other.store.heap.count ), other.text_state( ) )
			endif
		endfunction

		unsafe function ~String( )
			var room = store.words[2]
			if ( room >> tag_shift ) % 2 <> 0 and room % room_mask <> 0 then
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

		unsafe function String( of T )( readonly value as T ) where T is Int128 or T is UInt128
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
		unsafe function String( readonly units as Char8[] )
			if __CheckUnits( units ) then
				set_units( units, 0 )
			else
				set_units( units, 3 )
			endif
		endfunction

		' The text of units that the caller promises are valid UTF-8, which a debug
		' build checks
		unsafe function String( readonly units as Char8[], readonly promise as std.optimization.PromiseValidData )
			if std.target.is_debug then
				set_units( units, if_ascii( __CheckUnits( units ) ) )
			else
				set_units( units, __TrustedState( units ) )
			endif
		endfunction

		' The same, of the bytes of UTF-8
		unsafe function String( readonly bytes as Byte[], readonly promise as std.optimization.PromiseValidData )
			if std.target.is_debug then
				set_units( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ), if_ascii( __CheckUnits( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ) ) ) )
			else
				set_units( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ), __TrustedState( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ) ) )
			endif
		endfunction

		' The text_state of text that __CheckUnits gave ascii for
		private function if_ascii( ascii as Boolean ) as Int64
			if ascii then
				return 0
			endif
			return 3
		endfunction

		' The text whose UTF-8 is the bytes.  Bytes that are not valid UTF-8 are a
		' precondition violation; std.try_decode_utf8 is for those that might not be
		unsafe function String( readonly bytes as Byte[] )
			if __CheckUnits( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ) ) then
				set_units( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ), 0 )
			else
				set_units( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ), 3 )
			endif
		endfunction

		' For a new String.  Whether the bytes are valid UTF-8, which it then has
		unsafe function __Decode( readonly bytes as Byte[] ) as Boolean
			var state = __UnitsState( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ) )
			if state < 0 then
				return false
			endif
			set_units( std.sys.view( Char8, std.sys.handle_of( bytes ), bytes.size( ) ), state )
			return true
		endfunction

		' Takes the text of bytes that are lent, such as a piece of what is being
		' read, which the caller has checked to be UTF-8
		unsafe function __SetValidView( readonly bytes as View( of Byte[] ) )
			set_units( std.sys.view( Char8, bytes.__Data( ), bytes.size( ) ), __TrustedState( std.sys.view( Char8, bytes.__Data( ), bytes.size( ) ) ) )
		endfunction

		unsafe function __SetValidNonAsciiView( readonly bytes as View( of Byte[] ) )
			set_units( std.sys.view( Char8, bytes.__Data( ), bytes.size( ) ), 3 )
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
			store.bytes[last_byte] = ( length * 2 ) as UInt8
		endfunction

		' For a new String, which gets no more room than it needs
		' Makes this new, empty String one of count units, and gives where to write
		' them, for text that needs no checking: they must all be ASCII, without
		' "\r\n".  Every one has to be written
		unsafe function __FillAscii( count as Int64 ) as Handle
			if count <= inline_units then
				store.bytes[last_byte] = ( count * 2 ) as UInt8
				return std.sys.handle_to( store.bytes )
			endif
			var data = __Malloc( count as UInt64 + 1 )
			if is_null( data ) then
				precondition_violation( "out of memory" )
			endif
			std.sys.store( std.sys.offset( data, count ), 0 as Char8 )
			store.heap.set_data( data )
			store.heap.count = count
			store.heap.room = count as UInt64 + ( 1u << tag_shift )
			return data
		endfunction

		' Makes this new, empty String one with room for capacity units of UTF-8,
		' and gives where to write them.  __Filled then says how many were written
		unsafe function __FillUtf8( capacity as Int64 ) as Handle
			if capacity <= inline_units then
				return std.sys.handle_to( store.bytes )
			endif
			var data = __Malloc( capacity as UInt64 + 1 )
			if is_null( data ) then
				precondition_violation( "out of memory" )
			endif
			' It is freed as it is, should writing it throw
			store.heap.set_data( data )
			store.heap.count = 0
			store.heap.room = capacity as UInt64 + ( 1u << tag_shift )
			return data
		endfunction

		' The first count units of what __FillUtf8 gave, which are valid UTF-8, are
		' the text
		unsafe function __Filled( count as Int64 )
			var on_heap = store.bytes[last_byte] % 2 <> 0
			var data = std.sys.handle_to( store.bytes )
			if on_heap then
				data = store.heap.data( )
			endif
			if std.target.is_debug then
				_ = __CheckUnits( std.sys.view( Char8, data, count ) )
			endif
			__FilledWithState( count, __TrustedState( std.sys.view( Char8, data, count ) ) )
		endfunction

		' Like __Filled, when the caller has already validated UTF-8 and computed
		' state (0 or 3)
		unsafe function __FilledWithState( count as Int64, state as Int64 )
			var on_heap = store.bytes[last_byte] % 2 <> 0
			if not on_heap then
				store.bytes[last_byte] = ( count * 2 + state * state_scale ) as UInt8
				return
			endif
			var data = store.heap.data( )
			if count <= inline_units then
				' A text this short is always in the object
				var none = 0 as UInt64
				store.words[0] = none
				store.words[1] = none
				store.words[2] = none
				copy_to_handle( std.sys.view( Char8, data, count ), std.sys.handle_to( store.bytes ) )
				store.bytes[last_byte] = ( count * 2 + state * state_scale ) as UInt8
				__Free( data )
				return
			endif
			std.sys.store( std.sys.offset( data, count ), 0 as Char8 )
			store.heap.count = count
			store.heap.room = count as UInt64 + ( ( 1 + state * state_scale ) as UInt64 << tag_shift )
		endfunction

		private unsafe function set_units( readonly units as Char8[], state as Int64 )
			var count = units.size( )
			if count <= inline_units then
				copy_to_handle( units, std.sys.handle_to( store.bytes ) )
				store.bytes[last_byte] = ( count * 2 + state * state_scale ) as UInt8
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
			store.heap.room = count as UInt64 + ( ( 1 + state * state_scale ) as UInt64 << tag_shift )
		endfunction

		' Whether the units of both are in the objects
		private unsafe function both_here( readonly other as String ) as Boolean
			return ( store.bytes[last_byte] | other.store.bytes[last_byte] ) % 2 = 0
		endfunction

		' The number of units, and where they are
		private unsafe function unit_count( ) as Int64
			var last = store.bytes[last_byte]
			if last % 2 = 0 then
				' The state is above the length
				return ( last as Int64 ) % state_scale / 2
			endif
			return store.heap.count
		endfunction

		private unsafe function first_unit( ) as Handle
			if store.bytes[last_byte] % 2 = 0 then
				return std.sys.handle_of( store.bytes )
			endif
			return store.heap.data( )
		endfunction

		private unsafe function text_state( ) as Int64
			return ( store.bytes[last_byte] as Int64 ) / state_scale
		endfunction

		' Sets the number of units, which are at first and there is room for, and what
		' is known of them
		private unsafe function set_length( first as Handle, count as Int64, state as Int64 )
			std.sys.store( std.sys.offset( first, count ), 0 as Char8 )
			if store.bytes[last_byte] % 2 = 0 then
				store.bytes[last_byte] = ( count * 2 + state * state_scale ) as UInt8
				return
			endif
			store.heap.count = count
			' Only written when it changes, as room is read next and would wait for it
			var last = ( 1 + state * state_scale ) as UInt8
			if store.bytes[last_byte] <> last then
				store.bytes[last_byte] = last
			endif
		endfunction

		' Where the units are, once they can be changed and there is room for count
		private unsafe function make_room( count as Int64 ) as Handle
			if store.bytes[last_byte] % 2 = 0 then
				if count <= inline_units then
					return std.sys.handle_to( store.bytes )
				endif
			elseif count <= ( store.heap.room % room_mask ) as Int64 then
				return store.heap.data( )
			endif
			return grow( count )
		endfunction

		private cold unsafe function grow( count as Int64 ) as Handle
			var last = store.bytes[last_byte]
			var old = first_unit( )
			var size = unit_count( )
			var room = 0
			if last % 2 <> 0 then
				room = ( store.heap.room % room_mask ) as Int64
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
			store.heap.room = larger as UInt64 + ( ( ( last as Int64 ) / state_scale * state_scale + 1 ) as UInt64 << tag_shift )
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
				if unit_count( ) <= inline_units then
					' Quicker than keeping it
					return __CountChars( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
				endif
				places.value = __FindChars( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
			endif
			return places.value.count
		endfunction

		unsafe function code_units( ) as Char8[]
			if store.bytes[last_byte] % 2 <> 0 and store.heap.room % room_mask = 0 then
				return __BorrowUnits( store.heap.data( ), store.heap.count )
			endif
			return std.sys.view( Char8, first_unit( ), unit_count( ) )
		endfunction

		' The bytes of its UTF-8
		unsafe operator as Byte[]
			return std.sys.view( Byte, first_unit( ), unit_count( ) )
		endoperator

		' std.numeric.from_chars for a String, where start and the count are in Chars
		unsafe function __FromChars( value mutable, start as Int64, base as Int64 = 10 ) as std.numeric.ParseResult
			pre( start >= 0 and start <= size( ), "start {} out of range for size {}", start, size( ) )
			if text_state( ) = 0 then
				return std.numeric.__FromUnits( std.sys.view( Char8, first_unit( ), unit_count( ) ), value, start, base )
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
			return std.numeric.__FromUnits( number, value, 0, base )
		endfunction

		' The same for a class with a from_chars of its own.  Of text that is not all
		' ASCII, it is given the units from start up to the first Char that is more
		' than one
		unsafe function __FromCharsHook( value mutable, start as Int64, readonly ...args ) as std.numeric.ParseResult
			pre( start >= 0 and start <= size( ), "start {} out of range for size {}", start, size( ) )
			if text_state( ) = 0 then
				return value.from_chars( std.sys.view( Char8, first_unit( ), unit_count( ) ), start, ...args )
			endif
			var number as Char8[]
			for n = start to size( )
				readonly var unit = self[n].code_units( )
				if unit.size( ) <> 1 then
					break
				endif
				number.append( unit[0] )
			next
			return value.from_chars( number, 0, ...args )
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
			return work( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endfunction

		' The same, with a View of the bytes, which std.Source uses
		unsafe function __ReadView( of F )( work as F )
			return work( std.sys.readonly_view( Byte, first_unit( ), unit_count( ) ) )
		endfunction

		unsafe function code_points( ) as CodePoint[]
			return __CodePointsOf( std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endfunction

		unsafe function append( readonly other as String )
			var count = other.unit_count( )
			if store.bytes[last_byte] = 1 and ( other.store.bytes[last_byte] as Int64 ) < state_scale then
				' Both are ASCII, and this one is on the heap.  With room for it, only
				' the units and count are written
				var size = store.heap.count
				var room = ( store.heap.room % room_mask ) as Int64
				var data = std.sys.offset( store.heap.data( ), size )
				if other.store.bytes[last_byte] % 2 = 0 then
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

		' Adds bytes that the caller knows are UTF-8, without copying or checking
		' them first, which std.Sink uses.  A debug build checks them
		unsafe function __AppendUtf8( readonly bytes as View( of Byte[] ) )
			var count = bytes.size( )
			if count > 0 then
				var state = 0 as Int64
				if std.target.is_debug then
					state = if_ascii( __CheckUnits( std.sys.view( Char8, bytes.__Data( ), count ) ) )
				else
					state = __TrustedState( std.sys.view( Char8, bytes.__Data( ), count ) )
				endif
				append_units( bytes.__Data( ), count, state )
			endif
		endfunction

		unsafe function append( value as Char )
			var unit = value.__AsciiUnit( )
			' "\r\n" is one Char
			if unit >= 0 and unit <> 10 and ( store.bytes[last_byte] as Int64 ) < state_scale then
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
			if store.bytes[last_byte] % 2 = 0 then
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
			var last = ( store.bytes[last_byte] as Int64 ) % state_scale + known * state_scale
			std.sys.store( std.sys.offset( std.sys.handle_of( store.bytes ), last_byte ), last as UInt8 )
		endfunction

		' Writes the text and a new line to a file, without copying it.  Gives false
		' when it fails
		unsafe function __WriteLine( file as Int32 ) as Boolean
			return __WriteAllLine( file, std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endfunction

		' Writes the units, with no new line, as __WriteLine does
		unsafe function __Write( file as Int32 ) as Boolean
			return __WriteAll( file, std.sys.view( Char8, first_unit( ), unit_count( ) ) )
		endfunction

		' Writes the units to a C FILE *.  Gives false when it fails
		unsafe function __WriteTo( file as Handle ) as Boolean
			var count = unit_count( ) as UInt64
			return count = 0 or __FWriteUnits( std.sys.view( Char8, first_unit( ), unit_count( ) ), 1, count, file ) = count
		endfunction

		' Whether they are equal, which is quicker to find than their order
		unsafe function __Same( readonly other as String ) as Boolean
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
				return unit_count( ) = count and std.optimization.inline( __SameUnits( first_unit( ), units, count ) )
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

		unsafe function __Compare( readonly other as String ) as Int32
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
endnamespace

alias String = std.String

operator +( readonly lhs as String, readonly rhs as String ) precedence 4 as String
	var result = lhs
	result.append( rhs )
	return result
endoperator

operator +( readonly lhs as String, rhs as Char ) precedence 4 as String
	var result = lhs
	result.append( rhs )
	return result
endoperator

operator <=>( readonly lhs as String, readonly rhs as String ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator =( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator

operator <( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <=( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator >( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >=( readonly lhs as String, readonly rhs as String ) precedence 10 as Boolean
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

declare function __CStrLen lib "c" alias "strlen" ( text as Handle ) as UInt64

unsafe function __IsNullHandle( h as Handle ) as Boolean
	return std.is_null( h )
endfunction

namespace std
	' A read-only, non-escaping view of a NUL-terminated sequence of bytes.
	' May be null (is_null() is true, size() is 0); when non-null, data[size()] is 0
	' and there are no interior 0 bytes.
	class CStringView
		private var __target as Handle
		private var __count = 0 as Int64

		function CStringView( )
		endfunction

		unsafe function CStringView( ptr as Handle )
			__target = ptr
			if __IsNullHandle( ptr ) then
				__count = 0
			else
				__count = __CStrLen( ptr ) as Int64
			endif
		endfunction

		unsafe function __Data( ) as Handle
			return __target
		endfunction

		unsafe function is_null( ) as Boolean
			return __IsNullHandle( __target )
		endfunction

		function size( ) as Int64
			return __count
		endfunction

		function is_empty( ) as Boolean
			return __count = 0
		endfunction

		operator []( index as Int64 ) as Byte
			pre( index >= 0 and index < __count, "CStringView index out of range" )
			return __ViewAt( self, index )
		endoperator

		function front( ) as Byte
			pre( __count > 0, "CStringView is empty" )
			return self[0]
		endfunction

		function back( ) as Byte
			pre( __count > 0, "CStringView is empty" )
			return self[__count - 1]
		endfunction

		unsafe function remove_prefix( n as Int64 )
			pre( n >= 0, "CStringView remove_prefix count is negative" )
			if is_null( ) then
				return
			endif
			var skip = std.math.min( n, __count )
			__target = std.sys.offset( __target, skip )
			__count = __count - skip
		endfunction

		unsafe function pop_front( ) as Byte
			pre( __count > 0, "CStringView is empty" )
			var b = self[0]
			__target = std.sys.offset( __target, 1 )
			__count = __count - 1
			return b
		endfunction

		unsafe function as_bytes( ) as Byte[]
			var result as Byte[]
			if __count > 0 then
				copy_from_handle( __target, __count, result )
			endif
			return result
		endfunction

		unsafe function try_to_string( ) as Optional( of String )
			return std.try_decode_utf8( as_bytes( ) )
		endfunction

		unsafe function to_string_lossy( ) as String
			if __count = 0 then
				return ""
			endif
			var units = Char8[__count]
			copy_from_handle( __target, __count, units )
			return __DecodeLossy( units )
		endfunction

		unsafe function __Same( readonly other as CStringView ) as Boolean
			if __count <> other.__count then
				return false
			endif
			if __count = 0 then
				return is_null( ) = other.is_null( )
			endif
			return __SameUnits( __target, other.__target, __count )
		endfunction

		unsafe function __Compare( readonly other as CStringView ) as Int32
			if is_null( ) and other.is_null( ) then
				return 0
			elseif is_null( ) then
				return -1
			elseif other.is_null( ) then
				return 1
			endif
			return __CompareAt( __target, __count, other.__target, other.__count )
		endfunction
	endclass
endnamespace

const __EmptyCStringBytes = { 0 as UInt8 } as UInt8[]

namespace std
	' An owned, non-null, NUL-terminated sequence of bytes with no interior 0 bytes.
	class CString
		private var bytes as Byte[]

		function CString( )
		endfunction

		unsafe function CString( readonly text as String )
			var count = text.__UnitCount( )
			if count > 0 then
				var src = text.__FirstUnit( )
				std.ensure( __CStrLen( src ) as Int64 = count, "CString cannot contain a 0 byte" )
				bytes.resize( count + 1 )
				for i = 0 to count
					bytes[i] = __UnitAt( src, i ) as Byte
				next
				bytes[count] = 0 as UInt8 as Byte
			endif
		endfunction

		function CString( readonly data as Byte[] )
			var count = data.size( )
			if count > 0 then
				for i = 0 to count
					std.ensure( data[i] as UInt8 <> 0 as UInt8, "CString cannot contain a 0 byte" )
				next
				bytes.resize( count + 1 )
				for i = 0 to count
					bytes[i] = data[i]
				next
				bytes[count] = 0 as UInt8 as Byte
			endif
		endfunction

		unsafe function CString( readonly v as CStringView )
			pre( not v.is_null( ), "CString cannot be constructed from a null CStringView" )
			var count = v.size( )
			if count > 0 then
				bytes.resize( count + 1 )
				var src = v.__Data( )
				for i = 0 to count
					bytes[i] = __UnitAt( src, i ) as Byte
				next
				bytes[count] = 0 as UInt8 as Byte
			endif
		endfunction

		unsafe function __Data( ) as Handle
			if bytes.size( ) = 0 then
				return std.sys.handle_of( __EmptyCStringBytes )
			endif
			return std.sys.handle_of( bytes )
		endfunction

		function size( ) as Int64
			if bytes.size( ) > 0 then
				return bytes.size( ) - 1
			endif
			return 0
		endfunction

		function is_empty( ) as Boolean
			return bytes.size( ) <= 1
		endfunction

		operator []( index as Int64 ) as Byte
			pre( index >= 0 and index < size( ), "CString index out of range" )
			return bytes[index]
		endoperator

		function front( ) as Byte
			pre( size( ) > 0, "CString is empty" )
			return bytes[0]
		endfunction

		function back( ) as Byte
			pre( size( ) > 0, "CString is empty" )
			return bytes[size( ) - 1]
		endfunction

		function as_bytes( ) as Byte[]
			var count = size( )
			var result = Byte[count]
			for i = 0 to count
				result[i] = bytes[i]
			next
			return result
		endfunction

		function try_to_string( ) as Optional( of String )
			return std.try_decode_utf8( as_bytes( ) )
		endfunction

		unsafe function to_string_lossy( ) as String
			var count = size( )
			if count = 0 then
				return ""
			endif
			var units = Char8[count]
			copy_from_handle( std.sys.handle_of( bytes ), count, units )
			return __DecodeLossy( units )
		endfunction

		unsafe function __Same( readonly other as CString ) as Boolean
			var n = size( )
			if n <> other.size( ) then
				return false
			endif
			if n = 0 then
				return true
			endif
			return __SameUnits( std.sys.handle_of( bytes ), std.sys.handle_of( other.bytes ), n )
		endfunction

		unsafe function __Compare( readonly other as CString ) as Int32
			return __CompareAt( __Data( ), size( ), other.__Data( ), other.size( ) )
		endfunction
	endclass
endnamespace

operator <=>( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator =( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator

operator <( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <=( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator >( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >=( readonly lhs as std.CStringView, readonly rhs as std.CStringView ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator

operator <=>( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 9 as Int32
	return lhs.__Compare( rhs )
endoperator

operator =( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return lhs.__Same( rhs )
endoperator

operator <>( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return not lhs.__Same( rhs )
endoperator

operator <( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) < 0
endoperator

operator <=( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) <= 0
endoperator

operator >( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) > 0
endoperator

operator >=( readonly lhs as std.CString, readonly rhs as std.CString ) precedence 10 as Boolean
	return lhs.__Compare( rhs ) >= 0
endoperator
