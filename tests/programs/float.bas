' EXPECT: exit 10
FUNCTION Main( args AS String[] ) AS Int32
	VAR f = 2.5 * 4.0
	VAR g = Float32( 1.5 )
	IF g < 2.0 AND f = 10.0 THEN
		RETURN f AS Int32
	ENDIF
	RETURN 0
ENDFUNCTION
