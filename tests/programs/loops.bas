' EXPECT: exit 30
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = Int32( 0 )
	WHILE n < 10
		n = n + 1
	WEND
	REPEAT
		n = n + 2
	UNTIL n >= 20
	LOOP
		n = n + 5
		IF n >= 30 THEN
			BREAK
		ENDIF
	ENDLOOP
	RETURN n
ENDFUNCTION
