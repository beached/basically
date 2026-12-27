' EXPECT: error Dispatch table index must be an integer or contiguous ENUM
function Main( ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro
	)
	d( "zero" )
	return x as Int32
endfunction
