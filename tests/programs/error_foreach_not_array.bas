' EXPECT: error FOREACH needs an array, or a CLASS with FUNCTION Size( ) AS Int64 and OPERATOR []( index AS Int64 ), not a Int64
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = 3
	FOREACH x IN n
	NEXT
	RETURN 0
ENDFUNCTION
