' EXPECT: error so it must be a Int64, not a Int32
FUNCTION Bump( value AS Int64 MUTABLE )
	value = value + 1
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR n = Int32( 3 )
	Bump( n )
	RETURN 0
ENDFUNCTION
