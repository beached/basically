' EXPECT: trap
' A FOREACH element acts like group[N], so using it after the group shrinks
' past it is out of range
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	FOREACH x IN a
		a.Clear( )
		x = 5
	NEXT
	RETURN 0
ENDFUNCTION
