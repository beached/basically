' EXPECT: exit 0
' OUTPUT: one
' OUTPUT: two
' OUTPUT: three
' OUTPUT: 
' OUTPUT: café 😀
' OUTPUT: x=y
function Main( args as String[] ) as Int32
	std.io.Print( "one\ntwo" )
	var text = "thr"
	text.Append( "ee" )
	std.io.Print( text )
	std.io.Print( "" )
	std.io.Print( "café 😀" )
	std.io.Print( "x" + "=" + Char( "y" ) )
	return 0
endfunction
