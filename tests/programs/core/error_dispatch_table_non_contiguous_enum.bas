' EXPECT: error must have contiguous values
enum Sparse
	A = 0
	B = 5
endenum

function Main( ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro,
		macro( )
			x = 2
		endmacro
	)
	d( Sparse.A )
	return x as Int32
endfunction
