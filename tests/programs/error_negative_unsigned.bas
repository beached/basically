' EXPECT: error A negative literal cannot be a UInt8
FUNCTION Main( args AS String[] ) AS Int32
	VAR x = UInt8( -1 )
	RETURN 0
ENDFUNCTION
