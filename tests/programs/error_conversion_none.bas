' EXPECT: error There is no conversion from Boolean to Int64.  Write a FUNCTION for it
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = TRUE AS Int64
	RETURN 0
ENDFUNCTION
