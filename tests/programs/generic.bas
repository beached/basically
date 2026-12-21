' EXPECT: exit 42
' Twice is generic: one copy is made for Int8 and one for Int64
FUNCTION Twice( value )
	RETURN value + value
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR small = Twice( Int8( 10 ) )
	VAR big = Twice( 11 )
	RETURN ( small + big ) AS Int32
ENDFUNCTION
