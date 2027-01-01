' EXPECT: error Cannot change text while view a is active
' ERROR: a views text:
' ERROR: var a = units( text )    ' units views s
' ERROR: a is in use until the end of its scope
' ERROR: error_borrow_path.bas:19
import std.char8_view

function units( readonly s as String ) as std.Char8View
	return std.Char8View( s )
endfunction

function Main( _ as String[] ) as Int32
	var text = "some text"
	var a = units( text )
	scope
		var b = std.Char8View( a, 1 )
		std.io.println( b.size( ) )
	endscope
	text = "new"
	std.io.println( a.size( ) )
	return 0
endfunction
