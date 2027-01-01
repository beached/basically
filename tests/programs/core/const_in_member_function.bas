' EXPECT: exit 0
' OUTPUT: 14 6 8
' A member function's CONSTs can use the class's CONSTs, other functions and its
' own parameters' types
function twice( x as Int64 ) as Int64
	return x * 2
endfunction

class C
	const base = 7
	var n = 21

	function show( )
		const a = twice( base )
		const b = twice( 3 )
		const size = std.refl.sizeof( std.refl.typeof( n ) )
		std.io.println( "{} {} {}", a, b, size )
	endfunction
endclass

function Main( ) as Int32
	var c as C
	c.show( )
	return 0
endfunction
