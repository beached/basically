' EXPECT: trap
' A format made when the program runs is checked then, and a mistake in it is a
' precondition violation
function Main( args as String[] ) as Int32
	var f = std.io.OpenWrite( "/dev/null" )
	var format = "{} "
	format.Append( "{}" )
	f.PrintLn( format, 1 )
	return 0
endfunction
