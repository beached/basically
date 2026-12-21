' EXPECT: error The literal does not fit in Int8
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = Int8( 300 )
	RETURN 0
ENDFUNCTION
