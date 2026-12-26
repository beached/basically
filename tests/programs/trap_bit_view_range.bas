' EXPECT: trap
import std.bitset

function Main( ) as Int32
	var x = 0u
	var v = std.BitView( x, 60, 8 )
	std.io.println( "{}", v.size( ) )
	return 0
endfunction
