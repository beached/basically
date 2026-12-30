' EXPECT: trap
' MESSAGE: Invariant( count >= 0 ) failed in Counter: count is -1
' The copy would keep the broken value after self is repaired
class Counter
	private var count = 0

	function foo( ) as Counter
		count = -1
		var result = self
		count = 0
		return result
	endfunction

	function get( ) as Int64
		return count
	endfunction

	Invariant( count >= 0, "count is {}", count )
endclass

function Main( ) as Int32
	var a = Counter( )
	var b = a.foo( )
	std.io.println( "{}", b.get( ) )
	return 0
endfunction
