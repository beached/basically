' EXPECT: exit 0
' The units of a literal are borrowed from read-only data.  Every change that
' does not make the array grow has to copy them first
FUNCTION Set( c AS Char8 MUTABLE )
	c = 120 AS Char8
ENDFUNCTION

FUNCTION Same( units AS Char8[], text AS String ) AS Boolean
	RETURN String( units ) = text
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR original = "abcd".CodeUnits( )
	VAR x = 120 AS Char8
	VAR a = original
	a[1] = x
	VAR b = original
	Set( b[0] )
	VAR c = original
	c.Remove( 1 )
	VAR d = original
	d.Fill( x )
	VAR e = original
	e.Reverse( )
	VAR f = original
	FOREACH unit IN f
		unit = x
	NEXT
	VAR g = original
	VAR last = g.Pop( )
	g.Append( x )
	VAR h = original
	h.Resize( 2 )
	h[1] = x
	VAR i = original
	i.Insert( 0, x )
	VAR j = original
	j.AppendAll( j )
	IF NOT ( Same( a, "axcd" ) AND Same( b, "xbcd" ) AND Same( c, "acd" ) AND Same( d, "xxxx" ) AND Same( e, "dcba" ) ) THEN
		RETURN 1
	ENDIF
	IF NOT ( Same( f, "xxxx" ) AND Same( g, "abcx" ) AND Same( h, "ax" ) AND Same( i, "xabcd" ) AND Same( j, "abcdabcd" ) ) THEN
		RETURN 2
	ENDIF
	IF NOT Same( original, "abcd" ) OR last <> 100 AS Char8 THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
