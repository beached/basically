' EXPECT: error has to be a constant
import std.tuple

function Main( ) as Int32
	var t = std.Tuple( of Int64, String )( 1, "a" )
	var k = 0
	k += 1
	std.io.println( t[k] )
	return 0
endfunction
