' EXPECT: error h cannot keep a view of what the object owns, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

class O
	var a as Int64[]

	function give( h as H mutable )
		h.part = a.view( )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as H
	scope
		var o as O
		o.give( h )
	endscope
	std.io.println( h.part.size( ) )
	return 0
endfunction
