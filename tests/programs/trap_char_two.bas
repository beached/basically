' EXPECT: trap
' A Char is made from a string of exactly one
FUNCTION Main( args AS String[] ) AS Int32
	VAR c = Char( "ab" )
	RETURN 0
ENDFUNCTION
