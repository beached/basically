' EXPECT: error A statement that changes an element of a variable cannot also pass that variable as MUTABLE
function Main( ) as Int32
	var values = Int64[2]
	values[0] = values.pop( )
	return 0
endfunction
