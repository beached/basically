' EXPECT: exit 0
' <=> and cmp bind tighter than the comparisons, on either side
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Int32( 1 )
	VAR b = Int32( 2 )
	IF b cmp a <> 1 THEN
		RETURN 1
	ENDIF
	IF 1 <> b cmp a THEN
		RETURN 2
	ENDIF
	IF NOT a <=> b < 0 THEN
		RETURN 3
	ENDIF
	IF NOT 0 > a <=> b THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
