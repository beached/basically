' EXPECT: exit 0
' Constant CASE values: a jump table, with lists, ranges and DEFAULT
CONST Seven = Int32( 7 )

FUNCTION Classify( n AS Int32 ) AS Int32
	SWITCH n
	CASE 1, 2, 3
		RETURN 10
	CASE 4 TO 6
		RETURN 20
	CASE Seven, -1
		RETURN 30
	DEFAULT
		RETURN 40
	ENDSWITCH
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Classify( 2 ) <> 10 OR Classify( 5 ) <> 20 OR Classify( 7 ) <> 30 THEN
		RETURN 1
	ENDIF
	IF Classify( -1 ) <> 30 OR Classify( 100 ) <> 40 THEN
		RETURN 2
	ENDIF
	RETURN 0
ENDFUNCTION
