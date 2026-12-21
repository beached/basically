' EXPECT: error CLASS Counted: a constructor cannot take just a Counted.  Copying always copies each member variable
CLASS Counted
	VAR copies = Int32( 0 )
	FUNCTION Counted( )
	ENDFUNCTION
	FUNCTION Counted( other AS Counted )
		copies = other.copies + 1
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	RETURN 0
ENDFUNCTION
