' EXPECT: error abs is a LIB function.  Calling it is an unsafe operation, so it can only be done in an UNSAFE FUNCTION
DECLARE FUNCTION abs LIB "c" ( n AS Int32 ) AS Int32

FUNCTION Main( args AS String[] ) AS Int32
	RETURN abs( -1 )
ENDFUNCTION
