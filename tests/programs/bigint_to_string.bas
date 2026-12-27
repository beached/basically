' EXPECT: exit 0
' OUTPUT: powers of ten: 1400
' OUTPUT: round trips: 438
' OUTPUT: large: 24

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

function Main( )
	PowersOfTen( )
	RoundTrips( )
	Large( )
endfunction
