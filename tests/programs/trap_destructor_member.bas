' EXPECT: trap
' Destroying an object destroys its members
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

CLASS Holder
	VAR g = Guard( TRUE )
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR h AS Holder
	RETURN 0
ENDFUNCTION
