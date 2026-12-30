' EXPECT: exit 0
' OUTPUT: 0: 00
' OUTPUT: 1: 01
' OUTPUT: -1: ff
' OUTPUT: 127: 7f
' OUTPUT: 128: 8000
' OUTPUT: -128: 80
' OUTPUT: -129: 7fff
' OUTPUT: 255: ff00
' OUTPUT: -256: 00ff
' OUTPUT: 9223372036854775808: 000000000000008000
' OUTPUT: -9223372036854775808: 0000000000000080
' OUTPUT: -18446744073709551616: 0000000000000000ff
' OUTPUT: big endian 8000 -32768
' OUTPUT: empty 0
' OUTPUT: round trips 4000, 0 wrong

import std.bigint

function Show( value as std.BigInt )
	var text = ""
	foreach b in value.to_bytes_le( )
		text += std.format( "{:02x}", b as UInt8 )
	next
	std.io.println( "{}: {}", value, text )
endfunction

function RoundTrips( )
	var trips = 0
	var wrong = 0
	var state = 88172645463325252u
	' Read into one number, so that it grows, shrinks and changes sign
	var back = std.BigInt( 0 )
	for limbs = 0 to 100
		for kind = 0 to 20
			var value = std.BigInt( 0 )
			for i = 0 to limbs
				state ^= state << 13u
				state ^= state >> 7u
				state ^= state << 17u
				var limb = state
				if kind % 4 = 1 then
					limb = UInt64.Max
				endif
				if kind % 4 = 2 and i <> 0 then
					limb = 0u
				endif
				value = ( value << 64 ) + std.BigInt( limb )
			next
			value = value >> ( kind * 3 )
			if state % 2u = 0u then
				value = -value
			endif
			back.from_bytes_le( value.to_bytes_le( ) )
			if back <> value then
				wrong += 1
			endif
			back.from_bytes_be( value.to_bytes_be( ) )
			if back <> value then
				wrong += 1
			endif
			' The sign repeated above changes nothing
			var longer = value.to_bytes_le( )
			var above = ( 0 as UInt8 ) as Byte
			if value.is_negative( ) then
				above = ( 255 as UInt8 ) as Byte
			endif
			for i = 0 to 9
				longer.append( above )
			next
			back.from_bytes_le( longer )
			if back <> value then
				wrong += 1
			endif
			trips += 2
		next
	next
	std.io.println( "round trips {}, {} wrong", trips, wrong )
endfunction

function Main( )
	readonly var two_to_63 = std.BigInt( 1 ) << 63
	foreach n in {0, 1, -1, 127, 128, -128, -129, 255, -256} as Int64[]
		Show( std.BigInt( n ) )
	next
	Show( two_to_63 )
	Show( -two_to_63 )
	Show( -( two_to_63 << 1 ) )
	var value = std.BigInt( 5 )
	value.from_bytes_be( std.BigInt( -32768 ).to_bytes_be( ) )
	readonly var bytes = std.BigInt( -32768 ).to_bytes_be( )
	std.io.println( "big endian {:02x}{:02x} {}", bytes[0] as UInt8, bytes[1] as UInt8, value )
	value.from_bytes_le( Byte[0] )
	std.io.println( "empty {}", value )
	RoundTrips( )
endfunction
