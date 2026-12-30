' EXPECT: exit 0
' OUTPUT: checked 14400, 0 wrong
' OUTPUT: -1234567890123456789012 / -7 = 176366841446208112716, remainder 0
' OUTPUT: -100 % 7 = -2, 100 / -7 = -14
' OUTPUT: powers 0 wrong

' Division by an integer, against division by a BigInt of the same value
import std.bigint

function Check( value as std.BigInt, divisor, wrong as Int64 mutable, checked as Int64 mutable )
	readonly var wide = std.BigInt( divisor )
	if value / divisor <> value / wide or value % divisor <> value % wide then
		wrong += 1
	endif
	checked += 1
endfunction

' By each power of two, against shifting and multiplying back
function Powers( )
	var wrong = 0
	var value = std.BigInt( 1 )
	for i = 0 to 6
		value = value * std.BigInt( UInt64.Max - ( i as UInt64 ) ) + std.BigInt( 12345 )
	next
	for bits = 0 to 128
		readonly var divisor = UInt128( 1u ) << bits
		foreach x in {value, -value, std.BigInt( 5 ), std.BigInt( -5 )} as std.BigInt[]
			readonly var quotient = x / divisor
			readonly var rest = x % divisor
			if quotient * std.BigInt( divisor ) + rest <> x or rest.abs( ) >= std.BigInt( divisor ) then
				wrong += 1
			endif
			if ( rest.is_negative( ) and not x.is_negative( ) ) or ( rest.is_positive( ) and x.is_negative( ) ) then
				wrong += 1
			endif
		next
	next
	std.io.println( "powers {} wrong", wrong )
endfunction

function Main( )
	var wrong = 0
	var checked = 0
	var state = 88172645463325252u
	for limbs = 0 to 40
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
				value = ( value << 64 ) + std.BigInt( limb )
			next
			if kind % 2 = 1 then
				value = -value
			endif
			readonly var small = ( state % 1000u + 1u ) as Int32
			Check( value, small, wrong, checked )
			Check( value, -small, wrong, checked )
			Check( value, state | 1u, wrong, checked )
			Check( value, UInt64.Max, wrong, checked )
			Check( value, Int64.Min, wrong, checked )
			Check( value, Int8.Min, wrong, checked )
			Check( value, 1u, wrong, checked )
			Check( value, ( state % 255u + 1u ) as UInt8, wrong, checked )
			Check( value, -1, wrong, checked )
			' Two limbs, with the higher one small, large and all ones
			readonly var two = ( ( ( state % 5u + 1u ) as UInt128 ) << 64 ) | ( ( state >> 7u ) as UInt128 )
			Check( value, two, wrong, checked )
			Check( value, two << ( state % 60u ), wrong, checked )
			Check( value, UInt128.Max, wrong, checked )
			Check( value, ( UInt128( 1u ) << 64 ), wrong, checked )
			Check( value, Int128.Min, wrong, checked )
			Check( value, -( two as Int128 ), wrong, checked )
			' Powers of two, which are shifts and masks
			Check( value, 1u << ( state % 64u ), wrong, checked )
			Check( value, UInt128( 1u ) << ( state % 128u ), wrong, checked )
			Check( value, -( 1 << ( state % 31u ) as Int64 ), wrong, checked )
		next
	next
	std.io.println( "checked {}, {} wrong", checked, wrong )
	readonly var big = -( std.BigInt( 1234567890123456789 ) * 1000 + std.BigInt( 12 ) )
	std.io.println( "{} / -7 = {}, remainder {}", big, big / -7, big % -7 )
	std.io.println( "-100 % 7 = {}, 100 / -7 = {}", std.BigInt( -100 ) % 7, std.BigInt( 100 ) / -7 )
	Powers( )
endfunction
