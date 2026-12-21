' EXPECT: error An index needs Int64 but has UInt32
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	VAR i = UInt32( 1 )
	RETURN a[i] AS Int32
ENDFUNCTION
