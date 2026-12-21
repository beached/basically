' EXPECT: exit 0
' Copying copies each member, including members of class types, and
' Point( p ) is a copy
CLASS Inner
	VAR value = Int32( 1 )
ENDCLASS

CLASS Outer
	VAR inner AS Inner
	VAR count = Int32( 2 )
	FUNCTION Outer( )
	ENDFUNCTION
	FUNCTION Outer( n AS Int32 )
		count = n
		inner.value = n * 10
	ENDFUNCTION
ENDCLASS

FUNCTION Main( args AS String[] ) AS Int32
	VAR a = Outer( 3 )
	VAR b = Outer( a )
	VAR c = b
	c.inner.value = 99
	IF b.count <> 3 OR b.inner.value <> 30 OR a.inner.value <> 30 OR c.inner.value <> 99 THEN
		RETURN 1
	ENDIF
	RETURN 0
ENDFUNCTION
