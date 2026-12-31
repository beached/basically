' EXPECT: error out cannot keep a view of a, which is only lent for the call
class H
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function f( out as View( of Int64[] ) mutable, a as Int64[] )
	out = a.view( )
endfunction

function Main( _ as String[] ) as Int32
	var other = Int64[1]
	var out = other.view( )
	scope
		var a = Int64[4]
		f( out, a )
	endscope
	std.io.println( out.size( ) )
	return 0
endfunction
