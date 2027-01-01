' EXPECT: error The object cannot hold a view of what it owns itself
class H
	var a as Int64[]
	var part as View( of Int64[] )

	function H( )
		a = Int64[4]
	endfunction

	function all( ) as View( of Int64[] )
		return a.view( )
	endfunction

	function keep( )
		part = all( )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h = H( )
	h.keep( )
	return 0
endfunction
