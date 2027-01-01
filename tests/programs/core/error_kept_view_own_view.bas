' EXPECT: error View h cannot refer to a, which ends before it
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

class O
	var v as View( of Int64[] )

	function O( a as View( of Int64[] ) )
		v = a
	endfunction

	function give( h as H mutable )
		h.part = v
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as H
	scope
		var a = Int64[4]
		var o = O( a.view( ) )
		o.give( h )
	endscope
	std.io.println( h.part.size( ) )
	return 0
endfunction
