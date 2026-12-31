' EXPECT: error An array cannot hold a View
class H
	var parts as View( of Int64[] )[]
endclass

function Main( _ as String[] ) as Int32
	var h as H
	_ = h.parts.size( )
	return 0
endfunction
