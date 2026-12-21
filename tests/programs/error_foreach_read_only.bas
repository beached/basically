' EXPECT: error The FOREACH element v is read-only, as CLASS Range has no OPERATOR []=( index AS Int64, value AS Int64 )
CLASS Range
	FUNCTION Size( ) AS Int64
		RETURN 3
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Int64
		RETURN index
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR r AS Range
	FOREACH v IN r
		v = 0
	NEXT
	RETURN 0
ENDFUNCTION
