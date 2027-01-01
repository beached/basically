' EXPECT: exit 0
' OUTPUT: 1 2 1
' A method can copy self whenever the Invariant holds, and a condition can copy it
class Counter
	private var count = 0

	function add( ) as Counter
		count = count + 1
		return self
	endfunction

	function get( ) as Int64
		return count
	endfunction

	invariant( count >= 0, "count is {}", count )
endclass

function Main( ) as Int32
	var a = Counter( )
	var b = a.add( )
	var c = a.add( )
	std.io.println( "{} {} {}", b.get( ), c.get( ), b.get( ) )
	return 0
endfunction
