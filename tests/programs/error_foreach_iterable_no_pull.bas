' EXPECT: error foreach over class Nothing needs function size( ) as Int64 and operator []( index as Int64 ), or has_more( ) and pull( ), or a customize std.Iterable block
class Nothing
	var n = 0

	function has_more( ) as Boolean
		return false
	endfunction
endclass

function Main( )
	foreach x in Nothing( )
		std.io.println( "{}", x )
	next
endfunction
