' EXPECT: trap
' A surrogate is not a Unicode scalar value, so it is not a CodePoint
FUNCTION Main( args AS String[] ) AS Int32
	VAR n = &HD800
	VAR cp = n AS CodePoint
	RETURN 0
ENDFUNCTION
