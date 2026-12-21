' EXPECT: exit 0
' Char8 is a UTF-8 code unit and CodePoint a Unicode scalar value.  They
' compare with their own type and convert with AS, but have no arithmetic
FUNCTION IsAsciiDigit( c AS Char8 ) AS Boolean
	RETURN c >= 48 AS Char8 AND c <= 57 AS Char8
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = 97 AS Char8
	VAR z AS Char8
	IF z <> 0 AS Char8 OR NOT ( z < a ) THEN
		RETURN 1
	ENDIF
	' Char8 compares unsigned: a continuation unit is above any ASCII one
	VAR continuation = 128 AS Char8
	IF continuation < a OR ( continuation AS UInt8 ) <> 128 THEN
		RETURN 2
	ENDIF
	IF NOT IsAsciiDigit( 55 AS Char8 ) OR IsAsciiDigit( a ) THEN
		RETURN 3
	ENDIF
	VAR units = Char8[3]( a )
	units[1] = ( ( a AS Int32 ) + 1 ) AS Char8
	IF units[1] <> 98 AS Char8 OR ( a <=> units[1] ) <> -1 THEN
		RETURN 4
	ENDIF
	VAR cp = &H1F600 AS CodePoint
	IF ( cp AS UInt32 ) <> &H1F600 OR cp <= &HFFFF AS CodePoint THEN
		RETURN 5
	ENDIF
	' Byte has the same bits as the other 8 bit types
	VAR b = continuation AS Byte
	IF ( b AS Int8 ) <> -128 OR ( b AS Char8 ) <> continuation THEN
		RETURN 6
	ENDIF
	RETURN 0
ENDFUNCTION
