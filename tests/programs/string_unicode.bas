' EXPECT: exit 0
' The elements of a String are graphemes, however they are written
FUNCTION Main( args AS String[] ) AS Int32
	VAR composed = "\u00E9"
	VAR combining = "e\u0301"
	IF composed.Size( ) <> 1 OR combining.Size( ) <> 1 THEN
		RETURN 1
	ENDIF
	IF composed.CodePoints( ).Size( ) <> 1 OR combining.CodePoints( ).Size( ) <> 2 OR combining.CodeUnits( ).Size( ) <> 3 THEN
		RETURN 2
	ENDIF
	' Canonically equivalent text is equal, also to ASCII: U+037E is ";"
	IF composed <> combining OR composed[0] <> combining[0] OR "\u037E" <> ";" OR composed = "e" THEN
		RETURN 3
	ENDIF
	' Written directly, in a mix of one to four units, flags and "\r\n"
	VAR s = "aé€😀🇨🇦🇺🇸\r\nz"
	IF s.Size( ) <> 8 OR s[1] <> Char( "é" ) OR s[4] <> Char( "🇨🇦" ) OR s[5] <> Char( "🇺🇸" ) OR s[6] <> Char( "\r\n" ) OR s[7] <> Char( "z" ) THEN
		RETURN 4
	ENDIF
	' Backwards, so not from the cursor
	IF s[3] <> Char( "😀" ) OR s[0] <> Char( "a" ) THEN
		RETURN 5
	ENDIF
	' Changing a string forgets what was known of its Chars
	s[4] = Char( "x" )
	IF s <> "aé€😀x🇺🇸\r\nz" OR s.Size( ) <> 8 THEN
		RETURN 6
	ENDIF
	s.Append( "\u0301" )
	IF s.Size( ) <> 8 OR s[7] <> Char( "z\u0301" ) THEN
		RETURN 7
	ENDIF
	' "\r" and "\n" become one Char when they meet
	VAR line = "a\r"
	line.Append( "\n" )
	VAR three = "a\rb"
	three[2] = Char( "\n" )
	IF line.Size( ) <> 2 OR three.Size( ) <> 2 THEN
		RETURN 8
	ENDIF
	' Ordered by code point
	IF NOT ( "z" < "é" ) OR NOT ( "\uFFFD" < "😀" ) THEN
		RETURN 9
	ENDIF
	' Conversions
	VAR c = Char( "é" )
	IF ( c AS String ) <> "é" OR ( "é" AS Char ) <> c OR ( CodePoint( "é" ) AS Int32 ) <> 233 OR "caf" + c <> "café" THEN
		RETURN 10
	ENDIF
	IF String( "é".CodeUnits( ) ) <> "é" THEN
		RETURN 11
	ENDIF
	RETURN 0
ENDFUNCTION
