' EXPECT: exit 0
' Objects that are disarmed before they die, or moved, never trap: a returned local is moved, not destroyed, and every path destroys each object once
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

FUNCTION Make( ) AS Guard
	VAR g = Guard( TRUE )
	RETURN g
ENDFUNCTION

FUNCTION Early( n AS Int32 ) AS Int32
	VAR g = Guard( FALSE )
	FOR i = Int32( 0 ) TO 10
		VAR inner = Guard( FALSE )
		IF i = n THEN
			RETURN i
		ENDIF
		IF i = 2 THEN
			CONTINUE
		ENDIF
	NEXT
	RETURN -1
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR g = Make( )
	g.Disarm( )
	IF Early( 4 ) <> 4 OR Early( 20 ) <> -1 THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDFUNCTION
