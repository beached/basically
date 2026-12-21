' EXPECT: error Cannot combine Int32 + UInt32
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int32( 1 )
	VAR b = UInt32( 2 )
	RETURN a + b
ENDFUNCTION
