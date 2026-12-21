' EXPECT: exit 44
FUNCTION Add( a AS Int64, b AS Int64 ) AS Int64
	RETURN a + b
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int8( 4 )
	VAR b = Int32( 30 )
	VAR c = a + b
	RETURN Add( c, Int16( 10 ) ) AS Int32
ENDFUNCTION
