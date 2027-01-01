' EXPECT: error std.BitView cannot view a value of type Boolean
import std.bitset

function Main( ) as Int32
	var b = true
	var v = std.BitView( b )
	std.io.println( "{}", v.size( ) )
	return 0
endfunction
