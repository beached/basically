' EXPECT: error Cannot change a while view h is active
' ERROR: h views a:
' ERROR: h.take( a.view( ) )    ' take may keep a view it is given
class Holder
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var a = Int64[4]
	var h as Holder
	h.take( a.view( ) )
	a.append( 1 )
	std.io.println( h.part.size( ) )
	return 0
endfunction
