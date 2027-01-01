' EXPECT: error has no default value
class C
	var x as Int64

	function C( y as Int64 )
		x = y
	endfunction
endclass

variant M
	A as C
	B
endvariant

function Main( ) as Int32
	var m = M( )
	std.io.println( "{}", m is M.B )
	return 0
endfunction
