' EXPECT: trap
FUNCTION Main( args AS String[] ) AS Int32
	VAR increment = Int32( 0 )
	FOR i = Int32( 0 ) TO 10 STEP increment
	NEXT
	RETURN 0
ENDFUNCTION
