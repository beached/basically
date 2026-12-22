' EXPECT: trap
' A precision is for floats and text, not integers
function Main( args as String[] ) as Int32
	' A variable, so that it is checked when the program runs
	var format = "{:.2}"
	std.io.PrintLn( format, 5 )
	return 0
endfunction
