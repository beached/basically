' EXPECT: exit 0
FUNCTION Main( args AS String[] ) AS Int32
	IF NOT AddOverflows( Int8( 100 ), Int8( 100 ) ) THEN
		RETURN 1
	ENDIF
	IF AddOverflows( Int8( 100 ), Int8( 27 ) ) THEN
		RETURN 2
	ENDIF
	IF NOT SubOverflows( UInt32( 1 ), UInt32( 2 ) ) THEN
		RETURN 3
	ENDIF
	IF NOT MulOverflows( Int64( 4611686018427387904 ), Int64( 2 ) ) THEN
		RETURN 4
	ENDIF
	' The operations themselves wrap
	IF Int8( 100 ) + 100 <> -56 THEN
		RETURN 5
	ENDIF
	RETURN 0
ENDFUNCTION
