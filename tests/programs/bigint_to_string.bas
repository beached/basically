' EXPECT: exit 0
' OUTPUT: powers of ten: 1400
' OUTPUT: round trips: 438
' OUTPUT: large: 24
' OUTPUT: toom: 4
' OUTPUT: to_chars: 6
' OUTPUT: parsed: 4
' OUTPUT: short: 36

import std.bigint

function Check( value as std.BigInt, expected as String )
	readonly var text = value as String
	if text <> expected then
		precondition_violation( std.format( "expected {} but got {}", expected, text ) )
	endif
	' The String knows that it is all ASCII
	if text.size( ) <> expected.size( ) then
		precondition_violation( "wrong size" )
	endif
endfunction

' 10 ** k - 1, 10 ** k and -( 10 ** k + 1 ) have the longest runs of 9 and 0, and
' are on both sides of every number of digits.  They reach past 64 limbs, so
' every way of printing is used
function PowersOfTen( )
	var power = std.BigInt( 1 )
	var nines = ""
	var zeros = ""
	var checked = 0
	for k = 1 to 1401
		power *= 10
		nines += "9"
		Check( power - 1, nines )
		Check( power, "1" + zeros + "0" )
		Check( -( power + 1 ), "-1" + zeros + "1" )
		zeros += "0"
		checked += 1
	next
	std.io.println( "powers of ten: {}", checked )
endfunction

function RoundTrip( value as std.BigInt, checked as Int64 mutable )
	var parsed = std.BigInt( )
	readonly var text = value as String
	_ = std.numeric.from_chars( text, parsed )
	' No zeros in front, on their own or after a -
	var first = 0
	if value.is_negative( ) then
		first = 1
	endif
	readonly var units = text.code_units( )
	if parsed <> value or ( units.size( ) > first + 1 and units[first] = 48 as Char8 ) then
		precondition_violation( std.format( "did not come back from {}", text ) )
	endif
	checked += 1
endfunction

' All ones, a lone top bit, and mixed bits, at every number of limbs, with and
' without the top half of the top one
function RoundTrips( )
	var checked = 0
	var mixed = std.BigInt( 0 )
	for limbs = 1 to 74
		readonly var top = std.BigInt( 1 ) << ( limbs * 64 )
		mixed = ( mixed * 11400714819323198485u + limbs ) % top
		RoundTrip( top - 1, checked )
		RoundTrip( -( top >> 32 ) + 1, checked )
		RoundTrip( top >> 1, checked )
		RoundTrip( top >> 64, checked )
		RoundTrip( mixed, checked )
		RoundTrip( -mixed, checked )
	next
	std.io.println( "round trips: {}", checked )
endfunction

' Above 64 limbs the number is split at 64 limbs times a power of two, so these
' are on both sides of several splits.  A power of two times a small number has a
' lower part that is all zeros
function LargeAt( limbs as Int64, checked as Int64 mutable )
	readonly var top = std.BigInt( 1 ) << ( limbs * 64 )
	RoundTrip( top - 1, checked )
	RoundTrip( top >> 1, checked )
	RoundTrip( ( std.BigInt( 3 ) << ( limbs * 64 - 4 ) ) + 1, checked )
endfunction

function Large( )
	var checked = 0
	LargeAt( 65, checked )
	LargeAt( 127, checked )
	LargeAt( 128, checked )
	LargeAt( 129, checked )
	LargeAt( 257, checked )
	LargeAt( 512, checked )
	LargeAt( 513, checked )
	LargeAt( 1500, checked )
	std.io.println( "large: {}", checked )
endfunction

' Large enough for Toom's method, and above 10 ** 80000 for the Toom square that
' makes the powers of two
function Toom( )
	var checked = 0
	var nines = ""
	while nines.code_units( ).size( ) < 90000
		nines += "9999999999"
	wend
	readonly var zeros = std.BigInt( 10 ).pow( 90000 )
	Check( zeros - 1, nines )
	Check( 1 - zeros, "-" + nines )
	checked += 2
	' The square of 99..9 is 99..9800..01, through a multiply of equal halves
	readonly var half = std.BigInt( 10 ).pow( 45000 ) - 1
	readonly var text = ( half * half ) as String
	readonly var units = text.code_units( )
	if units.size( ) <> 90000 or units[0] <> 57 as Char8 or units[44999] <> 56 as Char8 or units[45000] <> 48 as Char8 or units[89999] <> 49 as Char8 then
		precondition_violation( "square" )
	endif
	checked += 1
	Check( std.BigInt( 10 ).pow( 60000 ) - 1, Nines( 60000 ) )
	checked += 1
	std.io.println( "toom: {}", checked )
endfunction

function Nines( count as Int64 ) as String
	var units = Char8[count]
	for i = 0 to count
		units[i] = 57 as Char8
	next
	return String( units )
endfunction

' Writing into a caller's array, from any place in it
function ToChars( )
	var checked = 0
	var chars = Char8[64]
	var bytes = Byte[64]
	readonly var negative = -( std.BigInt( 10 ).pow( 30 ) )

	var result = std.numeric.to_chars( chars, std.BigInt( 0 ), 63 )
	if result.count = 1 and chars[63] = 48 as Char8 then
		checked += 1
	endif
	' Exactly the room there is, and one short of it
	result = std.numeric.to_chars( chars, negative, 32 )
	if result.count = 32 and chars[32] = 45 as Char8 and chars[33] = 49 as Char8 and chars[63] = 48 as Char8 then
		checked += 1
	endif
	chars[33] = 120 as Char8
	result = std.numeric.to_chars( chars, negative, 33 )
	if result.count = 0 and chars[33] = 120 as Char8 then
		checked += 1
	endif
	result = std.numeric.to_chars( bytes, std.BigInt( 2 ).pow( 100 ), 1 )
	if result.count = 31 and bytes[1] as UInt8 = 49u8 and bytes[31] as UInt8 = 54u8 then
		checked += 1
	endif
	result = std.numeric.to_chars( chars.mutable_view( 2, 10 ), std.BigInt( 12345 ), 3 )
	if result.count = 5 and chars[5] = 49 as Char8 and chars[9] = 53 as Char8 then
		checked += 1
	endif
	result = std.numeric.to_chars( chars.mutable_view( 2, 10 ), std.BigInt( 12345 ), 6 )
	if result.count = 0 then
		checked += 1
	endif
	std.io.println( "to_chars: {}", checked )
endfunction

' Long enough to be read by splitting: all nines, zeros in the lower part, and
' zeros in front
function Parsed( )
	var checked = 0
	var value = std.BigInt( )
	readonly var power = std.BigInt( 10 ).pow( 60000 )

	_ = std.numeric.from_chars( Nines( 60000 ), value )
	if value = power - 1 then
		checked += 1
	endif
	var units = Char8[60001]
	for i = 0 to units.size( )
		units[i] = 48 as Char8
	next
	units[0] = 49 as Char8
	_ = std.numeric.from_chars( units, value )
	if value = power then
		checked += 1
	endif
	units[0] = 48 as Char8
	units[60000] = 55 as Char8
	_ = std.numeric.from_chars( units, value )
	if value = 7 then
		checked += 1
	endif
	units[60000] = 48 as Char8
	_ = std.numeric.from_chars( units, value )
	if value = 0 then
		checked += 1
	endif
	std.io.println( "parsed: {}", checked )
endfunction

' Up to two limbs are read and written on a path of their own, so numbers on each
' side of its limits are checked, against arithmetic
function Short( )
	var checked = 0
	readonly var one = std.BigInt( 1 )
	readonly var powers = { 0, 63, 64, 126, 127, 128 } as Int64[]
	for i = 0 to powers.size( )
		for offset = -1 to 2
			readonly var above = ( one << powers[i] ) + offset
			for sign = 0 to 2
				var value = above
				if sign = 1 then
					value = -above
				endif
				var units = Char8[45]
				readonly var written = std.numeric.to_chars( units, value )
				var back = std.BigInt( 7 )
				readonly var read = std.numeric.from_chars( units.view( 0, written.count ), back )
				if back = value and read.count = written.count and value as String = back as String then
					checked += 1
				endif
			next
		next
	next
	std.io.println( "short: {}", checked )
endfunction

function Main( )
	PowersOfTen( )
	RoundTrips( )
	Large( )
	Toom( )
	ToChars( )
	Parsed( )
	Short( )
endfunction
