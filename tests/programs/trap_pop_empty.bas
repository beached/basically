' EXPECT: trap
' Pop() on an empty array is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR a AS Int32[]
	RETURN a.Pop( )
ENDFUNCTION
