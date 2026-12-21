' EXPECT: error An element of CLASS Points is changed, but it has no OPERATOR []= taking the same indices and a Point
CLASS Point
	VAR x = Int64( 0 )
ENDCLASS

CLASS Points
	VAR items = Point[2]
	OPERATOR []( index AS Int64 ) AS Point
		RETURN items[index]
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps AS Points
	ps[0].x = 1
	RETURN 0
ENDFUNCTION
