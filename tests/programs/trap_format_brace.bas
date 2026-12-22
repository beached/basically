' EXPECT: trap
' A } on its own is a precondition violation
function Main( args as String[] ) as Int32
	' A variable, so that it is checked when the program runs
	var format = "} {}"
	std.io.PrintLn( format, 1 )
	return 0
endfunction
