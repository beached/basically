' EXPECT: trap
' Destroying an array destroys its elements
CLASS Guard
	VAR armed = FALSE
	FUNCTION Arm( )
		armed = TRUE
	ENDFUNCTION
	FUNCTION ~Guard( )
		IF armed THEN
			PreconditionViolation( )
		ENDIF
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	IF TRUE THEN
		VAR guards = Guard[3]
		guards[1].Arm( )
	ENDIF
	RETURN 0
ENDFUNCTION
