' EXPECT: exit 7
' The division would trap if AND evaluated its right operand
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = Int32( 0 )
	IF x <> 0 AND 10 / x > 1 THEN
		RETURN 1
	ENDIF
	IF x = 0 OR 10 / x > 1 THEN
		RETURN 7
	ENDIF
	RETURN 2
ENDFUNCTION
