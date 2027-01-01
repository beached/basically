' EXPECT: error View outer cannot refer to inner, which ends before it

import std.char8_view

function Main( ) as Int32
	var a = "hello,world"
	scope
		var outer = a.char8_view( )
		scope
			var inner = "foo,bar"
			var iv = inner.char8_view( )
			outer = iv.pop_front_until( "," )
		endscope
		std.io.println( "{}", outer )
	endscope
	return 0
endfunction
