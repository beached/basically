' EXPECT: error Cannot make a Char8View of a temporary value

import std.char8_view

function Main( ) as Int32
	var v as std.Char8View
	v = "hello"
	_ = v.size( )
	return 0
endfunction
