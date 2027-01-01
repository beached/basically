' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as mutable
function Main( ) as Int32
	var values = Int64[1]
	var grow = function( )
		values.resize( 100 )
		return 5
	endfunction
	values[0] += grow( )
	return 0
endfunction
