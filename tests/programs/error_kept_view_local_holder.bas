' EXPECT: error The object cannot keep a view of a, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

class K
	var h as H

	function keep( a as Int64[] )
		var local as H
		local.take( a.view( ) )
		h = local
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var k as K
	scope
		var a = Int64[4]
		k.keep( a )
	endscope
	std.io.println( k.h.part.size( ) )
	return 0
endfunction
