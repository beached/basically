' EXPECT: error View v cannot refer to a, which ends before it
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

function Main( _ as String[] ) as Int32
	var other = Int64[4]
	var v = first_two( other )
	scope
		var a = Int64[4]
		v = first_two( a )
	endscope
	std.io.println( v.size( ) )
	return 0
endfunction
