' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as mutable
function Main( ) as Int32
	var values = Int64[2]
	values[0] = values.pop( )
	return 0
endfunction
