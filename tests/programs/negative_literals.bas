' EXPECT: exit 0
' The minimum of a signed type can be written as a literal, and floats negate
FUNCTION Main( args AS String[] ) AS Int32
	VAR small = Int8( -128 )
	VAR big = -9223372036854775808
	VAR f = -2.5
	IF small <> -128 THEN
		RETURN 1
	ENDIF
	IF big >= 0 THEN
		RETURN 2
	ENDIF
	IF f * 2.0 <> -5.0 THEN
		RETURN 3
	ENDIF
	IF -small <> small THEN
		' Negation wraps, so the minimum negates to itself
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
