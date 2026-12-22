' EXPECT: trap
' A } on its own is a precondition violation
function Main( args as String[] ) as Int32
	std.io.PrintLn( "} {}", 1 )
	return 0
endfunction
