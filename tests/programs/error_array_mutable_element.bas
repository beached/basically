' EXPECT: error Argument 1 of Grow is an element of an array that argument 2 also passes to a MUTABLE parameter
' The element would refer into storage that moves when the array grows
FUNCTION Grow( x AS Int64 MUTABLE, xs AS Int64[] MUTABLE )
	xs.Append( 1 )
	x = 2
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1}
	Grow( a[0], a )
	RETURN 0
ENDFUNCTION
