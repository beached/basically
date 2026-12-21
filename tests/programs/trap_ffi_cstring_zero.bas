' EXPECT: trap
' C would see text that holds a U+0000 end early
DECLARE FUNCTION puts LIB "c" ( text AS CString ) AS Int32

UNSAFE FUNCTION Main( args AS String[] ) AS Int32
	puts( "a\0b" )
	RETURN 0
ENDFUNCTION
