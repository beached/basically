' EXPECT: trap
' A temporary is destroyed at the end of its statement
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
	VAR armed = Guard( TRUE ).armed
	RETURN 0
ENDFUNCTION
