' EXPECT: error The FOREACH element n is read-only, as CLASS Shelf has no OPERATOR []=( index AS Int64, value AS Numbers )
' Changing a member that is not a CACHE VAR changes the object, so a read-only
' element cannot call the function
CLASS Numbers
	PRIVATE VAR total = Int64( 0 )
	FUNCTION Total( ) AS Int64
		total = 1
		RETURN total
	ENDFUNCTION
ENDCLASS

CLASS Shelf
	VAR stored AS Numbers
	FUNCTION Size( ) AS Int64
		RETURN 1
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Numbers
		RETURN stored
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR shelf AS Shelf
	FOREACH n IN shelf
		VAR t = n.Total( )
	NEXT
	RETURN 0
ENDFUNCTION
