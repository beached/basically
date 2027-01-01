' EXPECT: error f cannot view n, as a Int64 is passed by value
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

function f( readonly n as Int64 ) as View( of Byte[] ) from n
	return std.as_bytes( n )
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
