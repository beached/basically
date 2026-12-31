' EXPECT: exit 0
' OUTPUT: 3 2
' An object can hold a view of what something else owns, and take less of it

class H
	var part as View( of Int64[] )

	function skip( )
		part = part.view( 1 )
		var v = part.view( )
		part = v
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var a = Int64[4]
	var h as H
	h.part = a.view( )
	h.skip( )
	var first = h.part.size( )
	h.skip( )
	std.io.dumpln( " ", first, h.part.size( ) )
	return 0
endfunction
