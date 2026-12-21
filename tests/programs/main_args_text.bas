' EXPECT: exit 0
' The first of Main's arguments is the program's name
FUNCTION Main( args AS String[] ) AS Int32
	VAR first = args[0]
	IF first.Size( ) = 0 OR first <> args[0] THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDFUNCTION
