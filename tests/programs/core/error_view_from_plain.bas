' EXPECT: error f cannot name s in from, as it is a plain parameter
import std.char8_view

function f( s as String ) as std.Char8View from s
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
