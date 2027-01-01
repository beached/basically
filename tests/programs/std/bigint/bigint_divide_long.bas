' EXPECT: exit 0
' OUTPUT: checked 1312, 0 wrong

' Long and recursive division: that the quotient times the divisor and the
' remainder give the dividend, and the remainder is less than the divisor
import std.bigint

' A number of count limbs.  Some kinds make the estimates of long division too
' large, or what is left equal to the divisor
function Number( count as Int64, kind as Int64, state as UInt64 mutable ) as std.BigInt
	var result = std.BigInt( 0 )
	for i = 0 to count
		state ^= state << 13u
		state ^= state >> 7u
		state ^= state << 17u
		var limb = state
		if kind = 1 then
			limb = UInt64.Max
		elseif kind = 2 then
			limb = 0u
			if i = 0 or i = count - 1 then
				limb = 1u << 63u
			endif
		elseif kind = 3 and state % 3u <> 0u then
			limb = UInt64.Max * ( state % 2u )
		endif
		result = ( result << 64 ) + std.BigInt( limb )
	next
	return result
endfunction

function Main( )
	var wrong = 0
	var checked = 0
	var state = 88172645463325252u
	foreach divisor_size in {3, 4, 5, 31, 59, 60, 61, 64, 119, 120, 121, 200, 301} as Int64[]
		foreach more in {0, 1, 2, 59, 60, 61, 130, 301, 700, 1000} as Int64[]
			for kind = 0 to 4
				for other = 0 to 4
					if ( kind + other + more + divisor_size ) % 2 <> 0 and kind <> other then
						continue
					endif
					var b = Number( divisor_size, other, state )
					if b = std.BigInt( 0 ) then
						b = std.BigInt( 1 ) << ( 64 * divisor_size - 1 )
					endif
					var a = Number( divisor_size + more, kind, state )
					if checked % 3 = 1 then
						a = -a
					endif
					if checked % 5 = 2 then
						b = -b
					endif
					readonly var q = a / b
					readonly var r = a % b
					if q * b + r <> a or r.abs( ) >= b.abs( ) or ( r.is_negative( ) and not a.is_negative( ) ) or ( r.is_positive( ) and a.is_negative( ) ) then
						wrong += 1
					endif
					checked += 1
				next
			next
		next
	next
	std.io.println( "checked {}, {} wrong", checked, wrong )
endfunction
