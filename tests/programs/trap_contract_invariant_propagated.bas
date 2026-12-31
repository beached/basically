' EXPECT: trap
' MESSAGE: bad counter -1
class Counter
	private var n = 0
	Invariant( n >= 0, "bad counter {}", n )

	private function fail( )
		throw std.ErrorType( "update failed" )
	endfunction

	function update( )
		n = n - 1
		fail( )
		n = n + 1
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
