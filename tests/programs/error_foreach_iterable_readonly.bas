' EXPECT: error readonly parameter count cannot be mutated
class Count
	var n = 0

	function has_more( ) as Boolean
		return n < 3
	endfunction

	function pull( ) as Int64
		n = n + 1
		return n
	endfunction
endclass

function walk( readonly count as Count )
	foreach x in count
		std.io.println( "{}", x )
	next
endfunction

function Main( )
	walk( Count( ) )
endfunction
