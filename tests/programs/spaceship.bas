' EXPECT: exit 0
' <=> gives -1, 0 or 1
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int32( 1 )
	VAR b = Int32( 2 )
	IF ( a <=> b ) <> -1 THEN
		RETURN 1
	ENDIF
	IF ( b <=> a ) <> 1 THEN
		RETURN 2
	ENDIF
	IF ( a <=> a ) <> 0 THEN
		RETURN 3
	ENDIF
	IF ( b cmp a ) <> 1 THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
