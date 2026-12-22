' EXPECT: trap
' x, X, o and b are for integers
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{:x}", "text" )
	return 0
endfunction
