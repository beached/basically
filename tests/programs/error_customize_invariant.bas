' EXPECT: error An Invariant in a CUSTOMIZABLE CLASS or a CUSTOMIZE block is not supported yet
customizable class H( of T )
endclass

customize H( of Int64 )
	var x = 1
	Invariant( x > 0 )
endcustomize

function Main( ) as Int32
	return 0
endfunction
