' EXPECT: exit 252
' -16 >> 2 is an arithmetic shift, -4, which is exit code 252
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = Int32( 1 ) << 4
	VAR y = ( x | 3 ) ^ 2
	IF y <> 17 THEN
		RETURN 1
	ENDIF
	RETURN -x >> 2
ENDFUNCTION
