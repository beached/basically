' EXPECT: error Cannot pass a view of a to a call that also changes it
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

function pick( of F )( readonly a as Int64[], work as F ) as View( of Int64[] )
	work( )
	return a.view( )
endfunction

function Main( _ as String[] ) as Int32
	var a = Int64[4]
	var v = pick( a, function( ) a.append( 1 ) )
	std.io.println( v.size( ) )
	return 0
endfunction
