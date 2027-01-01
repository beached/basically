' EXPECT: error f names s twice in from
import std.char8_view

function f( readonly s as String ) as std.Char8View from s, s
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
