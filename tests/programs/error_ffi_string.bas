' EXPECT: error DECLARE FUNCTION puts: the parameter text is a String, which cannot be passed to a LIB function.  Use CString
DECLARE FUNCTION puts LIB "c" ( text AS String ) AS Int32

FUNCTION Main( args AS String[] ) AS Int32
	RETURN 0
ENDFUNCTION
