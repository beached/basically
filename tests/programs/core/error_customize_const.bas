' EXPECT: error const H( of Int64 ).need needs Int64 but has std.String
customizable class H( of T )
	const need as Int64
endclass

customize H( of Int64 )
	const need = "x"
endcustomize

function Main( ) as Int32
	return 0
endfunction
