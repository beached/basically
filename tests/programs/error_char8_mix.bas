' EXPECT: error Cannot compare Char8 = Int64.  Convert with AS
FUNCTION Main( args AS String[] ) AS Int32
	VAR a = 97 AS Char8
	IF a = 97 THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDFUNCTION
