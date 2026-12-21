' EXPECT: exit 0
' A MUTABLE parameter refers to the argument; other parameters are copies
FUNCTION Bump( value AS Int32 MUTABLE, by AS Int32 )
	value = value + by
	by = 0
ENDFUNCTION

FUNCTION Swap( a MUTABLE, b MUTABLE )
	VAR t = a
	a = b
	b = t
ENDFUNCTION

FUNCTION Twice( value AS Int32 MUTABLE )
	' Passing a MUTABLE parameter on refers to the original argument
	Bump( value, value )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR n = Int32( 1 )
	VAR by = Int32( 4 )
	Bump( n, by )
	IF n <> 5 OR by <> 4 THEN
		RETURN 1
	ENDIF
	Twice( n )
	IF n <> 10 THEN
		RETURN 2
	ENDIF
	VAR x = 1.5
	VAR y = 2.5
	Swap( x, y )
	IF x <> 2.5 OR y <> 1.5 THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
