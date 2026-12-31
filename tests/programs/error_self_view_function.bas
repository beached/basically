' EXPECT: error h cannot hold a view of what it owns itself
class H
	var a as Int64[]
	var part as View( of Int64[] )

	function H( )
		a = Int64[4]
	endfunction

endclass

function link( h as H mutable )
	h.part = h.a.view( )
endfunction

function Main( _ as String[] ) as Int32
	var h = H( )
	link( h )
	return 0
endfunction
