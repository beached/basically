' EXPECT: error View self cannot refer to a, which ends before it
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction

	function fill( )
		var a = Int64[4]
		take( a.view( ) )
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as H
	h.fill( )
	std.io.println( h.part.size( ) )
	return 0
endfunction
