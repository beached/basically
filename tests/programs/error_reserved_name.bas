' EXPECT: error Names starting with __ are reserved for the prelude: __utf8proc_NFC
FUNCTION Main( args AS String[] ) AS Int32
	VAR units AS Char8[]
	VAR normalized = __utf8proc_NFC( units )
	RETURN 0
ENDFUNCTION
