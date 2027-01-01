' EXPECT: error so it cannot use get, which is a variable
function twice( x as Int64 ) as Int64
	return x * 2
endfunction

class C
	var n = 21

	function get( ) as Int64
		return n
	endfunction

	function show( )
		const d = twice( get( ) )
		std.io.println( "{}", d )
	endfunction

endclass

function Main( ) as Int32
	var c as C
	c.show( )
	return 0
endfunction
