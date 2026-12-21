' EXPECT: exit 0
' OUTPUT: from C: é
' Calling C functions, with each kind of parameter and result
DECLARE FUNCTION abs LIB "c" ( n AS Int32 ) AS Int32
DECLARE FUNCTION CLength LIB "c" ALIAS "strlen" ( text AS CString ) AS UInt64
DECLARE FUNCTION puts LIB "c" ( text AS CString ) AS Int32
DECLARE FUNCTION atof LIB "c" ( text AS CString ) AS Float64
DECLARE FUNCTION ToInt LIB "c" ALIAS "atoi" ( text AS CString ) AS Int32
DECLARE FUNCTION frexp LIB "m" ( value AS Float64, exponent AS Int32 MUTABLE ) AS Float64
' Results can be left out, and arrays are pointers to their first element
DECLARE FUNCTION FillUnits LIB "c" ALIAS "memset" ( units AS Char8[] MUTABLE, value AS Int32, count AS UInt64 )
DECLARE FUNCTION CompareBytes LIB "c" ALIAS "memcmp" ( a AS Byte[], b AS Byte[], count AS UInt64 ) AS Int32

UNSAFE FUNCTION Absolute( n AS Int32 ) AS Int32
	RETURN abs( n )
ENDFUNCTION

UNSAFE FUNCTION Check( ) AS Int32
	VAR text = "caf"
	text.Append( "é" )
	IF CLength( text ) <> 5 OR CLength( "" ) <> 0 OR text <> "café" THEN
		RETURN 2
	ENDIF
	IF atof( "2.5" ) <> 2.5 OR ToInt( "-42" ) <> -42 THEN
		RETURN 3
	ENDIF
	VAR exponent = 0 AS Int32
	IF frexp( 12.0, exponent ) <> 0.75 OR exponent <> 4 THEN
		RETURN 4
	ENDIF
	' The units of a literal are read-only, so C is given a copy to change
	VAR original = "abcd".CodeUnits( )
	VAR units = original
	FillUnits( units, 120, 3 )
	IF String( units ) <> "xxxd" OR String( original ) <> "abcd" THEN
		RETURN 5
	ENDIF
	VAR a = { 1 AS Int8 AS Byte, 2 AS Int8 AS Byte }
	VAR b = { 1 AS Int8 AS Byte, 3 AS Int8 AS Byte }
	IF CompareBytes( a, b, 1 ) <> 0 OR CompareBytes( a, b, 2 ) >= 0 THEN
		RETURN 6
	ENDIF
	puts( "from C: é" )
	RETURN 0
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Absolute( -7 ) <> 7 THEN
		RETURN 1
	ENDIF
	RETURN Check( )
ENDFUNCTION
