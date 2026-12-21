' EXPECT: exit 0
' The escapes of string literals
FUNCTION Units( s AS String, expected AS Int32[] ) AS Boolean
	VAR units = s.CodeUnits( )
	IF units.Size( ) <> expected.Size( ) THEN
		RETURN FALSE
	ENDIF
	FOR n = 0 TO units.Size( )
		IF units[n] AS Int32 <> expected[n] THEN
			RETURN FALSE
		ENDIF
	NEXT
	RETURN TRUE
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF NOT Units( "\a\b\t\n\v\f\r", { 7, 8, 9, 10, 11, 12, 13 } ) THEN
		RETURN 1
	ENDIF
	IF NOT Units( "\\\"\'\?", { 92, 34, 39, 63 } ) THEN
		RETURN 2
	ENDIF
	IF NOT Units( "\0a\101\x41\xC3\xA9", { 0, 97, 65, 65, 195, 169 } ) THEN
		RETURN 3
	ENDIF
	IF NOT Units( "\u20AC\U0001F600", { 226, 130, 172, 240, 159, 152, 128 } ) THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
