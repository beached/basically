' EXPECT: error Cannot change s while view part is active

import std.char8_view

function Main( ) as Int32
	var s = "hello,world"
	scope
		var part as std.Char8View
		scope
			var v = s.char8_view( )
			part = v.pop_front_until( "," )
		endscope
		s.append( "!" )
		std.io.println( "{}", part )
	endscope
	return 0
endfunction
