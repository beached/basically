' EXPECT: trap
' An index past the last argument is a precondition violation
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{0} {1}", 1 )
	return 0
endfunction
