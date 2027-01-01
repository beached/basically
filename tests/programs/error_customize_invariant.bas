' EXPECT: error An invariant in a customizable class or a customize block is not supported yet
customizable class H( of T )
endclass

customize H( of Int64 )
	var x = 1
	invariant( x > 0 )
endcustomize

function Main( ) as Int32
	return 0
endfunction
