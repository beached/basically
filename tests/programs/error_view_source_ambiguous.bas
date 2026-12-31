' EXPECT: error A View or a value that holds one cannot be returned from a function: f could view s or u; say which with FROM
import std.char8_view

function f( readonly s as String, readonly u as String ) as std.Char8View
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
