' EXPECT: error Unknown suffix on a number
function Main( _ as String[] ) as Int32
	std.io.println( "{}", 5i7 )
	return 0
endfunction
