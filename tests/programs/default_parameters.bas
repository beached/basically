' EXPECT: exit 31
FUNCTION Scale( value AS Int32, factor AS Int32 = 2, offset AS Int32 = 1 ) AS Int32
	RETURN value * factor + offset
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	' 5 * 2 + 1, 5 * 3 + 1, 1 * 4 + 6
	RETURN Scale( 5 ) + Scale( 5, 3 ) + Scale( 1, 4, 6 ) - 6
ENDFUNCTION
