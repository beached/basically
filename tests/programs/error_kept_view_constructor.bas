' EXPECT: error The object cannot keep a view of a, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

class K
	var part as View( of Int64[] )

	function K( a as Int64[] )
		set( a.view( ) )
	endfunction

	function set( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var other = Int64[1]
	var k = K( other )
	std.io.println( k.part.size( ) )
	return 0
endfunction
