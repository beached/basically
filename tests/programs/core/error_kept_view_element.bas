' EXPECT: error h cannot keep a view of a, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

class P
	var data as Int64[]
endclass

function f( h as H mutable, a as P[] )
	foreach p in a
		h.part = p.data.view( )
	next
endfunction

function Main( _ as String[] ) as Int32
	var h as H
	var a = P[1]
	f( h, a )
	std.io.println( h.part.size( ) )
	return 0
endfunction
