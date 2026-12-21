' EXPECT: trap
' Destroying a node destroys its children, and theirs
CLASS Node
	VAR children = Node[0]
	VAR armed = FALSE
	FUNCTION ~Node( )
		IF armed THEN
			PreconditionViolation( )
		ENDIF
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	IF TRUE THEN
		VAR root AS Node
		root.children.Resize( 2 )
		root.children[1].children.Resize( 1 )
		root.children[1].children[0].armed = TRUE
	ENDIF
	RETURN 0
ENDFUNCTION
