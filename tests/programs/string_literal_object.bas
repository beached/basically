' EXPECT: exit 0
' OUTPUT: direct
' A literal is a constant, but still acts as a new String each time it is used
FUNCTION Ends( text AS String MUTABLE ) AS Int64
	RETURN text.Size( )
ENDFUNCTION

' Changes its own copy
FUNCTION Louder( text AS String ) AS String
	text.Append( "!" )
	RETURN text
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	FOR n = 0 TO 3
		' Changes a String that is then gone
		"abc".Append( "x" )
		( "abc" ).Append( "x" )
		IF "abc" <> "ab" + "c" OR "abc".Size( ) <> 3 OR "abc"[2] <> Char( "c" ) THEN
			RETURN 1
		ENDIF
		IF Louder( "abc" ) <> "abc!" OR Louder( "é" ) <> "é!" THEN
			RETURN 2
		ENDIF
		' Reading these fills in what they remember of their Chars
		IF "né€".Size( ) <> 3 OR "né€"[2] <> Char( "€" ) OR "\r\n".Size( ) <> 1 THEN
			RETURN 3
		ENDIF
	NEXT
	VAR count = 0
	FOREACH c IN "abé"
		count = count + 1
	NEXT
	FOREACH c IN "abc"
		c = Char( "z" )
		count = count + 1
	NEXT
	IF count <> 6 THEN
		RETURN 4
	ENDIF
	Print( "direct" )
	RETURN 0
ENDFUNCTION
