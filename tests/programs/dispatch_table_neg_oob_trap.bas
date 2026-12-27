' EXPECT: trap
function Main( args as String[] ) as Int32
	var x = 0
	var d = std.make_dispatch_table(
		macro( )
			x = 1
		endmacro,
		macro( )
			x = 2
		endmacro
	)
	d( args.size( ) - 2 )
	return x as Int32
endfunction
