' EXPECT: error
import std.bitset

function Main( ) as Int32
	var x = 42u
	' Must fail: no .bit_view() method added to other types
	var v = x.bit_view( )
	std.io.println( "{}", v.size( ) )
	return 0
endfunction
