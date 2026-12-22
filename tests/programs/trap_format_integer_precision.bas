' EXPECT: trap
' A precision is for floats and text, not integers
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{:.2}", 5 )
	return 0
endfunction
