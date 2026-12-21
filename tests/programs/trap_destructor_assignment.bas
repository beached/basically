' EXPECT: trap
' Assignment destroys the old value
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
	VAR g = Guard( TRUE )
	g = Guard( FALSE )
	RETURN 0
ENDFUNCTION
