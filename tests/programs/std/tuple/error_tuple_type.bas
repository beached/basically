' EXPECT: error needs Int64 but has std.String
import std.tuple

function Main( ) as Int32
	var t = std.Tuple( of Int64, String )( 1, "a" )
	t[0] = "b"
	return 0
endfunction
