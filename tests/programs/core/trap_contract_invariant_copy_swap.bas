' EXPECT: trap
' MESSAGE: invariant( count >= 0 ) failed in Counter: count is -1
' swap would move the broken value out of self
class Counter
	private var count = 0

	function foo( other as Counter mutable )
		count = -1
		std.swap( self, other )
		count = 0
	endfunction

	function get( ) as Int64
		return count
	endfunction

	invariant( count >= 0, "count is {}", count )
endclass

function Main( ) as Int32
	var a = Counter( )
	var b = Counter( )
	a.foo( b )
	std.io.println( "{}", b.get( ) )
	return 0
endfunction
