' EXPECT: trap
import std.bitset

function Main( ) as Int32
	var bs = std.DynamicBitset( 8, false )
	std.io.println( "{}", bs[8] )
	return 0
endfunction
