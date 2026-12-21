' EXPECT: error This constructor of String is PRIVATE to CLASS String
FUNCTION Main( args AS String[] ) AS Int32
	VAR s = String( Char8[1], TRUE )
	RETURN 0
ENDFUNCTION
