' EXPECT: exit 0
' OUTPUT: 100 7 false 128
' OUTPUT: false false true 1 1 1
' OUTPUT: -14 -2
' OUTPUT: checked 800, 0 wrong

' ilog2, the powers of two and div_rem
import std.bigint

function Main( )
	var wrong = 0
	var checked = 0
	for bits = 0 to 200
		readonly var power = std.BigInt( 1 ) << bits
		foreach x in {power - 1, power, power + 1, power * 3} as std.BigInt[]
			if x > std.BigInt( 0 ) then
				readonly var log = x.ilog2( )
				if ( std.BigInt( 1 ) << log ) > x or ( std.BigInt( 1 ) << ( log + 1 ) ) <= x then
					wrong += 1
				endif
				readonly var next_one = x.next_power_of_two( )
				if not next_one.is_power_of_two( ) or next_one < x or ( next_one >> 1 ) >= x then
					wrong += 1
				endif
				if x.is_power_of_two( ) <> ( x = next_one ) then
					wrong += 1
				endif
			endif
			foreach d in {std.BigInt( 7 ), std.BigInt( -1000003 ), ( std.BigInt( 1 ) << 70 ) + 5, -( std.BigInt( 1 ) << 190 ) - 1} as std.BigInt[]
				readonly var negated = if_negative( x, bits )
				readonly var both = negated.div_rem( d )
				if both.quotient <> negated / d or both.remainder <> negated % d then
					wrong += 1
				endif
			next
			checked += 1
		next
	next
	readonly var big = std.BigInt( 1 ) << 100
	std.io.println( "{} {} {} {}", big.ilog2( ), std.BigInt( 255 ).ilog2( ), std.BigInt( 0 ).try_ilog2( ).has_value( ), std.BigInt( 65 ).next_power_of_two( ) )
	std.io.println( "{} {} {} {} {} {}", std.BigInt( 0 ).is_power_of_two( ), std.BigInt( -8 ).is_power_of_two( ), big.is_power_of_two( ), std.BigInt( 0 ).next_power_of_two( ), std.BigInt( -100 ).next_power_of_two( ), std.BigInt( 1 ).next_power_of_two( ) )
	readonly var small = std.BigInt( -100 ).div_rem( 7 )
	std.io.println( "{} {}", small.quotient, small.remainder )
	std.io.println( "checked {}, {} wrong", checked, wrong )
endfunction

function if_negative( x as std.BigInt, bits as Int64 ) as std.BigInt
	if bits % 2 = 1 then
		return -x
	endif
	return x
endfunction
