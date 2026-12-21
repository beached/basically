' EXPECT: error a CASE range's first value is larger than its last
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = Int32( 3 )
	SWITCH n
	CASE 5 TO 1
		RETURN 1
	ENDSWITCH
	RETURN 0
ENDFUNCTION
