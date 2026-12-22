' EXPECT: trap
' + is for numbers
function Main( args as String[] ) as Int32
	std.io.PrintLn( "{:+}", "text" )
	return 0
endfunction
