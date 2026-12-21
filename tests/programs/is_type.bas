' EXPECT: exit 0
' A condition that depends only on types discards the branch not taken without
' checking it.  Bits uses & and >>, which floats do not have, only for
' integers
FUNCTION Bits( value )
	IF value IS Float32 OR value IS Float64 THEN
		RETURN Int32( -1 )
	ELSEIF NOT value IS Int8 THEN
		VAR count = Int32( 0 )
		VAR rest = value
		WHILE rest <> 0
			count = count + ( rest & 1 ) AS Int32
			rest = rest >> 1
		WEND
		RETURN count
	ENDIF
	RETURN Int32( 8 )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Bits( UInt32( 7 ) ) <> 3 OR Bits( 2.5 ) <> -1 OR Bits( Int8( 1 ) ) <> 8 THEN
		RETURN 1
	ENDIF
	VAR x = Int32( 1 )
	IF x IS Int64 THEN
		RETURN 2
	ENDIF
	IF NOT x IS Int32 THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
