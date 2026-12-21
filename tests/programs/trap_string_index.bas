' EXPECT: trap
' A string of 3 units and 1 Char has no element 1
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = "€"
	VAR c = s[1]
	RETURN 0
ENDFUNCTION
