' EXPECT: error This constructor of Token is PRIVATE to CLASS Token
CLASS Token
	VAR id = Int64( 0 )
	PRIVATE FUNCTION Token( value AS Int64 )
		id = value
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR t = Token( 1 )
	RETURN 0
ENDFUNCTION
