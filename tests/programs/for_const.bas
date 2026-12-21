' EXPECT: exit 5
' TO CONST evaluates the bound once, so changing limit in the loop does not
' change how many times it runs
FUNCTION Main( args AS String[] ) AS Int32
	VAR limit = Int32( 5 )
	VAR count = Int32( 0 )
	FOR i = Int32( 0 ) TO CONST limit
		limit = limit + 1
		count = count + 1
	NEXT
	RETURN count
ENDFUNCTION
