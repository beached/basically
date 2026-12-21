' EXPECT: exit 0
' A CACHE VAR remembers what can be worked out again.  Changing it does not
' change its object, so a function that only changes caches works on a value
' it cannot otherwise change, and does not make a parameter a copy
CLASS Numbers
	PRIVATE VAR items AS Int64[]
	PRIVATE CACHE VAR total = Int64( 0 )
	PRIVATE CACHE VAR known = FALSE
	VAR computed = Int64( 0 )
	FUNCTION Add( n AS Int64 )
		items.Append( n )
		known = FALSE
	ENDFUNCTION
	' Changes only caches, so it does not change the object
	FUNCTION Total( ) AS Int64
		IF NOT known THEN
			VAR sum = 0
			FOREACH n IN items
				sum = sum + n
			NEXT
			total = sum
			known = TRUE
		ENDIF
		RETURN total
	ENDFUNCTION
	FUNCTION Known( ) AS Boolean
		RETURN known
	ENDFUNCTION
ENDCLASS

' Its elements are read-only, as it has no OPERATOR []=
CLASS Shelf
	VAR stored AS Numbers
	FUNCTION Size( ) AS Int64
		RETURN 1
	ENDFUNCTION
	OPERATOR []( index AS Int64 ) AS Numbers
		RETURN stored
	ENDOPERATOR
ENDCLASS

' A read-only parameter: Total( ) does not change it, so it is not copied and
' the cache is kept by the caller's object
FUNCTION Sum( ns AS Numbers ) AS Int64
	RETURN ns.Total( )
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	VAR ns AS Numbers
	ns.Add( 2 )
	ns.Add( 3 )
	IF ns.Known( ) THEN
		RETURN 1
	ENDIF
	IF Sum( ns ) <> 5 OR NOT ns.Known( ) THEN
		RETURN 2
	ENDIF
	ns.Add( 4 )
	IF ns.Known( ) OR ns.Total( ) <> 9 THEN
		RETURN 3
	ENDIF
	' A read-only FOREACH element can call a function that changes only caches
	VAR shelf AS Shelf
	shelf.stored = ns
	FOREACH n IN shelf
		IF n.Total( ) <> 9 THEN
			RETURN 4
		ENDIF
	NEXT
	RETURN 0
ENDFUNCTION
