' EXPECT: error \uD800 is not a Unicode scalar value
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = "\uD800"
	RETURN 0
ENDFUNCTION
