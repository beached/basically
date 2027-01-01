' EXPECT: error char8_view requires import std.char8_view

function Main( ) as Int32
	var s = "hello"
	var v = s.char8_view( )
	_ = v.size( )
	return 0
endfunction
