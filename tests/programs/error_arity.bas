' EXPECT: error There is no FUNCTION Foo taking 0 arguments
FUNCTION Foo( a AS Int32 ) AS Int32
	RETURN a
ENDFUNCTION

FUNCTION Main( args AS String[] ) AS Int32
	RETURN Foo( )
ENDFUNCTION
