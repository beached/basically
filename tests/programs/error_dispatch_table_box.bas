' EXPECT: error std.Box cannot hold a View or a non-escaping value
function Main( ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro
	)
	var b = std.box( d )
	return x as Int32
endfunction
