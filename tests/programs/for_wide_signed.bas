' EXPECT: exit 0
' 100 - (-100) overflows an Int8, but the loop still runs from -100 to 99, and
' with a step of 50 visits -100, -50, 0 and 50
FUNCTION Main( args AS String[] ) AS Int32
	VAR count = Int32( 0 )
	FOR i = Int8( -100 ) TO 100
		count = count + 1
	NEXT
	IF count <> 200 THEN
		RETURN 1
	ENDIF
	VAR total = Int32( 0 )
	FOR i = Int8( -100 ) TO 100 STEP 50
		total = total + Int32( i )
	NEXT
	IF total <> -100 THEN
		RETURN 2
	ENDIF
	RETURN 0
ENDFUNCTION
