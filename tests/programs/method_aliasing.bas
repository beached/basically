' EXPECT: exit 0
' An object passed to its own member function that changes it is a copy
CLASS Pair
	VAR a = Int64( 1 )
	VAR b = Int64( 0 )
	FUNCTION Take( other AS Pair )
		a = 5
		b = other.a
	ENDFUNCTION
	FUNCTION TakeMe( )
		a = 1
		Take( ME )
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR p AS Pair
	p.Take( p )
	IF p.a <> 5 OR p.b <> 1 THEN
		RETURN 1
	ENDIF
	VAR q AS Pair
	q.a = 3
	q.TakeMe( )
	IF q.a <> 5 OR q.b <> 1 THEN
		RETURN 2
	ENDIF
	RETURN 0
ENDFUNCTION
