' EXPECT: trap
function Main( args as String[] ) as Int32
	var acc = args.size( ) - 10
	var d = std.make_dispatch_table(
		macro( )
			pre( acc >= 0 )
			acc = acc + 1
		endmacro
	)
	d( 0 )
	return acc as Int32
endfunction
