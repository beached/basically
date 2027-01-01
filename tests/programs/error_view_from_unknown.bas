' EXPECT: error f has from q, which is not one of its parameters or members
import std.char8_view

function f( readonly s as String ) as std.Char8View from q
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
