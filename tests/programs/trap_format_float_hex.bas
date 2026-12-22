' EXPECT: trap
' A float has no hexadecimal
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{:x}", 1.5 )
	return 0
endfunction
