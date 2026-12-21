' EXPECT: exit 0
' IS mixed with run time tests.  When IS decides the result, the branch not
' taken is not checked, and short circuiting never checks what it skips:
' x < 0.5 is only checked for floats
FUNCTION Small( x, limit AS Int32 = 1 ) AS Boolean
	IF x IS Float64 AND x < 0.5 THEN
		RETURN TRUE
	ENDIF
	IF NOT x IS Float64 AND limit > 0 AND x & 1 = 0 THEN
		RETURN TRUE
	ENDIF
	RETURN FALSE
ENDFUNCTION

FUNCTION Count( calls AS Int32 MUTABLE ) AS Boolean
	calls = calls + 1
	RETURN TRUE
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF NOT Small( 0.25 ) OR Small( 0.75 ) THEN
		RETURN 1
	ENDIF
	IF NOT Small( UInt8( 4 ), 1 ) OR Small( UInt8( 3 ), 1 ) OR Small( UInt8( 4 ), 0 ) THEN
		RETURN 2
	ENDIF
	VAR i = Int32( 0 )
	VAR calls = Int32( 0 )
	' The IS decides this is FALSE, but Count( ) still runs first
	IF Count( calls ) AND i IS Float64 THEN
		RETURN 3
	ENDIF
	IF calls <> 1 THEN
		RETURN 4
	ENDIF
	RETURN 0
ENDFUNCTION
