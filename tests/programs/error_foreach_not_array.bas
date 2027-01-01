' EXPECT: error foreach needs an array, or a class with function size( ) as Int64 and operator []( index as Int64 ), not a Int64
function Main( args as String[] ) as Int32
	var n = 3
	foreach x in n
	next
	return 0
endfunction
