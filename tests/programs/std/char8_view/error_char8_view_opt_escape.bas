' EXPECT: error A View or a value that holds one cannot be returned from a function

import std.char8_view

function Bad( s as String ) as Optional( of std.Char8View )
	var v = s.char8_view( )
	return v.try_pop_front_until( "," )
endfunction

function Main( ) as Int32
	return 0
endfunction
