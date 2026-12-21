' EXPECT: exit 0
' FOREACH: the element acts like group[N], so assigning to it changes the
' group, and the size is read before each iteration
CLASS Counter
	VAR n = Int64( 0 )
	FUNCTION Bump( )
		n = n + 1
	ENDFUNCTION
ENDCLASS

FUNCTION Total( xs AS Int64[] ) AS Int64
	VAR total = 0
	FOREACH x IN xs
		total = total + x
	NEXT
	RETURN total
ENDFUNCTION

FUNCTION Bump( c AS Counter MUTABLE )
	c.Bump( )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3, 4}
	IF Total( a ) <> 10 THEN
		RETURN 1
	ENDIF
	FOREACH x IN a
		x = x * 2
	NEXT
	IF Total( a ) <> 20 THEN
		RETURN 2
	ENDIF
	' A group that is not a variable is kept for the loop
	VAR sum = 0
	FOREACH x IN {5, 6}
		sum = sum + x
	NEXT
	FOREACH x IN a.Slice( 0, 2 )
		sum = sum + x
	NEXT
	IF sum <> 17 THEN
		RETURN 3
	ENDIF
	' BREAK and CONTINUE
	sum = 0
	FOREACH x IN a
		IF x = 4 THEN
			CONTINUE
		ENDIF
		IF x = 8 THEN
			BREAK
		ENDIF
		sum = sum + x
	NEXT
	IF sum <> 8 THEN
		RETURN 4
	ENDIF
	' Appended elements are visited
	VAR grow = {1}
	FOREACH x IN grow
		IF x < 5 THEN
			grow.Append( x + 1 )
		ENDIF
	NEXT
	IF grow.Size( ) <> 5 THEN
		RETURN 5
	ENDIF
	' Methods and MUTABLE arguments change the element in the group
	VAR counters = Counter[3]
	FOREACH c IN counters
		c.Bump( )
		Bump( c )
	NEXT
	IF counters[2].n <> 2 THEN
		RETURN 6
	ENDIF
	' Nested loops
	sum = 0
	FOREACH x IN {1, 2}
		FOREACH y IN {10, 20}
			sum = sum + x * y
		NEXT
	NEXT
	IF sum <> 90 THEN
		RETURN 7
	ENDIF
	RETURN 0
ENDFUNCTION
