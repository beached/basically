' EXPECT: error CLASS Node contains itself.  Use an array for recursive data
CLASS Node
	VAR child AS Node
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	RETURN 0
ENDFUNCTION
