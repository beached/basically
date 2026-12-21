' EXPECT: trap
' A negative index is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	VAR i = -1
	a[i] = 0
	RETURN 0
ENDFUNCTION
