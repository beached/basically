' EXPECT: exit 0
' OUTPUT: one
' OUTPUT: two
' OUTPUT: three
' OUTPUT: 
' OUTPUT: café 😀
' OUTPUT: x=y
function Main( args as String[] ) as Int32
	Print( "one\ntwo" )
	var text = "thr"
	text.Append( "ee" )
	Print( text )
	Print( "" )
	Print( "café 😀" )
	Print( "x" + "=" + Char( "y" ) )
	return 0
endfunction
