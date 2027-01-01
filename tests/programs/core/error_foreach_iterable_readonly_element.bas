' EXPECT: error readonly var x cannot be mutated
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

function Main( )
	var count = Count( )
	foreach readonly x in count
		x = 2
		std.io.println( "{}", x )
	next
endfunction
