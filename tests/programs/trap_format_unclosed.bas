' EXPECT: trap
' A { that does not end is a precondition violation
function Main( args as String[] ) as Int32
	' A variable, so that it is checked when the program runs
	var format = "open {"
	std.io.PrintLn( format, 1 )
	return 0
endfunction
