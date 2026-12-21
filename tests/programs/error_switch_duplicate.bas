' EXPECT: error A CASE value is listed more than once in a SWITCH: 3
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = Int32( 3 )
	SWITCH n
	CASE 1 TO 3
		RETURN 1
	CASE 3
		RETURN 2
	ENDSWITCH
	RETURN 0
ENDFUNCTION
