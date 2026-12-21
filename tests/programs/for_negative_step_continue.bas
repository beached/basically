' EXPECT: exit 26
' Visits 10, 8, 6, 4, 2, 0, skipping 4.  TO is exclusive, so -1 is not visited
FUNCTION Main( args AS String[] ) AS Int32
	VAR total = Int32( 0 )
	FOR i = Int32( 10 ) TO -1 STEP -2
		IF i = 4 THEN
			CONTINUE
		ENDIF
		total = total + i
	NEXT
	RETURN total
ENDFUNCTION
