' EXPECT: exit 0
' A class can hold an array of itself, as the elements are on the heap.
' Copies are deep, and destroying a tree destroys every node once
CLASS Node
	VAR value = Int64( 0 )
	VAR children = Node[0]
	VAR armed = FALSE
	FUNCTION Node( )
	ENDFUNCTION
	FUNCTION Node( v AS Int64 )
		value = v
	ENDFUNCTION
	FUNCTION ~Node( )
		IF armed THEN
			PreconditionViolation( )
		ENDIF
	ENDFUNCTION
	FUNCTION Add( child AS Node )
		children.Append( child )
	ENDFUNCTION
	FUNCTION Sum( ) AS Int64
		VAR total = value
		FOREACH c IN children
			total = total + c.Sum( )
		NEXT
		RETURN total
	ENDFUNCTION
	FUNCTION Count( ) AS Int64
		VAR total = 1
		FOREACH c IN children
			total = total + c.Count( )
		NEXT
		RETURN total
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR leaf = Node( 3 )
	VAR mid = Node( 2 )
	mid.Add( leaf )
	mid.Add( leaf )
	VAR root = Node( 1 )
	root.Add( mid )
	root.Add( Node( 4 ) )
	IF root.Sum( ) <> 13 OR root.Count( ) <> 5 THEN
		RETURN 1
	ENDIF
	' A copy shares nothing with the original
	VAR copy = root
	copy.children[0].children[1].value = 100
	copy.children.Append( copy )
	IF root.Sum( ) <> 13 OR copy.Sum( ) <> 220 OR copy.Count( ) <> 10 THEN
		RETURN 2
	ENDIF
	' An armed node deep in a tree that is disarmed before the tree dies
	copy.children[0].children[0].armed = TRUE
	copy.children[0].children[0].armed = FALSE
	RETURN 0
ENDFUNCTION
