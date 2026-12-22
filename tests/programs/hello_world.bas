' EXPECT: exit 0
' OUTPUT: Hello, World!
function Main( args as String[] ) as Int32
	std.io.println( "Hello, World!" )
	return 0
endfunction
