' EXPECT: trap
' A negative number of elements is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = -2
	VAR a = Int32[n]
	RETURN 0
ENDFUNCTION
