' EXPECT: exit 0
' x AS Type calls x's OPERATOR AS Type, or else a constructor of Type that
' takes x.  A constructor with an untyped parameter is the fallback
CLASS Fahrenheit
	VAR degrees = 0.0
ENDCLASS

CLASS Text
	VAR kind = Int64( 0 )
	FUNCTION Text( n AS Int64 )
		kind = 1
	ENDFUNCTION
	FUNCTION Text( value )
		kind = 2
	ENDFUNCTION
ENDCLASS

CLASS Celsius
	PRIVATE VAR degrees = 0.0
	FUNCTION Celsius( d AS Float64 )
		degrees = d
	ENDFUNCTION
	OPERATOR AS Fahrenheit
		VAR f AS Fahrenheit
		f.degrees = degrees * 9.0 / 5.0 + 32.0
		RETURN f
	ENDOPERATOR
	OPERATOR AS Float64
		RETURN degrees
	ENDOPERATOR
	OPERATOR AS Text
		VAR t = Text( 0 )
		t.kind = 3
		RETURN t
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	' Float64 to Celsius is Celsius's constructor
	VAR c = 100.0 AS Celsius
	VAR f = c AS Fahrenheit
	IF f.degrees <> 212.0 OR c AS Float64 <> 100.0 THEN
		RETURN 1
	ENDIF
	' Conversions are made one at a time, as written
	IF ( 0.0 AS Celsius ) AS Fahrenheit IS Fahrenheit = FALSE THEN
		RETURN 2
	ENDIF
	' A value converts to its own type
	VAR same = c AS Celsius
	IF same AS Float64 <> 100.0 THEN
		RETURN 3
	ENDIF
	' The typed constructor before the untyped one, and OPERATOR AS before the
	' untyped constructor
	VAR n = 5
	IF ( n AS Text ).kind <> 1 OR ( TRUE AS Text ).kind <> 2 OR ( c AS Text ).kind <> 3 THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
