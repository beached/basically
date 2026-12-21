' EXPECT: exit 0
' FOREACH over a CLASS with Size( ) and OPERATOR [].  The element is
' read-only unless the class has the matching OPERATOR []=
CLASS Counter
	VAR n = Int64( 0 )
	FUNCTION Bump( )
		n = n + 1
	ENDFUNCTION
ENDCLASS

CLASS Counters
	PRIVATE VAR items AS Counter[]
	FUNCTION Counters( count AS Int64 )
		items.Resize( count )
	ENDFUNCTION
	FUNCTION Size( ) AS Int64
		RETURN items.Size( )
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Counter
		RETURN items[index]
	ENDOPERATOR
	OPERATOR []=( index AS Int64, value AS Counter )
		items[index] = value
	ENDOPERATOR
ENDCLASS

' Elements that are computed: there is nothing to change
CLASS Range
	VAR first = Int64( 0 )
	VAR count = Int64( 0 )
	FUNCTION Range( f AS Int64, c AS Int64 )
		first = f
		count = c
	ENDFUNCTION
	FUNCTION Size( ) AS Int64
		RETURN count
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Int64
		RETURN first + index
	ENDOPERATOR
ENDCLASS

FUNCTION Total( r AS Range ) AS Int64
	VAR total = 0
	FOREACH v IN r
		total = total + v
	NEXT
	RETURN total
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	IF Total( Range( 1, 4 ) ) <> 10 THEN
		RETURN 1
	ENDIF
	VAR total = 0
	FOREACH v IN Range( 10, 2 )
		IF v = 11 THEN
			BREAK
		ENDIF
		total = total + v
	NEXT
	IF total <> 10 THEN
		RETURN 2
	ENDIF
	VAR cs = Counters( 3 )
	FOREACH c IN cs
		c.Bump( )
		c.n = c.n * 10
	NEXT
	total = 0
	FOREACH c IN cs
		total = total + c.n
	NEXT
	IF total <> 30 THEN
		RETURN 3
	ENDIF
	RETURN 0
ENDFUNCTION
