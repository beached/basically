' EXPECT: exit 0
' Arrays are values: copies are independent, parameters act as copies unless
' MUTABLE, and arrays can be returned, assigned and held by classes
CLASS Bag
	VAR items AS Int64[]
	FUNCTION Add( v AS Int64 )
		items.Append( v )
	ENDFUNCTION
	FUNCTION Count( ) AS Int64
		RETURN items.Size( )
	ENDFUNCTION
ENDCLASS

FUNCTION AppendAndCount( xs AS Int64[] ) AS Int64
	xs.Append( 0 )
	RETURN xs.Size( )
ENDFUNCTION

FUNCTION AppendTo( xs AS Int64[] MUTABLE, v AS Int64 )
	xs.Append( v )
ENDFUNCTION

FUNCTION SetFirst( x AS Int64 MUTABLE )
	x = 42
ENDFUNCTION

FUNCTION Squares( n AS Int64 ) AS Int64[]
	VAR result AS Int64[]
	FOR i = 0 TO n
		result.Append( i * i )
	NEXT
	RETURN result
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	VAR b = a
	b[0] = 10
	b.Append( 4 )
	IF a[0] <> 1 OR a.Size( ) <> 3 OR b[0] <> 10 THEN
		RETURN 1
	ENDIF
	IF AppendAndCount( a ) <> 4 OR a.Size( ) <> 3 THEN
		RETURN 2
	ENDIF
	AppendTo( a, 5 )
	SetFirst( a[1] )
	IF a.Size( ) <> 4 OR a[3] <> 5 OR a[1] <> 42 THEN
		RETURN 3
	ENDIF
	VAR sq = Squares( 5 )
	IF sq.Size( ) <> 5 OR sq[4] <> 16 OR Squares( 3 )[2] <> 4 THEN
		RETURN 4
	ENDIF
	a = sq
	a = a
	sq[0] = 7
	IF a[0] <> 0 OR a.Size( ) <> 5 THEN
		RETURN 5
	ENDIF
	VAR bag AS Bag
	bag.Add( 1 )
	VAR other = bag
	other.Add( 2 )
	IF bag.Count( ) <> 1 OR other.Count( ) <> 2 OR other.items[1] <> 2 THEN
		RETURN 6
	ENDIF
	other = bag
	IF other.Count( ) <> 1 THEN
		RETURN 7
	ENDIF
	RETURN 0
ENDFUNCTION
