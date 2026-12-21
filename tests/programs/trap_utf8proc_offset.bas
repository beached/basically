' EXPECT: trap
' FLAGS: --allow-reserved
' An offset outside the units is a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR units = Char8[2]( 97 AS Char8 )
	VAR cp AS CodePoint
	RETURN __utf8proc_iterate( units, 2, cp ) AS Int32
ENDFUNCTION
