' EXPECT: error function Box.hidden is private to class Box
' A lambda that is not written in a class cannot use what is private to it
class Box
	private function hidden( ) as Int64
		return 3
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var box = Box( )
	var get = function( )
		return box.hidden( )
	endfunction
	std.io.println( get( ) )
	return 0
endfunction
