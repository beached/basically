' EXPECT: trap Char8View index out of range

import std.char8_view

function Main( ) as Int32
	var s = "hi"
	scope
		var v = s.char8_view( )
		_ = v[2]
	endscope
	return 0
endfunction
