' EXPECT: exit 120
FUNCTION Factorial( n AS Int32 ) AS Int32
	IF n <= 1 THEN
		RETURN 1
	ENDIF
	RETURN n * Factorial( n - 1 )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	RETURN Factorial( 5 )
ENDFUNCTION
