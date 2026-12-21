' EXPECT: error A Boolean only combines with another Boolean
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int32( 1 )
	IF ( a = 1 ) = a THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDFUNCTION
