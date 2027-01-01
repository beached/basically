' EXPECT: error pre and post in a customizable class or a customize block are not supported yet
customizable class H( of T )
	function f( at as Int64 ) as Int64
		pre( at >= 0 )
		return at
	endfunction
endclass

function Main( ) as Int32
	return 0
endfunction
