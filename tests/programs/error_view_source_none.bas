' EXPECT: error A View or a value that holds one cannot be returned from a function: f has no parameter it can view
import std.char8_view

function f( s as String ) as std.Char8View
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
