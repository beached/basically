' EXPECT: error Pre and Post require read-only expressions
class Counter
	var n = Int32( 0 )

	function bump( ) as Int32
		n = n + 1
		return n
	endfunction

	function check( ) as Int32
		Pre( bump( ) > 0 )
		return n
	endfunction
endclass

function Main( args as String[] ) as Int32
	var c = Counter( )
	return c.check( )
endfunction
