' EXPECT: error U is in ( of ... ) but not in the types that it is for
class Box( of T )
	var value as T
endclass

customizable class H( of T )
endclass

customize( of T, U ) H( of Box( of T ) )
endcustomize

function Main( ) as Int32
	return 0
endfunction
