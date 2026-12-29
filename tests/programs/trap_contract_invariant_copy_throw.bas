' EXPECT: trap
' MESSAGE: Invariant( count >= 0 ) failed in Counter: count is -1
' The thrown copy is checked even though self is repaired
class Counter
	private var count = 0

	function foo( )
		count = -1
		try
			throw self
		finally
			count = 0
		endtry
	endfunction

	function get( ) as Int64
		return count
	endfunction

	Invariant( count >= 0, "count is {}", count )
endclass

function Main( ) as Int32
	var a = Counter( )
	try
		a.foo( )
	catch( e as Counter )
		std.io.println( "{}", e.get( ) )
	endtry
	return 0
endfunction
