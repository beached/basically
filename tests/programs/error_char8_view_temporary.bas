' EXPECT: error Cannot make a Char8View of a temporary value

import std.char8_view

function Main( ) as Int32
	var v = "hello".char8_view( )
	std.io.println( "{}", v )
	return 0
endfunction
