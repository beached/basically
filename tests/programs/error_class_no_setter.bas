' EXPECT: error CLASS Points has no OPERATOR []= taking 1 index and a value, so its elements cannot be assigned
CLASS Points
	VAR items = Int64[2]
	OPERATOR []( index AS Int64 ) AS Int64
		RETURN items[index]
	ENDOPERATOR
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR ps AS Points
	ps[0] = 1
	RETURN 0
ENDFUNCTION
