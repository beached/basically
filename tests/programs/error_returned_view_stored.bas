' EXPECT: error View h cannot refer to a, which ends before it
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

class Holder
	var part as View( of Int64[] )

	function take( v as View( of Int64[] ) )
		part = v
	endfunction
endclass

function Main( _ as String[] ) as Int32
	var h as Holder
	scope
		var a = Int64[4]
		h.take( first_two( a ) )
	endscope
	std.io.println( h.part.size( ) )
	return 0
endfunction
