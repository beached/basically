' EXPECT: error std.make_dispatch_table_with_default needs a default macro handler and at least one positional macro handler
function Main( ) as Int32
	var d = std.make_dispatch_table_with_default(
		macro( )
		endmacro
	)
	return 0
endfunction
