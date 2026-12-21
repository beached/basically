' EXPECT: trap
' Units that are not valid UTF-8 are a precondition violation
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = String( { 97 AS Char8, 255 AS Char8 } )
	RETURN 0
ENDFUNCTION
