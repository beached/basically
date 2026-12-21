' EXPECT: error Char8 has no arithmetic: Char8 + Char8.  Convert it with AS
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = 97 AS Char8
	VAR b = a + a
	RETURN 0
ENDFUNCTION
