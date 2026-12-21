' EXPECT: trap
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = Int32( 300 )
	RETURN ( x AS Int8 ) AS Int32
ENDFUNCTION
