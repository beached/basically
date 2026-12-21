' EXPECT: exit 0
' Arrays in generic functions: each instance has the element type of its
' argument
FUNCTION Sum( xs )
	VAR total = xs[0]
	FOR i = 1 TO xs.Size( )
		total = total + xs[i]
	NEXT
	RETURN total
ENDFUNCTION

FUNCTION Pair( a, b )
	RETURN {a, b}
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Sum( {1, 2, 3} ) <> 6 OR Sum( {1.5, 2.5} ) <> 4.0 THEN
		RETURN 1
	ENDIF
	VAR p = Pair( Int32( 3 ), Int32( 4 ) )
	IF NOT( p IS Int32[] ) OR Sum( p ) <> Int32( 7 ) THEN
		RETURN 2
	ENDIF
	RETURN 0
ENDFUNCTION
