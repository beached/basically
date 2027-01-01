' EXPECT: error out of range
import std.tuple

function Main( ) as Int32
	var t = std.Tuple( of Int64, String )( 1, "a" )
	std.io.println( t[2] )
	return 0
endfunction
