' EXPECT: trap
' MESSAGE: bad counter -1
class Counter
	private var n = 0
	Invariant( n >= 0, "bad counter {}", n )

	function update( )
		n = n - 1
		throw std.ErrorType( "update failed" )
	endfunction
endclass

function Main( ) as Int32
	var c = Counter( )
	try
		c.update( )
	catch
		std.io.println( "caught" )
	endtry
	return 0
endfunction
