' EXPECT: exit 0
' OUTPUT: products: 576
' OUTPUT: squares: 24
' OUTPUT: long: 14

' Multiplication changes method with the length of the numbers, and uses what
' the CPU has, so lengths on each side of where it changes are checked
import std.bigint

' 2 ** bits - 1, which is all ones, and so has the largest carries
function Ones( bits as Int64 ) as std.BigInt
	return ( std.BigInt( 1 ) << bits ) - 1
endfunction

' A number of count limbs with no pattern to them
function Mixed( count as Int64, seed as UInt64 ) as std.BigInt
	var result = std.BigInt( 0 )
	var state = seed
	for i = 0 to count
		state ^= state << 13u
		state ^= state >> 7u
		state ^= state << 17u
		result = ( result << 64 ) + std.BigInt( state | 1u )
	next
	return result
endfunction

' Long enough to be cut into three, on any CPU, with parts of each remainder by
' three, and with the value at -1 of either sign
function Long( )
	var checked = 0
	readonly var sizes = { 799, 800, 801, 802, 1203, 2500, 4000 } as Int64[]
	for i = 0 to sizes.size( )
		readonly var bits = sizes[i] * 64
		readonly var one = std.BigInt( 1 )
		if Ones( bits ) * Ones( bits - 64 ) = ( one << ( 2 * bits - 64 ) ) - ( one << bits ) - ( one << ( bits - 64 ) ) + 1 then
			checked += 1
		endif
		' Only the middle part has anything in it, so the value at -1 is negative
		' for the one and positive for the other
		readonly var x = Ones( bits / 3 ) << ( bits / 3 )
		readonly var y = x + Ones( bits / 3 )
		if ( x + y ) * ( x - y ) = x * x - y * y then
			checked += 1
		endif
	next
	std.io.println( "long: {}", checked )
endfunction

function Main( )
	readonly var sizes = { 1, 2, 11, 12, 13, 14, 15, 16, 31, 32, 63, 64, 65, 95, 96, 97, 128, 129, 255, 256, 257, 258, 300, 600 } as Int64[]

	var products = 0
	var squares = 0
	for i = 0 to sizes.size( )
		readonly var a = sizes[i] * 64
		for j = 0 to sizes.size( )
			readonly var b = sizes[j] * 64
			' ( 2 ** a - 1 ) * ( 2 ** b - 1 )
			readonly var one = std.BigInt( 1 )
			if Ones( a ) * Ones( b ) = ( one << ( a + b ) ) - ( one << a ) - ( one << b ) + 1 then
				products += 1
			endif
		next
		' ( x + 1 ) * ( x - 1 ) is a multiplication, and x * x a square
		readonly var x = Mixed( sizes[i], 88172645463325252u )
		if ( x + 1 ) * ( x - 1 ) = x * x - 1 then
			squares += 1
		endif
	next
	std.io.println( "products: {}", products )
	std.io.println( "squares: {}", squares )
	Long( )
endfunction
