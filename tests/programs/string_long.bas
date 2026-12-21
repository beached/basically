' EXPECT: exit 0
' Longer than the 64 Chars between the offsets a String keeps, in any order,
' and going through it with FOREACH
FUNCTION Main( args AS String[] ) AS Int32
	VAR letters = { "é", "b", "€", "e\u0301", "😀" }
	VAR s AS String
	FOR n = 0 TO 300
		s.Append( letters[n % 5] )
	NEXT
	IF s.Size( ) <> 300 THEN
		RETURN 1
	ENDIF
	' 7 and 300 have no common factor, so this visits every Char
	VAR at = 0
	FOR n = 0 TO 300
		IF s[at] <> Char( letters[at % 5] ) THEN
			RETURN 2
		ENDIF
		at = ( at + 7 ) % 300
	NEXT
	VAR count = 0
	FOREACH c IN s
		IF c <> Char( letters[count % 5] ) THEN
			RETURN 3
		ENDIF
		count = count + 1
	NEXT
	IF count <> 300 THEN
		RETURN 4
	ENDIF
	' FOREACH can change the Chars
	VAR t = "aé" + "a"
	FOREACH c IN t
		IF c = Char( "a" ) THEN
			c = Char( "€" )
		ENDIF
	NEXT
	IF t <> "€é€" THEN
		RETURN 5
	ENDIF
	RETURN 0
ENDFUNCTION
