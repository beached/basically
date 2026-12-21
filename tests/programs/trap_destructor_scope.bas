' EXPECT: trap
' A destructor runs at the end of its block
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
	IF TRUE THEN
		VAR g = Guard( TRUE )
	ENDIF
	RETURN 0
ENDFUNCTION
