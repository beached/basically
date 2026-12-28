' EXPECT: exit 0
' OUTPUT: -4 3 5
' OUTPUT: nan nan 0.0
' OUTPUT: 1 3
' OUTPUT: apple pear
' OUTPUT: 2 9
' OUTPUT: 3 3 20
class Box
	var size as Int64
endclass

operator <( readonly lhs as Box, readonly rhs as Box ) precedence 10 as Boolean
	return lhs.size < rhs.size
endoperator

function Main( _ as String[] ) as Int32
	std.io.dumpln( " ", std.math.min( 3, -4 ), std.math.max( 3, -4 ), std.math.min( 200 as UInt8, 5 as UInt8 ) )

	' NaN from either side, and -0.0 is less than 0.0
	readonly var bad = 0.0 / 0.0
	std.io.dumpln( " ", std.math.min( bad, 1.0 ), std.math.min( 1.0, bad ), std.math.max( -0.0, 0.0 ) )

	readonly var high = std.simd.Int32x4( 3 )
	readonly var low = std.simd.Int32x4( 1 )
	std.io.dumpln( " ", std.math.min( high, low )[0], std.math.max( high, low )[0] )
	std.io.dumpln( " ", std.math.min( "pear", "apple" ), std.math.max( "pear", "apple" ) )

	var small as Box
	var large as Box
	small.size = 2
	large.size = 9
	std.io.dumpln( " ", std.math.min( large, small ).size, std.math.max( small, large ).size )

	readonly var x = 7 as Int32
	const c = std.math.max( 10, 20 )
	std.io.dumpln( " ", std.math.min( x, 3 ), std.math.min( 3, x ), c )
	return 0
endfunction
