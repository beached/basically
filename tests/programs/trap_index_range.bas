' EXPECT: trap
' An index past the last element is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	RETURN a[3] AS Int32
ENDFUNCTION
