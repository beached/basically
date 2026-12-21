' EXPECT: error A string literal is not valid UTF-8
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = "\xFF"
	RETURN 0
ENDFUNCTION
