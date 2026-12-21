' EXPECT: error Argument 1 of Bump is passed to the MUTABLE parameter value, so it must be a variable
FUNCTION Bump( value AS Int32 MUTABLE )
	value = value + 1
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	Bump( 3 )
	RETURN 0
ENDFUNCTION
