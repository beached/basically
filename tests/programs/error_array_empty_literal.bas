' EXPECT: error An empty array literal needs a type
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {}
	RETURN 0
ENDFUNCTION
