' EXPECT: error must be a MACRO lambda
function Main( ) as Int32
	var d = std.make_dispatch_table(
		function( ) as Int64
			return 1
		endfunction
	)
	return d( 0 ) as Int32
endfunction
