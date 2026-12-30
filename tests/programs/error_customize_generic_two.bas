' EXPECT: error is matched by two generic CUSTOMIZE blocks
class Box( of T )
	var value as T
endclass

customizable class H( of T )
endclass

customize( of T ) H( of Box( of T ) )
endcustomize

customize( of U ) H( of U )
endcustomize

function Main( ) as Int32
	var h as H( of Box( of Int64 ) )
	_ = h
	return 0
endfunction
