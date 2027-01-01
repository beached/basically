' EXPECT: error There is no function Foo taking 0 arguments
function Foo( a as Int32 ) as Int32
	return a
endfunction

function Main( args as String[] ) as Int32
	return Foo( )
endfunction
