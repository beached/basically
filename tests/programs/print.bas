' EXPECT: exit 0
' OUTPUT: one
' OUTPUT: two
' OUTPUT: three
' OUTPUT: 
' OUTPUT: café 😀
' OUTPUT: x=y
FUNCTION Main( args AS String[] ) AS Int32
	Print( "one\ntwo" )
	VAR text = "thr"
	text.Append( "ee" )
	Print( text )
	Print( "" )
	Print( "café 😀" )
	Print( "x" + "=" + Char( "y" ) )
	RETURN 0
ENDFUNCTION
