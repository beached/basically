' EXPECT: exit 0
' OUTPUT: 4 6 3
' A function can keep a view that it is given as a View, as the caller is held to
' it, and can keep a view of a parameter for as long as the call lasts

class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function keep( h as H mutable, v as View( of Int64[] ) )
	h.part = v
endfunction

function inside( a as Int64[] ) as Int64
	var h as H
	h.part = a.view( )
	h.take( a.view( 1 ) )
	var v = a.view( )
	v = v.view( 1 )
	return h.part.size( ) + v.size( )
endfunction

function Main( _ as String[] ) as Int32
	var a = Int64[4]
	var h as H
	keep( h, a.view( ) )
	var first = h.part.size( )
	var second = inside( a )
	h.take( a.view( 1 ) )
	std.io.dumpln( " ", first, second, h.part.size( ) )
	return 0
endfunction
