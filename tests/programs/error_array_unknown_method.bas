' EXPECT: error Arrays have no method Length
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	RETURN a.Length( ) AS Int32
ENDFUNCTION
