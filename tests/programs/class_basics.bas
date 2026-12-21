' EXPECT: exit 0
' Members, constructors, member functions, ME, copies and parameters
CLASS Point
	VAR x = Float64( )
	VAR y = 0.0
	PRIVATE VAR moves = Int32( 0 )

	' A generic constructor
	FUNCTION Point( a, b )
		ME.x = a AS Float64
		y = b AS Float64
	ENDFUNCTION

	FUNCTION Point( )
	ENDFUNCTION

	FUNCTION Move( dx AS Float64, dy AS Float64 )
		x = x + dx
		ME.y = ME.y + dy
		moves = moves + 1
	ENDFUNCTION

	FUNCTION Moves( ) AS Int32
		RETURN moves
	ENDFUNCTION

	FUNCTION Sum( ) AS Float64
		RETURN x + y
	ENDFUNCTION

	' Calls another member function on ME by name
	FUNCTION Twice( ) AS Float64
		RETURN Sum( ) * 2.0
	ENDFUNCTION

	FUNCTION Moved( dx AS Float64 ) AS Point
		VAR p = ME
		p.Move( dx, 0.0 )
		RETURN p
	ENDFUNCTION
ENDCLASS

' No constructors: an implicit default one, and members of a class type
CLASS Segment
	VAR start = Point( 1, 1 )
	VAR finish AS Point
ENDCLASS

OPERATOR +( a AS Point, b AS Point ) AS Point
	RETURN Point( a.x + b.x, a.y + b.y )
ENDOPERATOR

' Changes its copy only
FUNCTION Shifted( p AS Point ) AS Float64
	p.Move( 10.0, 10.0 )
	RETURN p.Sum( )
ENDFUNCTION

FUNCTION Reset( p AS Point MUTABLE )
	p = Point( )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR p = Point( 1, 2 )
	p.Move( 1.0, 1.0 )
	IF p.x <> 2.0 OR p.y <> 3.0 OR p.Moves( ) <> 1 OR p.Twice( ) <> 10.0 THEN
		RETURN 1
	ENDIF
	' Copies are independent
	VAR q = p
	q.x = 100.0
	IF p.x <> 2.0 THEN
		RETURN 2
	ENDIF
	' A non-MUTABLE parameter is a copy
	IF Shifted( p ) <> 25.0 OR p.Sum( ) <> 5.0 THEN
		RETURN 3
	ENDIF
	' A result built in the caller, and temporaries
	VAR r = p.Moved( 5.0 )
	IF r.x <> 7.0 OR p.x <> 2.0 OR Point( 3, 4 ).Sum( ) <> 7.0 THEN
		RETURN 4
	ENDIF
	VAR s = p + r
	IF s.x <> 9.0 OR s.y <> 6.0 THEN
		RETURN 5
	ENDIF
	VAR seg AS Segment
	seg.finish.y = 4.0
	IF seg.start.x <> 1.0 OR seg.finish.x <> 0.0 OR seg.finish.y <> 4.0 THEN
		RETURN 6
	ENDIF
	Reset( p )
	IF p.x <> 0.0 OR p.Moves( ) <> 0 THEN
		RETURN 7
	ENDIF
	' Assignment, including to itself
	q = s
	q = q
	IF q.x <> 9.0 THEN
		RETURN 8
	ENDIF
	RETURN 0
ENDFUNCTION
