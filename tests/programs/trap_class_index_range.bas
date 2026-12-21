' EXPECT: trap
' An OPERATOR [] that indexes an array past its end is a precondition
' violation
CLASS Points
	VAR items = Int64[2]
	OPERATOR []( index AS Int64 ) AS Int64
		RETURN items[index]
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps AS Points
	RETURN ps[2] AS Int32
ENDFUNCTION
