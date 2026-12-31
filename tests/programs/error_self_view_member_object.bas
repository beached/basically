' EXPECT: error The object cannot hold a view of what it owns itself
class Box
	var v as View( of Int64[] )
endclass

class H
	var a as Int64[]
	var box as Box

	function keep( )
		box.v = a.view( )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as H
	h.keep( )
	return 0
endfunction
