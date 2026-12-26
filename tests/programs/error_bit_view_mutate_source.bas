' EXPECT: error Cannot change bs while view v is active
import std.bitset

function Main( ) as Int32
	var bs = std.DynamicBitset( 16, false )
	var v = std.BitView( bs )
	bs.set( 0 )
	std.io.println( "{}", v.count( ) )
	return 0
endfunction
