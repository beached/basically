' EXPECT: trap
' A spec that is not one is a precondition violation
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{:z}", 5 )
	return 0
endfunction
