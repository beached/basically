' EXPECT: exit 0
' Arrays of classes: elements are constructed, copied, moved and destroyed,
' each exactly once.  A Guard that is still armed when destroyed traps
CLASS Guard
	VAR armed = FALSE
	VAR id = Int64( 0 )
	FUNCTION Guard( a AS Boolean, n AS Int64 )
		armed = a
		id = n
	ENDFUNCTION
	FUNCTION ~Guard( )
		IF armed THEN
			PreconditionViolation( )
		ENDIF
	ENDFUNCTION
	FUNCTION Disarm( )
		armed = FALSE
	ENDFUNCTION
ENDCLASS

CLASS Point
	VAR x = Int64( 0 )
	VAR y = Int64( 0 )
	FUNCTION Point( )
	ENDFUNCTION
	FUNCTION Point( a AS Int64, b AS Int64 )
		x = a
		y = b
	ENDFUNCTION
	FUNCTION Move( d AS Int64 )
		x = x + d
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps = Point[3]( 1, 2 )
	IF ps.Size( ) <> 3 OR ps[2].x <> 1 OR ps[2].y <> 2 THEN
		RETURN 1
	ENDIF
	ps[1].x = 5
	ps[0].Move( 10 )
	IF ps[0].x <> 11 OR ps[1].x <> 5 OR ps[2].x <> 1 THEN
		RETURN 2
	ENDIF
	VAR p = Point( 3, 4 )
	VAR copies = Point[2]( p )
	VAR q = copies[1]
	q.x = 0
	IF copies[1].x <> 3 OR copies[0].y <> 4 THEN
		RETURN 3
	ENDIF
	VAR defaults = Point[2]
	defaults.Resize( 4 )
	IF defaults[3].x <> 0 THEN
		RETURN 4
	ENDIF
	VAR literal = {Point( 1, 1 ), p}
	IF literal[1].y <> 4 THEN
		RETURN 5
	ENDIF

	' Every armed Guard is disarmed before the arrays die.  Copies of armed
	' guards are armed too, so each one must be disarmed or never made
	VAR guards = Guard[2]( FALSE, 0 )
	guards.Append( Guard( TRUE, 1 ) )
	guards.Insert( 0, Guard( TRUE, 2 ) )
	guards[0].Disarm( )
	VAR popped = guards.Pop( )
	popped.Disarm( )
	guards.Remove( 0 )
	guards.Fill( Guard( FALSE, 3 ) )
	guards.Reverse( )
	VAR more = guards.Slice( 0, 1 )
	more.AppendAll( guards )
	more.Remove( 1, more.Size( ) - 1 )
	IF more.Size( ) <> 1 OR more[0].id <> 3 OR guards.Size( ) <> 2 THEN
		RETURN 6
	ENDIF
	RETURN 0
ENDFUNCTION
