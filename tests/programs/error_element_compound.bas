' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as MUTABLE
function Grow( values mutable ) as Int64
	values.resize( 100 )
	return 5
endfunction

function Main( ) as Int32
	var values = Int64[1]
	values[0] += Grow( values )
	return 0
endfunction
