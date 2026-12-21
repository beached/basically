' EXPECT: error The member variable Secret.value is PRIVATE to CLASS Secret
CLASS Secret
	PRIVATE VAR value = Int32( 1 )
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR s AS Secret
	RETURN s.value
ENDFUNCTION
