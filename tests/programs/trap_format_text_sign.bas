' EXPECT: trap
' + is for numbers
function Main( args as String[] ) as Int32
	' A variable, so that it is checked when the program runs
	var format = "{:+}"
	std.io.PrintLn( format, "text" )
	return 0
endfunction
