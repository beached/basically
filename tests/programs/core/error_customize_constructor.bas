' EXPECT: error a constructor in a customize block is not supported yet
customizable class H( of T )
endclass

customize H( of Int64 )
	function H( )
	endfunction
endcustomize

function Main( ) as Int32
	return 0
endfunction
