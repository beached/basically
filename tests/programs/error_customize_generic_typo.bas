' EXPECT: error Unknown type Strin
class Box( of T )
	var value as T
endclass

customizable class H( of T )
endclass

customize( of T ) H( of Box( of Strin ) )
endcustomize

function Main( ) as Int32
	return 0
endfunction
