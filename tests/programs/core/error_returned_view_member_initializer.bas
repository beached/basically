' EXPECT: error The result of first_two views a
class Samples
	var values as Int64[]

	function Samples( )
		values = Int64[8]
		values[2] = 22
	endfunction

	function window( start as Int64 ) as MutableView( of Int64[] )
		return values.mutable_view( start, 4 )
	endfunction

	function peek( ) as View( of Int64[] )
		return values.view( )
	endfunction
endclass

function first_two( readonly a as Int64[] ) as View( of Int64[] )
	return a.view( 0, 2 )
endfunction

function make( ) as Int64[]
	return Int64[4]
endfunction

class H
	var v = first_two( make( ) )
endclass

function Main( _ as String[] ) as Int32
	var h = H( )
	std.io.println( h.v.size( ) )
	return 0
endfunction
