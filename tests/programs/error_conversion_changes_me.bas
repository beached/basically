' EXPECT: error CLASS Counter: OPERATOR AS Int64 cannot change ME
CLASS Counter
	VAR n = Int64( 0 )
	OPERATOR AS Int64
		n = n + 1
		RETURN n
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR c AS Counter
	RETURN ( c AS Int64 ) AS Int32
ENDFUNCTION
