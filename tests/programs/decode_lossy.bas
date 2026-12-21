' EXPECT: exit 0
' FLAGS: --allow-reserved
' How command line parameters are decoded: each byte that is not part of valid
' UTF-8 becomes U+FFFD
FUNCTION Decode( values AS Int32[] ) AS String
	VAR units AS Char8[]
	FOREACH v IN values
		units.Append( v AS Char8 )
	NEXT
	RETURN __DecodeLossy( units )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF __DecodeLossy( Char8[0] ) <> "" OR Decode( { 97, 195, 169 } ) <> "aé" THEN
		RETURN 1
	ENDIF
	IF Decode( { 97, 255, 98 } ) <> "a\uFFFDb" THEN
		RETURN 2
	ENDIF
	' "€" without its last unit, then a surrogate, which UTF-8 cannot hold
	IF Decode( { 226, 130 } ) <> "\uFFFD\uFFFD" OR Decode( { 237, 160, 128, 122 } ) <> "\uFFFD\uFFFD\uFFFDz" THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
