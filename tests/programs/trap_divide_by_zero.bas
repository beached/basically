' EXPECT: trap
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = Int32( 0 )
	RETURN 10 / x
ENDFUNCTION
