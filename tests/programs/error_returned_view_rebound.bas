' EXPECT: error returned from a function: in f, what it views cannot be followed to the signature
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

function g( v as View( of Int64[] ) mutable, x as View( of Int64[] ) )
	v = x
endfunction

function f( readonly a as Int64[] ) as View( of Int64[] )
	var b = Int64[4]
	var v = a.view( )
	g( v, b.view( ) )
	return v
endfunction

function Main( _ as String[] ) as Int32
	return 0
endfunction
