' EXPECT: error ME can only be used in the functions of a CLASS
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = ME
	RETURN 0
ENDFUNCTION
