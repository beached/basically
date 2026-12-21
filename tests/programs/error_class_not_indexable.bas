' EXPECT: error CLASS Point has no OPERATOR [] taking 1 index
CLASS Point
	VAR x = Int64( 0 )
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR p AS Point
	RETURN p[0] AS Int32
ENDFUNCTION
