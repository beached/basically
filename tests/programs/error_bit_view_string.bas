' EXPECT: error std.BitView cannot view a value of type std.String
import std.bitset

function Main( ) as Int32
	var s = "hello"
	var v = std.BitView( s )
	std.io.println( "{}", v.size( ) )
	return 0
endfunction
