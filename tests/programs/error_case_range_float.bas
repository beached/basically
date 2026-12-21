' EXPECT: error a CASE range's first value is larger than its last
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = 0.5
	SWITCH x
	CASE 1.0 TO 0.0
		RETURN 1
	ENDSWITCH
	RETURN 0
ENDFUNCTION
