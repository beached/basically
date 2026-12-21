' EXPECT: error Resize() adds default constructed elements, and CLASS Point has no constructor that takes no arguments
CLASS Point
	VAR x = Int64( 0 )
	FUNCTION Point( a AS Int64 )
		x = a
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps = Point[2]( 1 )
	ps.Resize( 3 )
	RETURN 0
ENDFUNCTION
