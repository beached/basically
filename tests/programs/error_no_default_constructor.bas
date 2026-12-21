' EXPECT: error VAR p needs a value, as CLASS Pair has no constructor that takes no arguments
CLASS Pair
	VAR a = Int32( 0 )
	FUNCTION Pair( value AS Int32 )
		a = value
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR p AS Pair
	RETURN 0
ENDFUNCTION
