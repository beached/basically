' EXPECT: error the macro f is missing
customizable class H( of T )
	macro f( ) as Int64
endclass

customize H( of Int64 )
endcustomize

function Main( ) as Int32
	return 0
endfunction
