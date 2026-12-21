' EXPECT: exit 0
' Strings are values.  A literal's units are borrowed until they are changed
CLASS Person
	VAR name = "nobody"
	VAR nick AS String
ENDCLASS

FUNCTION Greeting( name AS String ) AS String
	RETURN "Hello, " + name + "!"
ENDFUNCTION

FUNCTION Shout( text AS String MUTABLE )
	text.Append( "!" )
ENDFUNCTION

' Changes its own copy
FUNCTION Longer( text AS String ) AS Int64
	text.Append( text )
	RETURN text.Size( )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR empty AS String
	IF empty.Size( ) <> 0 OR empty <> "" THEN
		RETURN 1
	ENDIF
	VAR a = "abc"
	VAR b = a
	b.Append( "def" )
	IF a <> "abc" OR b <> "abcdef" OR a.Size( ) <> 3 OR b.Size( ) <> 6 THEN
		RETURN 2
	ENDIF
	b[1] = Char( "X" )
	IF b <> "aXcdef" OR b[1] <> Char( "X" ) THEN
		RETURN 3
	ENDIF
	IF Greeting( "World" ) <> "Hello, World!" THEN
		RETURN 4
	ENDIF
	Shout( a )
	IF a <> "abc!" OR Longer( a ) <> 8 OR a.Size( ) <> 4 THEN
		RETURN 5
	ENDIF
	a.Append( a )
	IF a <> "abc!abc!" THEN
		RETURN 6
	ENDIF
	' The literal is unchanged each time it is evaluated
	FOR n = 0 TO 3
		VAR s = "abc"
		s[0] = Char( "z" )
		IF s <> "zbc" THEN
			RETURN 7
		ENDIF
	NEXT
	' Ordering
	IF NOT ( "abc" < "abd" ) OR "abc" > "abcd" OR ( "b" <=> "a" ) <> 1 OR "a" >= "b" OR NOT ( "a" <= "a" ) THEN
		RETURN 8
	ENDIF
	' In classes and arrays
	VAR p AS Person
	p.nick = p.name + "2"
	VAR names = { "x", p.name, p.nick }
	names.Append( "y" )
	VAR all = ""
	FOREACH name IN names
		name.Append( ";" )
		all.Append( name )
	NEXT
	IF all <> "x;nobody;nobody2;y;" OR names[0] <> "x;" OR p.name <> "nobody" THEN
		RETURN 9
	ENDIF
	RETURN 0
ENDFUNCTION
