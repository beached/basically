' EXPECT: exit 0
' OUTPUT: one
' OUTPUT: two
' OUTPUT: three
' OUTPUT: 
' OUTPUT: café 😀
' OUTPUT: x=y
function Main( args as String[] ) as Int32
	std.io.PrintLn( "one\ntwo" )
	var text = "thr"
	text.Append( "ee" )
	std.io.PrintLn( text )
	std.io.PrintLn( "" )
	std.io.PrintLn( "café 😀" )
	std.io.PrintLn( "x" + "=" + Char( "y" ) )
	return 0
endfunction
