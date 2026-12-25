' EXPECT: error A View or a value that holds one cannot be returned from a function

import std.char8_view

function Bad( s as String ) as std.Char8View
	return s.char8_view( )
endfunction

function Main( ) as Int32
	return 0
endfunction
