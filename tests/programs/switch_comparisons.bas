' EXPECT: exit 0
' CASE values that are not constants, floats, and a large range are compared
' in order
FUNCTION Pick( n AS Int64, limit AS Int64 ) AS Int32
	SWITCH n
	CASE limit
		RETURN 1
	CASE 0 TO 100000
		RETURN 2
	ENDSWITCH
	RETURN 3
ENDFUNCTION

FUNCTION Band( x AS Float64 ) AS Int32
	SWITCH x
	CASE 0.0 TO 0.5
		RETURN 1
	CASE 1.0
		RETURN 2
	DEFAULT
		RETURN 3
	ENDSWITCH
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Pick( 5, 5 ) <> 1 OR Pick( 6, 5 ) <> 2 OR Pick( -6, 5 ) <> 3 THEN
		RETURN 1
	ENDIF
	IF Band( 0.25 ) <> 1 OR Band( 1.0 ) <> 2 OR Band( 0.75 ) <> 3 THEN
		RETURN 2
	ENDIF
	VAR total = Int32( 0 )
	FOR i = Int32( 0 ) TO 4
		SWITCH i
		CASE 2
			CONTINUE
		DEFAULT
			total = total + i
		ENDSWITCH
	NEXT
	IF total <> 4 THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
