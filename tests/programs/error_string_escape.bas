' EXPECT: error Unknown escape \q in a string literal
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = "\q"
	RETURN 0
ENDFUNCTION
