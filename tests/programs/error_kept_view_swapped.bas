' EXPECT: error h cannot keep a view of a, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function f( h as H mutable, a as Int64[] )
	var v = a.view( )
	std.swap( h.part, v )
endfunction

function Main( _ as String[] ) as Int32
	var h as H
	scope
		var a = Int64[4]
		f( h, a )
	endscope
	std.io.println( h.part.size( ) )
	return 0
endfunction
