' EXPECT: exit 0
' OPERATOR [] and OPERATOR []= in a CLASS: reading calls the get, assigning
' calls the set, and changing an element in place calls the get, changes the
' copy, then calls the set
CLASS Point
	VAR x = Int64( 0 )
	VAR y = Int64( 0 )
	FUNCTION Move( d AS Int64 )
		x = x + d
	ENDFUNCTION
ENDCLASS

CLASS Points
	PRIVATE VAR items AS Point[]
	VAR sets = Int64( 0 )
	FUNCTION Size( ) AS Int64
		RETURN items.Size( )
	ENDFUNCTION
	FUNCTION Add( p AS Point )
		items.Append( p )
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Point
		RETURN items[index]
	ENDOPERATOR
	OPERATOR []=( index AS Int64, value AS Point )
		sets = sets + 1
		items[index] = value
	ENDOPERATOR
ENDCLASS

' Two indices, and elements that are numbers
CLASS Grid
	PRIVATE VAR cells AS Int64[]
	PRIVATE VAR width = Int64( 0 )
	FUNCTION Grid( w AS Int64, h AS Int64 )
		width = w
		cells.Resize( w * h )
	ENDFUNCTION
	OPERATOR []( row AS Int64, column AS Int64 ) AS Int64
		RETURN cells[row * width + column]
	ENDOPERATOR
	OPERATOR []=( row AS Int64, column AS Int64, value AS Int64 )
		cells[row * width + column] = value
	ENDOPERATOR
ENDCLASS

CLASS Lines
	VAR all AS Points[]
ENDCLASS

FUNCTION Increment( n AS Int64 MUTABLE )
	n = n + 1
ENDFUNCTION

FUNCTION Shift( p AS Point MUTABLE )
	p.Move( 100 )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps AS Points
	ps.Add( Point( ) )
	ps.Add( Point( ) )
	IF ps[1].x <> 0 OR ps.sets <> 0 THEN
		RETURN 1
	ENDIF
	ps[1].x = 5
	ps[0].Move( 3 )
	IF ps[1].x <> 5 OR ps[0].x <> 3 OR ps.sets <> 2 THEN
		RETURN 2
	ENDIF
	VAR q AS Point
	q.y = 7
	ps[0] = q
	Shift( ps[1] )
	IF ps[0].y <> 7 OR ps[0].x <> 0 OR ps[1].x <> 105 OR ps.sets <> 4 THEN
		RETURN 3
	ENDIF

	VAR g = Grid( 3, 2 )
	g[1, 2] = 6
	Increment( g[1, 2] )
	g[0, 0] = g[1, 2] * 2
	IF g[1, 2] <> 7 OR g[0, 0] <> 14 OR g[0, 1] <> 0 THEN
		RETURN 4
	ENDIF

	' An element of an element: each is written back, innermost first
	VAR lines AS Lines
	lines.all.Append( ps )
	lines.all[0][1].Move( 1 )
	IF lines.all[0][1].x <> 106 OR ps[1].x <> 105 THEN
		RETURN 5
	ENDIF
	RETURN 0
ENDFUNCTION
