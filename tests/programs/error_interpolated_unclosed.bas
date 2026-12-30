' EXPECT: error must have its } on the same line
function Main( _ as String[] ) as Int32
	std.io.println( $"a {1
}" )
	return 0
endfunction
