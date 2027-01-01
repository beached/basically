' EXPECT: error The literal does not fit in Int8
function Main( _ as String[] ) as Int32
	std.io.println( "{}", 128i8 )
	return 0
endfunction
