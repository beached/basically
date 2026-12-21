' EXPECT: exit 12
ALIAS Count = Int32
CONST Dozen = 12

FUNCTION Main( args AS String[] ) AS Int32
	VAR n AS Count
	n = Dozen AS Count
	RETURN n
ENDFUNCTION
