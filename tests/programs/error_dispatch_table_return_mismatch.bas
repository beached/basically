' EXPECT: error Dispatch table handler 1 returns std.String, expected Int64
function Main( ) as Int32
	var d = std.make_dispatch_table(
		macro( ) as Int64
			return 1
		endmacro,
		macro( ) as String
			return "two"
		endmacro
	)
	var x = d( 0 )
	return x as Int32
endfunction
