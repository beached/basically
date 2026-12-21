' EXPECT: exit 0
' FLAGS: --allow-reserved
' The prelude's utf8proc intrinsics, which only the prelude can use
FUNCTION Units( values AS Int32[] ) AS Char8[]
	VAR result AS Char8[]
	FOREACH v IN values
		result.Append( v AS Char8 )
	NEXT
	RETURN result
ENDFUNCTION

' The number of graphemes in units, which are valid UTF-8
FUNCTION Graphemes( units AS Char8[] ) AS Int64
	VAR count = 0
	VAR offset = 0
	VAR state = 0 AS Int32
	VAR previous AS CodePoint
	WHILE offset < units.Size( )
		VAR cp AS CodePoint
		offset = offset + __utf8proc_iterate( units, offset, cp )
		IF count = 0 OR __utf8proc_grapheme_break_stateful( previous, cp, state ) THEN
			count = count + 1
		ENDIF
		previous = cp
	WEND
	RETURN count
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	' "é" as one code point, U+00E9: C3 A9
	VAR composed = Units( { 195, 169 } )
	VAR cp AS CodePoint
	IF __utf8proc_iterate( composed, 0, cp ) <> 2 OR ( cp AS Int32 ) <> 233 THEN
		RETURN 1
	ENDIF
	' A continuation unit cannot start a code point, and leaves cp unchanged
	IF __utf8proc_iterate( composed, 1, cp ) >= 0 OR ( cp AS Int32 ) <> 233 THEN
		RETURN 2
	ENDIF
	' "é" as e followed by U+0301, a combining accent: 65 CC 81
	VAR decomposed = Units( { 101, 204, 129 } )
	IF Graphemes( decomposed ) <> 1 OR Graphemes( composed ) <> 1 THEN
		RETURN 3
	ENDIF
	' Normalizing composes it
	VAR normalized = __utf8proc_NFC( decomposed )
	IF normalized.Size( ) <> 2 OR normalized[0] <> composed[0] OR normalized[1] <> composed[1] THEN
		RETURN 4
	ENDIF
	IF __utf8proc_NFC( Char8[0] ).Size( ) <> 0 THEN
		RETURN 5
	ENDIF
	' A flag is two regional indicators, one grapheme; two flags are two
	VAR flags AS Char8[]
	FOREACH v IN { &H1F1E8, &H1F1E6, &H1F1FA, &H1F1F8 }
		__utf8proc_encode_char( v AS CodePoint, flags )
	NEXT
	IF flags.Size( ) <> 16 OR Graphemes( flags ) <> 2 THEN
		RETURN 6
	ENDIF
	' "\r\n" is one grapheme
	IF Graphemes( Units( { 13, 10, 97 } ) ) <> 2 THEN
		RETURN 7
	ENDIF
	RETURN 0
ENDFUNCTION
