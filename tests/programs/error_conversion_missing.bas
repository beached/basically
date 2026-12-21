' EXPECT: error There is no conversion from Point to Int64.  Declare OPERATOR AS Int64 in CLASS Point
CLASS Point
	VAR x = Int64( 0 )
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR p AS Point
	VAR n = p AS Int64
	RETURN 0
ENDFUNCTION
