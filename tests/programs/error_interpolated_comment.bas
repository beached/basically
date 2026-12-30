' EXPECT: error A {...} in $"..." cannot have a comment
function Main( _ as String[] ) as Int32
	std.io.println( $"a {1 ' two}" )
	return 0
endfunction
