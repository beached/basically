' EXPECT: error Cannot make a std.BitView of a temporary value
import std.bitset

function Main( ) as Int32
	var v = std.BitView( 42u )
	std.io.println( "{}", v.size( ) )
	return 0
endfunction
