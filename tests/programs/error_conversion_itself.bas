' EXPECT: error CLASS Point: OPERATOR AS Point is not needed, as a value converts to its own type
CLASS Point
	VAR x = Int64( 0 )
	OPERATOR AS Point
		RETURN ME
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	RETURN 0
ENDFUNCTION
