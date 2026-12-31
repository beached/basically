' EXPECT: error Cannot change number while view bytes is active
function Main( _ as String[] ) as Int32
	var number = 1
	var bytes = std.as_bytes( number )
	number = 2
	std.io.println( bytes.size( ) )
	return 0
endfunction
