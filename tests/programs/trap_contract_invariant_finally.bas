' EXPECT: trap
' MESSAGE: bad counter -1
class Counter
	private var n = 0
	Invariant( n >= 0, "bad counter {}", n )

	function update( )
		try
			n = 1
			return
		finally
			n = -1
		endtry
	endfunction
endclass

function Main( ) as Int32
	var c = Counter( )
	c.update( )
	return 0
endfunction
