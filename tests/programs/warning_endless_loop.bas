' EXPECT: exit 7
' WARNING: In FUNCTION Spin: This return comes after a loop that never ends and can never run
' Loops that are left only by RETURN, or whose BREAK is behind a condition
' that is always false, never end.  WHILE with a condition that is not
' constant can end
FUNCTION Spin( n AS Int32 ) AS Int32
	VAR i = n
	LOOP
		i = i + 1
		IF i = 7 THEN
			RETURN i
		ENDIF
		IF FALSE THEN
			BREAK
		ENDIF
	ENDLOOP
	RETURN 0
ENDFUNCTION

FUNCTION Ends( n AS Int32 ) AS Int32
	VAR i = n
	WHILE i < 7
		i = i + 1
	WEND
	RETURN i
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Ends( 0 ) <> 7 THEN
		RETURN 1
	ENDIF
	RETURN Spin( 0 )
ENDFUNCTION
