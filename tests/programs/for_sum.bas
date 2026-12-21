' EXPECT: exit 45
FUNCTION Main( args AS String[] ) AS Int32
	VAR total = Int32( 0 )
	FOR i = 0 TO 10
		total = total + i AS Int32
	NEXT
	RETURN total
ENDFUNCTION
