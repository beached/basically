' EXPECT: error so it cannot use self, which is a variable
function twice( x as Int64 ) as Int64
	return x * 2
endfunction

class C
	var n = 21

	function show( )
		const d = twice( self.n )
		std.io.println( "{}", d )
	endfunction

endclass

function Main( ) as Int32
	var c as C
	c.show( )
	return 0
endfunction
