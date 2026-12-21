' EXPECT: trap
' FLAGS: --allow-reserved
' Normalizing units that are not valid UTF-8 is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR units = Char8[1]( 255 AS Char8 )
	VAR normalized = __utf8proc_NFC( units )
	RETURN 0
ENDFUNCTION
