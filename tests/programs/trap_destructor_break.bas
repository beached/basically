' EXPECT: trap
' BREAK destroys the objects of the scopes it leaves
CLASS Guard
	VAR armed = FALSE
	FUNCTION Guard( a AS Boolean )
		armed = a
	ENDFUNCTION
	FUNCTION ~Guard( )
		IF armed THEN
			PreconditionViolation( )
		ENDIF
	ENDFUNCTION
	FUNCTION Disarm( )
		armed = FALSE
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	LOOP
		VAR g = Guard( TRUE )
		BREAK
	ENDLOOP
	RETURN 0
ENDFUNCTION
