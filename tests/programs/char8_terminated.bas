' EXPECT: exit 0
' The unit after the last one of a Char8[] is always 0, and is not part of its
' size.  C's strlen looks for the 0, so it agrees with Size( )
DECLARE FUNCTION strlen LIB "c" ( units AS Char8[] ) AS UInt64
DECLARE FUNCTION TextLength LIB "c" ALIAS "strlen" ( text AS CString ) AS UInt64
DECLARE FUNCTION memset LIB "c" ( units AS Char8[] MUTABLE, value AS Int32, count AS UInt64 )

UNSAFE FUNCTION Good( units AS Char8[], size AS Int64 ) AS Boolean
	RETURN units.Size( ) = size AND strlen( units ) AS Int64 = size
ENDFUNCTION

UNSAFE FUNCTION GoodText( text AS String, size AS Int64 ) AS Boolean
	RETURN TextLength( text ) AS Int64 = size AND Good( text.CodeUnits( ), size )
ENDFUNCTION

UNSAFE FUNCTION Overwrite( units AS Char8[] MUTABLE )
	' One too many, over the 0
	memset( units, 120, ( units.Size( ) + 1 ) AS UInt64 )
ENDFUNCTION

' Every change, starting from units that are borrowed, or not
FUNCTION Changes( start AS Char8[] ) AS Boolean
	VAR x = 120 AS Char8
	VAR a = start
	VAR size = start.Size( )
	IF NOT Good( a, size ) THEN
		RETURN FALSE
	ENDIF
	VAR last = a.Pop( )
	IF last <> start[size - 1] OR NOT Good( a, size - 1 ) THEN
		RETURN FALSE
	ENDIF
	a = start
	a.Resize( 2 )
	IF NOT Good( a, 2 ) THEN
		RETURN FALSE
	ENDIF
	a = start
	a.Remove( 1, 2 )
	IF NOT Good( a, size - 2 ) THEN
		RETURN FALSE
	ENDIF
	a.Clear( )
	IF NOT Good( a, 0 ) THEN
		RETURN FALSE
	ENDIF
	' Across several growths of the storage
	FOR n = 1 TO 70
		a.Append( x )
		IF NOT Good( a, n ) THEN
			RETURN FALSE
		ENDIF
	NEXT
	a = start
	a.Insert( 1, x )
	a.AppendAll( a )
	IF NOT Good( a, 2 * size + 2 ) THEN
		RETURN FALSE
	ENDIF
	a.Reserve( 500 )
	IF NOT Good( a, 2 * size + 2 ) OR NOT Good( a.Slice( 1, 3 ), 3 ) OR NOT Good( a.Slice( 1, 0 ), 0 ) THEN
		RETURN FALSE
	ENDIF
	a = start
	Overwrite( a )
	RETURN Good( a, size ) AND a[0] = x
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR x = 120 AS Char8
	VAR owned = { x, 97 AS Char8, 98 AS Char8, 99 AS Char8 }
	IF NOT Changes( owned ) OR NOT Changes( "abcd".CodeUnits( ) ) THEN
		RETURN 1
	ENDIF
	VAR empty AS Char8[]
	IF NOT Good( empty, 0 ) OR NOT Good( Char8[5]( x ), 5 ) OR NOT Good( Char8[0], 0 ) THEN
		RETURN 2
	ENDIF
	' e and a combining accent are one Char and three units
	VAR s = "abc"
	s[1] = Char( "e\u0301" )
	IF NOT GoodText( s, 5 ) OR NOT GoodText( "", 0 ) OR NOT GoodText( "abc" + "d", 4 ) THEN
		RETURN 3
	ENDIF
	IF NOT GoodText( Char( "é" ) AS String, 2 ) OR NOT GoodText( args[0], args[0].CodeUnits( ).Size( ) ) THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
