' EXPECT: trap
' Removing past the end is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	a.Remove( 1, 3 )
	RETURN 0
ENDFUNCTION
