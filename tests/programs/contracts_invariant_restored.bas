' EXPECT: exit 0
' OUTPUT: 1
' OUTPUT: 2
' A FINALLY can restore the Invariant, however the method is left
class Counter
	private var n = 0
	Invariant( n >= 0, "bad counter {}", n )

	function by_return( )
		try
			n = -1
			return
		finally
			n = 1
		endtry
	endfunction

	function by_error( )
		try
			n = -1
			throw std.ErrorType( "failed" )
		finally
			n = 2
		endtry
	endfunction

	function value( ) as Int64
		return n
	endfunction
endclass

function Main( )
	var c = Counter( )
	c.by_return( )
	std.io.println( c.value( ) )
	try
		c.by_error( )
	catch
		std.io.println( c.value( ) )
	endtry
endfunction
