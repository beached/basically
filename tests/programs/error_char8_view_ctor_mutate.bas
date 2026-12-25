' EXPECT: error Cannot change s while view v is active

import std.char8_view

function Main( ) as Int32
	var s = "hello"
	scope
		var v = std.Char8View( s )
		s.append( "!" )
		std.io.println( "{}", v )
	endscope
	return 0
endfunction
