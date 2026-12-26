' EXPECT: error std.optimization.inline needs a call of a function or a lambda
function Main( ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro
	)
	std.optimization.inline( d( 0 ) )
	return x as Int32
endfunction
