' EXPECT: exit 0
' The methods that change an array's size and order
FUNCTION Same( a AS Int64[], b AS Int64[] ) AS Boolean
	IF a.Size( ) <> b.Size( ) THEN
		RETURN FALSE
	ENDIF
	FOR i = 0 TO a.Size( )
		IF a[i] <> b[i] THEN
			RETURN FALSE
		ENDIF
	NEXT
	RETURN TRUE
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = {1, 2, 3}
	a.Append( 4 )
	IF NOT Same( a, {1, 2, 3, 4} ) THEN
		RETURN 1
	ENDIF
	' Appending an element of the array itself, while it grows
	FOR i = 0 TO 100
		a.Append( a[0] )
	NEXT
	IF a.Size( ) <> 104 OR a[103] <> 1 THEN
		RETURN 2
	ENDIF
	a.Resize( 2 )
	a.AppendAll( a )
	IF NOT Same( a, {1, 2, 1, 2} ) THEN
		RETURN 3
	ENDIF
	a.Insert( 0, 9 )
	a.Insert( 5, 8 )
	a.Insert( 2, 7 )
	IF NOT Same( a, {9, 1, 7, 2, 1, 2, 8} ) THEN
		RETURN 4
	ENDIF
	a.Remove( 0 )
	a.Remove( 2, 3 )
	IF NOT Same( a, {1, 7, 8} ) THEN
		RETURN 5
	ENDIF
	IF a.Pop( ) <> 8 OR a.Size( ) <> 2 THEN
		RETURN 6
	ENDIF
	a.Resize( 4 )
	IF NOT Same( a, {1, 7, 0, 0} ) THEN
		RETURN 7
	ENDIF
	a.Reverse( )
	IF NOT Same( a, {0, 0, 7, 1} ) THEN
		RETURN 8
	ENDIF
	VAR s = a.Slice( 1, 2 )
	IF NOT Same( s, {0, 7} ) THEN
		RETURN 9
	ENDIF
	a.Fill( 5 )
	IF NOT Same( a, {5, 5, 5, 5} ) THEN
		RETURN 10
	ENDIF
	a.Reserve( 1000 )
	a.Clear( )
	IF NOT a.IsEmpty( ) THEN
		RETURN 11
	ENDIF
	a.Append( 3 )
	IF NOT Same( a, {3} ) OR NOT Same( a.Slice( 1, 0 ), Int64[0] ) THEN
		RETURN 12
	ENDIF
	RETURN 0
ENDFUNCTION
