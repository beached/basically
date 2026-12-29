' EXPECT: trap
' MESSAGE: Invariant( count >= 0 ) failed in Counter: count is -1
' In a lambda too, self is checked before it is given to something
class Counter
	private var count = 0

	function foo( )
		count = -1
		var show = function( )
			peek( self )
		endfunction
		show( )
		count = 0
	endfunction

	function get( ) as Int64
		return count
	endfunction

	Invariant( count >= 0, "count is {}", count )
endclass

function peek( c as Counter )
	std.io.println( "{}", c.get( ) )
endfunction

function Main( ) as Int32
	var a = Counter( )
	a.foo( )
	return 0
endfunction
