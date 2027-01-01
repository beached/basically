' EXPECT: error The object cannot hold a view of what it owns itself
import std.char8_view

class H
	var text as String
	var name as std.Char8View

	function keep( )
		name = std.Char8View( text )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as H
	h.keep( )
	return 0
endfunction
