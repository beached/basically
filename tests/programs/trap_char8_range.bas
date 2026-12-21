' EXPECT: trap
' A Char8 holds 0 to 255
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = 256
	VAR c = n AS Char8
	RETURN 0
ENDFUNCTION
